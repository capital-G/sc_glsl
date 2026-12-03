#pragma once

#include <OpenGL/gl3.h>
#include <SC_PlugIn.hpp>
#include <string>

struct FBO {
  GLuint fboID = 0;
  GLuint textureID = 0;
  int width = 0;
  int height = 0;
};

struct FBORequest {
  int id;
  int width;
  int height;
  bool freeFBO;
};

struct ShaderRequest {
  int id;
  std::string code;
};

// UGen

class GLSLPass : public SCUnit {
  public:
  GLSLPass();

private:
  void next(int numSamples);
};

class SCGLSLLib {
public:
  SCGLSLLib();

  static void show(World* inWorld, void* inUserData, sc_msg_iter* args, void* replyAddr);
  static void hide(World* inWorld, void* inUserData, sc_msg_iter* args, void* replyAddr);

  static void registerShader(World* inWorld, void* inUserData, sc_msg_iter* args, void* replyAddr);
  static void addFbo(World * in_world, void * in_user_data, sc_msg_iter * args, void * reply_addr);
  static void freeFbo(World * in_world, void * in_user_data, sc_msg_iter * args, void * reply_addr);
  static void addShader(World * in_world, void * in_user_data, sc_msg_iter * args, void * reply_addr);
};