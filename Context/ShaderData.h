#ifndef MASE_SHADER_DATA_H
#define MASE_SHADER_DATA_H
#include "Context/Texture.h"
#include <glm/ext/matrix_float4x4.hpp>
#include <vulkan/vulkan.hpp>

struct PushConstants {
  VkDeviceAddress frameAddr;
  VkDeviceAddress matAddr;
};

struct ShaderData {
  glm::mat4 projection;
  glm::mat4 view;
  glm::mat4 model;
};

struct MaterialData {
  glm::vec4 texMulFactor{1.0f};
  glm::vec4 texAddFactor{0.0f};

  glm::vec4 toonTexMulFactor{1.0f};
  glm::vec4 toonTexAddFactor{0.0f};

  glm::vec4 sphereTexMulFactor{1.0f};
  glm::vec4 sphereTexAddFactor{0.0f};

  glm::vec4 lightPos{0.0f, -10.0f, 10.0f, 1.0f};
  glm::vec3 eyePos{10.0f};
  float specularPower = 0.0f;
  glm::vec3 diffuse{1.0f};
  float alpha = 1.0f;
  glm::vec4 ambient{0.0f};
  glm::vec4 specular{0.0f};
};

struct ShaderDataBuffer {
  VmaAllocation alloc{VK_NULL_HANDLE};
  VmaAllocationInfo allocInfo;
  VkBuffer buf{VK_NULL_HANDLE};
  VkDeviceAddress deviceAddr{};
};
#endif /* ifndef MASE_SHADER_DATA_H */
