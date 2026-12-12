#ifndef TEXTURE_H
#define TEXTURE_H

#include "Context/Descriptor.h"
#include "vk_mem_alloc.h"
#include "vulkan/vulkan.hpp"
#include <cstdint>
#include <string_view>

namespace mase {

class Texture {
public:
  static Texture Load(std::string_view img_path);
  static Texture LoadFromData(void *data, uint32_t w, uint32_t h);
  Texture() = default;
  ~Texture();
  Texture(const Texture &) = delete;
  Texture &operator=(const Texture &) = delete;
  Texture(Texture &&) noexcept;
  Texture &operator=(Texture &&) noexcept;

private:
  void Init(void *data, uint32_t w, uint32_t h);
  void createStagingBuffer(vk::Buffer stagingBuffer,
                           VmaAllocation &stagingAllocation,
                           VmaAllocationInfo &stagingInfo);
  void createImage();
  void copyBufferToImage(vk::Buffer stagingBuffer);
  void createImageView();
  void transitionImageLayout(vk::CommandBuffer cmd, vk::ImageLayout oldLayout,
                             vk::ImageLayout newLayout);
  void updateDescriptorSet();

  uint32_t w = 0, h = 0;
  vk::DeviceSize size = 0;

  vk::Image m_img;
  VmaAllocation m_allocation = VK_NULL_HANDLE;
  vk::ImageView m_view;
  DescriptorManager::SetInfo m_setInfo;
};

} // namespace mase

#endif //! TEXTURE_H
