#include "sc_glsl.h"
#include "GLFW/glfw3.h"
#include "dispatch/dispatch.h"

#include <__thread/jthread.h>
#include <iostream>
#include <semaphore>

InterfaceTable* ft;

namespace {
SCGLSLLib* gLib = nullptr;
GLFWwindow* gWindow;
std::atomic<bool> gWindowVisible {false};
std::atomic<int> gTargetFbo {0};
std::jthread gRenderThread;
std::binary_semaphore gWindowReady {0};
dispatch_source_t gEventTimer = nullptr;

// FBO
std::mutex gFboQueueMutex;
std::vector<FBORequest> gPendingFboRequests;
std::unordered_map<int, FBO> gFbos;

// shaders
std::mutex gShaderQueueMutex;
std::vector<ShaderRequest> gPendingShaderRequests;
std::unordered_map<int, GLuint> gShaders;

// generic vertex shader
GLuint gQuadVAO = 0;
GLuint gQuadVBO = 0;
}


GLSLPass::GLSLPass() {
  set_calc_function<GLSLPass, &GLSLPass::next>();
}

void GLSLPass::next(int numSamples) {  }

// ************
// Window setup
// ************

namespace WindowSetup {
void initMainThreadWindow() {
  if (!glfwInit()) {
    std::cerr << "Could not initialize GLFW!" << std::endl;
    gWindowReady.release();
    return;
  }

  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_VISIBLE, true);

  gWindow = glfwCreateWindow(640, 480, "SuperCollider GLSL", NULL, NULL);
  if (!gWindow) {
    std::cerr << "Could not create GLFW window!" << std::endl;
    gWindowReady.release();
    return;
  }

  std::cout << "Created GLFW window!" << std::endl;

  gWindowReady.release();

  // get cocoa events at a rate of 60hz
  gEventTimer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_main_queue());
  uint64_t interval = NSEC_PER_SEC / 60;

  dispatch_source_set_timer(gEventTimer, dispatch_time(DISPATCH_TIME_NOW, 0), interval, interval/10);

  dispatch_source_set_event_handler(gEventTimer, ^{
    if (!gWindow) return;
    glfwPollEvents();

    if (glfwWindowShouldClose(gWindow)) {
      glfwSetWindowShouldClose(gWindow, GLFW_FALSE);
      glfwHideWindow(gWindow);
      gWindowVisible.store(false);
    }
  });

  dispatch_resume(gEventTimer);
}
}

// **********
// GLSL setup
// **********

namespace GlslSetup {

// FBO management
void freeFbo(FBO& target) {
  if (target.textureID) glDeleteTextures(1, &target.textureID);
  if (target.fboID) glDeleteFramebuffers(1, &target.fboID);
  target = {};
}

void createOrResizeFbo(FBO& target, int width, int height) {
  if (target.fboID != 0) {
    freeFbo(target);
  }

  target.width = width;
  target.height = height;

  // create off-screen texture
  glGenTextures(1, &target.textureID);
  glBindTexture(GL_TEXTURE_2D, target.textureID);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, target.width, target.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

  // clamping + filtering
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

  // create fbo and attach the texture
  glGenFramebuffers(1, &target.fboID);
  glBindFramebuffer(GL_FRAMEBUFFER, target.fboID);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target.textureID, 0);

  // reset to black to clear memory garbage
  glViewport(0, 0, width, height);
  glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
  glClear(GL_COLOR_BUFFER_BIT);

  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    Print("GLSL: Framebuffer incomplete for bus\n");
  }
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void processFboQueue() {
  std::vector<FBORequest> requests;
  {
    std::lock_guard<std::mutex> lock(gFboQueueMutex);
    if (gPendingFboRequests.empty()) return;
    requests.swap(gPendingFboRequests);
  }

  for (const auto& request : requests) {
    if (request.freeFBO) {
      if (auto it = gFbos.find((request.id)); it != gFbos.end()) {
        freeFbo(it->second);
        gFbos.erase(it);
      }
    } else {
      createOrResizeFbo(gFbos[request.id], request.width, request.height);
      Print("GLSL: Allocated bus %d (%dx%d)\n", request.id, request.width, request.height);
    }
  }
}

// shader stuff

// only call this from glsl thread!
void initVertexShader() {
  // 2 triangles covering the -1.0 to 1.0 square
  const float quadVertices[] = {
    // first triangle
    -1.0f, -1.0f,
    1.0f, -1.0f,
    -1.0f, 1.0f,
    // second triangle
    -1.0f, 1.0f,
    1.0f, -1.0f,
    1.0f, 1.0f,
  };

  glGenVertexArrays(1, &gQuadVAO);
  glGenBuffers(1, &gQuadVBO);

  glBindVertexArray(gQuadVAO);
  glBindBuffer(GL_ARRAY_BUFFER, gQuadVBO);
  glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), &quadVertices, GL_STATIC_DRAW);

  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);

  glBindVertexArray(0);
}


static const char* kVertexShaderSrc = R"(
  #version 410 core
  layout (location = 0) in vec2 aPos;
  void main() {
    gl_Position = vec4(aPos, 0.0, 1.0);
  }
)";

GLuint compileStage(GLenum type, const char* src) {
  GLuint shader = glCreateShader(type);
  glShaderSource(shader, 1, &src, nullptr);
  glCompileShader(shader);

  GLint ok = 0;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[1024];
    glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
    Print("ERROR: GLSL Compile Error: \n%s\n", log);
    glDeleteShader(shader);
    return 0;
  }
  return shader;
}

GLuint compileShaderProgram(const std::string& fragSrc) {
  GLuint vertexShader = compileStage(GL_VERTEX_SHADER, kVertexShaderSrc);
  if (!vertexShader) return 0;

  GLuint fragmentShader = compileStage(GL_FRAGMENT_SHADER, fragSrc.c_str());
  if (!fragmentShader) {
    glDeleteShader(vertexShader);
    return 0;
  }

  GLuint program = glCreateProgram();
  glAttachShader(program, vertexShader);
  glAttachShader(program, fragmentShader);
  glLinkProgram(program);

  glDeleteShader(vertexShader);
  glDeleteShader(fragmentShader);

  GLint ok = 0;
  glGetProgramiv(program, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[1024];
    glGetProgramInfoLog(program, sizeof(log), nullptr, log);
    Print("ERROR: GLSL Link Error: \n%s\n", log);
    glDeleteProgram(program);
    return 0;
  }
  return program;
}

void processShaderQueue() {
  std::vector<ShaderRequest> requests;
  {
    std::lock_guard<std::mutex> lock(gShaderQueueMutex);
    if (gPendingShaderRequests.empty()) return;
    requests.swap(gPendingShaderRequests);
  }

  for (const auto& request : requests) {
    GLuint prog = compileShaderProgram(request.code);
    if (prog != 0) {
      if (auto it = gShaders.find(request.id); it != gShaders.end()) {
        glDeleteShader(it->second);
      }
      gShaders[request.id] = prog;
      Print("GLSL: Compiled shader ID %d\n", request.id);
    }
  }
}


void initGlslResources() {
  initVertexShader();
}

// main thread creates window, but this is the glfw thread which takes care
// of rendering so this is off the main and audio thread
void renderThreadMain(std::stop_token stopToken) {
  // wait for main thread window
  gWindowReady.acquire();
  if (!gWindow) return;

  glfwMakeContextCurrent(gWindow);
  glfwSwapInterval(1); // vsync

  initGlslResources();

  std::cout << "Start rendering on glsl thread" << std::endl;

  // the real render loop
  while (!stopToken.stop_requested()) {
    processFboQueue();
    processShaderQueue();

    // todo render fbos

    if (gWindowVisible.load()) {
      int fbW, fbH;
      glfwGetFramebufferSize(gWindow, &fbW, &fbH);

      // clear screen background
      glBindFramebuffer(GL_FRAMEBUFFER, 0);
      glViewport(0, 0, fbW, fbH);
      glClearColor(0.0, 0.0f, 0.0f, 1.0f);
      glClear(GL_COLOR_BUFFER_BIT);

      int targetId = gTargetFbo.load();
      if (auto it = gFbos.find(targetId); it != gFbos.end()) {
        const auto& fbo = it->second;

        // bind fbo as read and screen to write
        glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo.fboID);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);

        glBlitFramebuffer(
          0, 0, fbo.width, fbo.height,
          0, 0, fbW, fbH,
          GL_COLOR_BUFFER_BIT,
          GL_LINEAR
        );

        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
      }

      glfwSwapBuffers(gWindow);
    }
  }

  std::cout << "End rendering on glsl thread" << std::endl;

  // release our handle
  glfwMakeContextCurrent(nullptr);
}
}


// ***************
// Plugin commands
// ***************

SCGLSLLib::SCGLSLLib() {}

void SCGLSLLib::show(World* inWorld, void* inUserData, sc_msg_iter* args, void* replyAddr) {
  if (args->nextTag('f') != 'i') {
    Print("Error: Invalid GLSL Show message\n");
  }
  const auto fboId = args->geti();

  if (!gWindow) {
    gRenderThread = std::jthread(GlslSetup::renderThreadMain);

    dispatch_async(dispatch_get_main_queue(),  ^{
      WindowSetup::initMainThreadWindow();
    });
  }

  gTargetFbo.store(fboId);
  gWindowVisible.store(true);
}

void SCGLSLLib::hide(World* inWorld, void* inUserData, sc_msg_iter* args, void* replyAddr) {
  gWindowVisible.store(false);
}

void SCGLSLLib::registerShader(World* inWorld, void* inUserData, sc_msg_iter* args, void* replyAddr) {  }

void SCGLSLLib::addFbo(World* in_world, void* in_user_data, sc_msg_iter* args, void* reply_addr) {
  int id = args->geti(0);
  int width = args->geti(1280);
  int height = args->geti(720);

  if (width <= 0 || height <= 0) return;

  std::lock_guard<std::mutex> lock(gFboQueueMutex);
  gPendingFboRequests.push_back({id, width, height, false});
}

void SCGLSLLib::freeFbo(World* in_world, void* in_user_data, sc_msg_iter* args, void* reply_addr) {
  int id = args->geti(0);
  std::lock_guard<std::mutex> lock(gFboQueueMutex);
  gPendingFboRequests.push_back({id, 0, 0, true});
}

void SCGLSLLib::addShader(World* in_world, void* in_user_data, sc_msg_iter* args, void* reply_addr) {
  int id = args->geti(0);
  const char* code = args->gets("");
  if (!code) {
    Print("ERROR: GLSL - Invalid add shader command\n");
    return;
  }

  std::lock_guard<std::mutex> lock(gShaderQueueMutex);
  gPendingShaderRequests.push_back({id, code});
}


// ********************
// Plugin bootstrapping
// ********************

PluginLoad("GLSL") {
  ft = inTable;
  gLib = new SCGLSLLib();

  // disable buffer aliasing so that users do not have to worry about
  // 'out*' variables potentially aliasing 'in*' variables.
  registerUnit<GLSLPass>(inTable, "GLSLPass", true);

  ft->fDefinePlugInCmd("glslShow", SCGLSLLib::show, nullptr);
  ft->fDefinePlugInCmd("glslHide", SCGLSLLib::hide, nullptr);
  ft->fDefinePlugInCmd("glslFboAdd", SCGLSLLib::addFbo, nullptr);
  ft->fDefinePlugInCmd("glslFboFree", SCGLSLLib::freeFbo, nullptr);
  ft->fDefinePlugInCmd("glslAddShader", SCGLSLLib::addShader, nullptr);
  // ft->fDefinePlugInCmd("glslRegister", Library::dyngenAddFileCallback, nullptr);
}



PluginUnload("GLSL") {
  if (gRenderThread.joinable()) {
    gRenderThread.request_stop();
    gRenderThread.join();
  }

  // dispatch all main thread owned resource deletion to main thread queue
  dispatch_sync(dispatch_get_main_queue(), ^{
    std::cout << "Remove glsl ressources" << std::endl;
    if (gEventTimer) {
      dispatch_source_cancel(gEventTimer);
      gEventTimer = nullptr;
    }
    if (gWindow) {
      glfwDestroyWindow(gWindow);
      gWindow = nullptr;
    }
    glfwTerminate();
  });
}
