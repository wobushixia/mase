#ifndef RENDERER_H
#define RENDERER_H

#include "Context/ShaderData.h"
#include "Context/Texture.h"
#include "Model/MMDMaterial.h"
#include "vulkan/vulkan.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <stdint.h>
#include <string>
#include <vector>
#include <vk_mem_alloc.h>
#include <vulkan/vulkan.hpp>

namespace mase {

const int MAX_FRAMES_IN_FLIGHT = 2;
constexpr uint32_t kInvalidHandle = 0;
using Mesh = uint32_t;
using Material = uint32_t;

struct Model {
  Mesh m_mesh;
  std::vector<Material> m_materials;
};

struct Vertex {
  glm::vec3 pos;
  glm::vec3 normal;
  glm::vec2 uv;
};

struct GpuMaterial {
  uint32_t indexCount;
  uint32_t firstIndex;

  ShaderDataBuffer matBuf;

  mase::Texture tex;
  mase::Texture toon;
  mase::Texture sph;
};

struct GpuMesh {
  VkBuffer buffer = VK_NULL_HANDLE;
  VmaAllocation allocation = VK_NULL_HANDLE;

  uint32_t indexCount = 0;
  uint32_t vertexCount = 0;
  VkDeviceSize indexOffset = 0;
  VkDeviceSize vertexOffset = 0;
};

struct HandleIdAlloctor {
  uint32_t m_nextId = 0;
  uint32_t AllocHandleId() { return m_nextId++; }
};

class Renderer {
public:
  void Init();
  void Destroy();

  bool begin();
  void end();

  Model LoadMMDModel(const std::string &path, const std::string &mmdPath);
  void DrawMMDModel(Model &model);

  void createSDBuffers();
  void updateSDBuffers();

  void DrawMesh(Mesh meshHandle);
  void ReleaseMesh(Mesh meshHandle);

  Material LoadMaterial(const MMDMaterial &mat);
  void DrawMaterial(Material materialHandle);

private:
  void recordCommandBuffer(uint32_t imageInd);
  void RenderUi();

  HandleIdAlloctor m_meshHandleIdAlloctor, m_materialHandleIdAllocator;

  std::vector<GpuMesh> m_meshes;
  std::vector<GpuMaterial> m_materials;
  std::vector<Model> m_models;

  std::vector<vk::CommandBuffer> m_cmdBufs;
  vk::CommandBuffer m_currCmd;

  std::vector<vk::Semaphore> m_renderFinishSems;
  std::vector<vk::Semaphore> m_presentCompleteSems;
  std::vector<vk::Fence> m_drawFences;

  std::vector<ShaderDataBuffer> m_SDBufs;
  glm::vec3 eye{0.0f, 10.0f, 35.0f};
  glm::vec3 center{0.0f, 9.0f, 0.0f};
  float m_radius = 35.0f;
  glm::vec3 up = {0.0f, 1.0f, 0.0f};
  double start;

  Texture m_defaultTexture;

  uint32_t m_frameInd = 0;
  uint32_t m_imageInd = 0;
  uint32_t m_nextMeshId = 1;
};

} // namespace mase

#endif // RENDERER_H
