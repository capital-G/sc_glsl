#pragma once

#include <OpenGL/gl3.h>
#include <SC_PlugIn.hpp>
#include <array>
#include <string>

// we keep things static for now
// spawning a shader for each synth is heavy b/c it would need to render
// the full fbo for every pass, which does not scale well
static constexpr int kMaxPassSlots = 128;
static constexpr int kMaxInBuses = 8;
static constexpr int kMaxParams = 16;

struct FBO {
  GLuint fboID[2] = {0, 0};
  GLuint textureID[2] = {0, 0};
  // points to the latest valid texture for reading
  int activeIdx = 0;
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

// sharing between glsl and ugen

struct PassState {
  int outBus = 0;
  int shaderID = 0;
  int numIns = 0;
  int numParams = 0;

  // see gPassCounter
  uint64_t order = 0;

  std::array<int, kMaxInBuses> inBuses{};
  std::array<float, kMaxParams> params{};
};

// using a double buffer approach to share data between scsynth and gpu
// reads/writes are still synchronized through atomics (i don't have any clue about those...)
struct PassSlot {
  std::atomic<bool> active{false};
  std::atomic<int> readIndex{0};
  PassState buffers[2];
};
// UGen

class GLSLPass : public SCUnit {
  public:
  GLSLPass();
  ~GLSLPass();

private:
  void next_k(int numSamples);

  // associated slot - -1 indicates no free slot available
  int mSlotIndex = -1;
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