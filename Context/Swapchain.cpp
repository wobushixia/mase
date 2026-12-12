#include "Swapchain.h"
#include "Context/Context.h"
#include "vulkan/vulkan.hpp"
#include <SDL3/SDL_video.h>
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace mase {

void Swapchain::querySwapchainInfo() {
  auto m_phyDevice = Context::GetInstance().m_phyDevice;
  auto formats =
      m_phyDevice.getSurfaceFormatsKHR(Context::GetInstance().GetSurface());
  m_info.format = formats[0];
  for (const auto &format : formats) {
    if (format.format == vk::Format::eR8G8B8A8Srgb &&
        format.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear) {
      m_info.format = format;
      break;
    }
  }

  auto capabilities = m_phyDevice.getSurfaceCapabilitiesKHR(
      Context::GetInstance().GetSurface());

  uint32_t imageCount = std::max(2u, capabilities.minImageCount);
  if (capabilities.maxImageCount != 0) {
    imageCount = std::min(imageCount, capabilities.maxImageCount);
  }
  m_info.imageCount = imageCount;

  int w = 0, h = 0;
  SDL_GetWindowSizeInPixels(Context::GetInstance().GetWindow().GetWindow(), &w,
                            &h);

  m_info.imageExtent.width = std::clamp<uint32_t>(
      w, capabilities.minImageExtent.width, capabilities.maxImageExtent.width);
  m_info.imageExtent.height =
      std::clamp<uint32_t>(h, capabilities.minImageExtent.height,
                           capabilities.maxImageExtent.height);

  m_info.transform = capabilities.currentTransform;

  auto presentModes = m_phyDevice.getSurfacePresentModesKHR(
      Context::GetInstance().GetSurface());

  m_info.presentMode = vk::PresentModeKHR::eFifo;
  for (auto presentMode : presentModes) {
    if (presentMode == vk::PresentModeKHR::eMailbox) {
      m_info.presentMode = presentMode;
      break;
    }
  }
}

void Swapchain::createDepthBuffer() {
  auto &instance = Context::GetInstance();
  std::vector<vk::Format> depthFormatList{vk::Format::eD32SfloatS8Uint,
                                          vk::Format::eD24UnormS8Uint};
  vk::Format depthFormat = vk::Format::eUndefined;
  for (auto format : depthFormatList) {
    auto props = instance.m_phyDevice.getFormatProperties(format);
    if (props.optimalTilingFeatures &
        vk::FormatFeatureFlagBits::eDepthStencilAttachment) {
      depthFormat = format;
      break;
    }
  }
  if (depthFormat == vk::Format::eUndefined)
    throw std::runtime_error("no depth format available");

  m_depth.format = VkFormat(depthFormat);

  auto extent = GetExtent();

  vk::ImageCreateInfo depthImageCI;
  depthImageCI.setImageType(vk::ImageType::e2D)
      .setFormat(depthFormat)
      .setExtent({extent.width, extent.height, 1})
      .setMipLevels(1)
      .setArrayLayers(1)
      .setSamples(vk::SampleCountFlagBits::e1)
      .setTiling(vk::ImageTiling::eOptimal)
      .setUsage(vk::ImageUsageFlagBits::eDepthStencilAttachment)
      .setInitialLayout(vk::ImageLayout::eUndefined);

  VmaAllocationCreateInfo allocCI{};
  allocCI.flags = VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT;
  allocCI.usage = VMA_MEMORY_USAGE_AUTO;

  VkImage rawImage = VK_NULL_HANDLE;
  vmaCreateImage(instance.m_allocator,
                 reinterpret_cast<const VkImageCreateInfo *>(&depthImageCI),
                 &allocCI, &rawImage, &m_depth.allocation, nullptr);
  m_depth.img = vk::Image(rawImage);

  vk::ImageViewCreateInfo depthViewCI;
  depthViewCI.setImage(m_depth.img)
      .setViewType(vk::ImageViewType::e2D)
      .setFormat(depthFormat)
      .setSubresourceRange(vk::ImageSubresourceRange{}
                               .setAspectMask(vk::ImageAspectFlagBits::eDepth |
                                              vk::ImageAspectFlagBits::eStencil)
                               .setBaseMipLevel(0)
                               .setLevelCount(1)
                               .setBaseArrayLayer(0)
                               .setLayerCount(1));
  m_depth.imgView = instance.m_device.createImageView(depthViewCI);

  auto cmd = instance.m_cmdMan.BeginSingleTimeCommands();

  vk::ImageAspectFlags depthAspect =
      vk::ImageAspectFlagBits::eDepth | vk::ImageAspectFlagBits::eStencil;
  transitionImageLayout(cmd, m_depth.img, vk::ImageLayout::eUndefined,
                        vk::ImageLayout::eDepthStencilAttachmentOptimal,
                        depthAspect, vk::AccessFlagBits2::eNone,
                        vk::AccessFlagBits2::eDepthStencilAttachmentWrite,
                        vk::PipelineStageFlagBits2::eTopOfPipe,
                        vk::PipelineStageFlagBits2::eEarlyFragmentTests);

  instance.m_cmdMan.EndSingleTimeCommands(cmd);
}

void Swapchain::createSwapchain() {
  vk::SwapchainCreateInfoKHR ci;
  ci.setClipped(true)
      .setImageArrayLayers(1)
      .setImageUsage(vk::ImageUsageFlagBits::eColorAttachment)
      .setSurface(Context::GetInstance().GetSurface())
      .setImageColorSpace(m_info.format.colorSpace)
      .setImageFormat(m_info.format.format)
      .setImageExtent(m_info.imageExtent)
      .setMinImageCount(m_info.imageCount);

  auto &qfpIndex = Context::GetInstance().m_qfpIndex;
  ci.setQueueFamilyIndices(qfpIndex).setImageSharingMode(
      vk::SharingMode::eExclusive);

  m_swapchain = Context::GetInstance().m_device.createSwapchainKHR(ci);
}

void Swapchain::createImageViews() {
  m_images = Context::GetInstance().m_device.getSwapchainImagesKHR(m_swapchain);

  m_imageViews.resize(m_images.size());
  for (size_t i = 0; i < m_imageViews.size(); i++) {
    vk::ImageViewCreateInfo ci;
    vk::ComponentMapping mapping;
    vk::ImageSubresourceRange range;

    range.setBaseArrayLayer(0)
        .setLayerCount(1)
        .setBaseMipLevel(0)
        .setLevelCount(1)
        .setAspectMask(vk::ImageAspectFlagBits::eColor);

    ci.setImage(m_images[i])
        .setViewType(vk::ImageViewType::e2D)
        .setComponents(mapping)
        .setFormat(m_info.format.format)
        .setSubresourceRange(range);

    m_imageViews[i] = Context::GetInstance().m_device.createImageView(ci);
  }
}

void Swapchain::transitionImageLayout(vk::CommandBuffer cmdBuf, vk::Image img,
                                      vk::ImageLayout old_layout,
                                      vk::ImageLayout new_layout,
                                      vk::ImageAspectFlags aspect_mask,
                                      vk::AccessFlags2 src_access_mask,
                                      vk::AccessFlags2 dst_access_mask,
                                      vk::PipelineStageFlags2 src_stage_mask,
                                      vk::PipelineStageFlags2 dst_stage_mask) {
  vk::ImageMemoryBarrier2 barrier = {src_stage_mask,
                                     src_access_mask,
                                     dst_stage_mask,
                                     dst_access_mask,
                                     old_layout,
                                     new_layout,
                                     VK_QUEUE_FAMILY_IGNORED,
                                     VK_QUEUE_FAMILY_IGNORED,
                                     img,
                                     {aspect_mask, 0, 1, 0, 1}};

  vk::DependencyInfo dependency_info;
  dependency_info.setDependencyFlags({})
      .setImageMemoryBarrierCount(1)
      .setPImageMemoryBarriers(&barrier);

  cmdBuf.pipelineBarrier2(dependency_info);
}

void Swapchain::Init() {
  querySwapchainInfo();
  createSwapchain();
  createImageViews();
  createDepthBuffer();
}

void Swapchain::recreate() {
  Context::GetInstance().m_device.waitIdle();
  {
    Destroy();
    Init();
  }
}

void Swapchain::Destroy() {
  auto &instance = Context::GetInstance();
  if (m_depth.imgView) {
    instance.m_device.destroyImageView(m_depth.imgView);
    m_depth.imgView = VK_NULL_HANDLE;
  }

  if (m_depth.img != VK_NULL_HANDLE) {
    vmaDestroyImage(instance.m_allocator, m_depth.img, m_depth.allocation);
    m_depth.img = VK_NULL_HANDLE;
    m_depth.allocation = VK_NULL_HANDLE;
  }

  for (auto &imageView : m_imageViews)
    Context::GetInstance().m_device.destroyImageView(imageView);

  Context::GetInstance().m_device.destroySwapchainKHR(m_swapchain);
}

} // namespace mase
