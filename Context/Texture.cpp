#define STB_IMAGE_IMPLEMENTATION
#include <cstdint>
#include <string_view>
#define VMA_CAST(x) reinterpret_cast<decltype(x)::NativeType *>(&x)

#include "Context/Context.h"
#include "Context/Logger.h"
#include "Context/Texture.h"
#include "stb_image.h"
#include <cstring>
#include <stdexcept>
#include <utility>

namespace mase {

Texture Texture::Load(std::string_view img_path) {
  int w_ = 0, h_ = 0, channel = 0;

  stbi_uc *pixels =
      stbi_load(img_path.data(), &w_, &h_, &channel, STBI_rgb_alpha);

  Texture tex;
  if (!pixels) {
    MASE_WARN("材质加载失败，已自动跳过, {}", img_path);
    return tex;
  }

  tex.w = static_cast<uint32_t>(w_);
  tex.h = static_cast<uint32_t>(h_);
  tex.Init(pixels, w_, h_);
  stbi_image_free(pixels);
  return tex;
}

Texture Texture::LoadFromData(void *data, uint32_t w, uint32_t h) {
  Texture tex;
  tex.w = static_cast<uint32_t>(w);
  tex.h = static_cast<uint32_t>(h);
  tex.Init(data, w, h);
  return tex;
}

void Texture::Init(void *data, uint32_t w, uint32_t h) {
  size = static_cast<vk::DeviceSize>(w) * h * 4;

  auto &instance = Context::GetInstance();

  vk::Buffer stagingBuffer;
  VmaAllocation stagingAllocation = VK_NULL_HANDLE;
  VmaAllocationInfo stagingInfo{};

  createStagingBuffer(stagingBuffer, stagingAllocation, stagingInfo);
  std::memcpy(stagingInfo.pMappedData, data, size);
  vmaFlushAllocation(instance.m_allocator, stagingAllocation, 0, size);

  createImage();
  copyBufferToImage(stagingBuffer);
  createImageView();

  vmaDestroyBuffer(instance.m_allocator, stagingBuffer, stagingAllocation);

  m_setInfo = instance.m_descMan.AllocSet();
  updateDescriptorSet();
}

void Texture::updateDescriptorSet() {
  vk::WriteDescriptorSet writer;
  vk::DescriptorImageInfo imageInfo;
  imageInfo.setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal)
      .setImageView(m_view)
      .setSampler(Context::GetInstance().m_sampler);
  writer.setImageInfo(imageInfo)
      .setDstBinding(0)
      .setDstArrayElement(0)
      .setDstSet(m_setInfo.set)
      .setDescriptorCount(1)
      .setDescriptorType(vk::DescriptorType::eCombinedImageSampler);
  Context::GetInstance().m_device.updateDescriptorSets(writer, {});
}

Texture::~Texture() {
  auto &instance = Context::GetInstance();

  if (m_setInfo.set)
    instance.m_descMan.FreeSet(m_setInfo);
  if (m_view)
    instance.m_device.destroyImageView(m_view);
  if (m_img != VK_NULL_HANDLE)
    vmaDestroyImage(instance.m_allocator, m_img, m_allocation);
}

Texture::Texture(Texture &&other) noexcept
    : w(other.w), h(other.h), size(other.size), m_img(other.m_img),
      m_allocation(other.m_allocation), m_view(other.m_view),
      m_setInfo(other.m_setInfo) {
  other.w = other.h = 0;
  other.size = 0;
  other.m_img = VK_NULL_HANDLE;
  other.m_allocation = VK_NULL_HANDLE;
  other.m_view = nullptr;
  other.m_setInfo = {};
}

Texture &Texture::operator=(Texture &&other) noexcept {
  if (this != &other) {
    this->~Texture();
    new (this) Texture(std::move(other));
  }
  return *this;
}

void Texture::createStagingBuffer(vk::Buffer &stagingBuffer,
                                  VmaAllocation &stagingAllocation,
                                  VmaAllocationInfo &stagingInfo) {
  auto &instance = Context::GetInstance();

  vk::BufferCreateInfo stagingCI{};
  stagingCI.setSize(size).setUsage(vk::BufferUsageFlagBits::eTransferSrc);

  VmaAllocationCreateInfo stagingAllocCI{};
  stagingAllocCI.usage = VMA_MEMORY_USAGE_CPU_TO_GPU;
  stagingAllocCI.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT;

  VkBuffer _buf = stagingBuffer;
  VmaAllocationInfo info{};
  if (vmaCreateBuffer(instance.m_allocator, VMA_CAST(stagingCI),
                      &stagingAllocCI, &_buf, &stagingAllocation,
                      &info) != VK_SUCCESS) {
    throw std::runtime_error("Failed to create staging buffer");
  }
  stagingBuffer = _buf;
  stagingInfo = info;
}

void Texture::createImage() {
  auto &instance = Context::GetInstance();

  vk::ImageCreateInfo imgCI;
  imgCI.setImageType(vk::ImageType::e2D)
      .setArrayLayers(1)
      .setMipLevels(1)
      .setExtent({w, h, 1})
      .setFormat(vk::Format::eR8G8B8A8Srgb)
      .setTiling(vk::ImageTiling::eOptimal)
      .setInitialLayout(vk::ImageLayout::eUndefined)
      .setUsage(vk::ImageUsageFlagBits::eTransferDst |
                vk::ImageUsageFlagBits::eSampled)
      .setSamples(vk::SampleCountFlagBits::e1);

  VmaAllocationCreateInfo texImageAllocCI{};
  texImageAllocCI.usage = VMA_MEMORY_USAGE_AUTO;

  if (vmaCreateImage(instance.m_allocator, VMA_CAST(imgCI), &texImageAllocCI,
                     VMA_CAST(m_img), &m_allocation, nullptr) != VK_SUCCESS) {
    throw std::runtime_error("Failed to create texture image");
  }
}

void Texture::transitionImageLayout(vk::CommandBuffer cmd,
                                    vk::ImageLayout oldLayout,
                                    vk::ImageLayout newLayout) {
  vk::ImageMemoryBarrier2 barrier;
  barrier.setOldLayout(oldLayout)
      .setNewLayout(newLayout)
      .setSrcQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
      .setDstQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
      .setImage(m_img)
      .setSubresourceRange({vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1});

  if (oldLayout == vk::ImageLayout::eUndefined &&
      newLayout == vk::ImageLayout::eTransferDstOptimal) {
    barrier.setSrcStageMask(vk::PipelineStageFlagBits2::eTopOfPipe)
        .setSrcAccessMask(vk::AccessFlagBits2::eNone)
        .setDstStageMask(vk::PipelineStageFlagBits2::eTransfer)
        .setDstAccessMask(vk::AccessFlagBits2::eTransferWrite);
  } else if (oldLayout == vk::ImageLayout::eTransferDstOptimal &&
             newLayout == vk::ImageLayout::eShaderReadOnlyOptimal) {
    barrier.setSrcStageMask(vk::PipelineStageFlagBits2::eTransfer)
        .setSrcAccessMask(vk::AccessFlagBits2::eTransferWrite)
        .setDstStageMask(vk::PipelineStageFlagBits2::eFragmentShader)
        .setDstAccessMask(vk::AccessFlagBits2::eShaderRead);
  } else {
    throw std::runtime_error("unsupported layout transition");
  }

  vk::DependencyInfo dep;
  dep.setImageMemoryBarriers(barrier);
  cmd.pipelineBarrier2(dep);
}

void Texture::copyBufferToImage(vk::Buffer &stagingBuffer) {
  auto &instance = Context::GetInstance();

  auto cmd = instance.m_cmdMan.BeginSingleTimeCommands();

  transitionImageLayout(cmd, vk::ImageLayout::eUndefined,
                        vk::ImageLayout::eTransferDstOptimal);

  vk::BufferImageCopy region;
  region.setBufferOffset(0)
      .setBufferRowLength(0)
      .setBufferImageHeight(0)
      .setImageSubresource({vk::ImageAspectFlagBits::eColor, 0, 0, 1})
      .setImageOffset({0, 0, 0})
      .setImageExtent({w, h, 1});

  cmd.copyBufferToImage(stagingBuffer, m_img,
                        vk::ImageLayout::eTransferDstOptimal, region);

  transitionImageLayout(cmd, vk::ImageLayout::eTransferDstOptimal,
                        vk::ImageLayout::eShaderReadOnlyOptimal);

  instance.m_cmdMan.EndSingleTimeCommands(cmd);
}

void Texture::createImageView() {
  auto &instance = Context::GetInstance();

  vk::ImageViewCreateInfo createInfo;
  vk::ImageSubresourceRange range;
  range.setAspectMask(vk::ImageAspectFlagBits::eColor)
      .setBaseArrayLayer(0)
      .setLayerCount(1)
      .setLevelCount(1)
      .setBaseMipLevel(0);

  createInfo.setImage(m_img)
      .setViewType(vk::ImageViewType::e2D)
      .setFormat(vk::Format::eR8G8B8A8Srgb)
      .setSubresourceRange(range);

  m_view = instance.m_device.createImageView(createInfo);
}

} // namespace mase
