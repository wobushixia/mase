#ifndef RENDERER_H
#define RENDERER_H

#include "vulkan/vulkan.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <stdint.h>
#include <string>
#include <vector>
#include <vk_mem_alloc.h>
#include <vulkan/vulkan.hpp>

namespace mase {

constexpr uint32_t kInvalidHandle = 0;
using Mesh = uint32_t;

struct Vertex {
  glm::vec3 pos;
  glm::vec3 normal;
  glm::vec2 uv;
};

struct GpuMesh {
  VkBuffer buffer = VK_NULL_HANDLE;
  VmaAllocation allocation = VK_NULL_HANDLE;

  uint32_t indexCount = 0;
  uint32_t vertexCount = 0;
  VkDeviceSize indexOffset = 0;
  VkDeviceSize vertexOffset = 0;
};

class Renderer {
public:
  void Init();
  void Destroy();

  bool begin();
  void end();

  Mesh LoadMMDModel(const std::string &path);
  void DrawMesh(Mesh meshHandle);
  void ReleaseMesh(Mesh meshHandle);

private:
  void recordCommandBuffer(uint32_t imageInd);

  Mesh AllocHandleId() { return m_nextMeshId++; };

  std::vector<GpuMesh> m_meshes;

  std::vector<vk::CommandBuffer> m_cmdBufs;
  vk::CommandBuffer m_currCmd;

  std::vector<vk::Semaphore> m_renderFinishSems;
  std::vector<vk::Semaphore> m_presentCompleteSems;
  std::vector<vk::Fence> m_drawFences;

  uint32_t m_frameInd = 0;
  uint32_t m_imageInd = 0;
  uint32_t m_nextMeshId = 1;
};
} // namespace mase

#endif // RENDERER_H
