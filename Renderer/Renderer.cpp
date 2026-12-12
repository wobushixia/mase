#include "Renderer/Renderer.h"
#include "Context/Context.h"
#include "imgui.h"
#include "imgui_impl_vulkan.h"
#include "vulkan/vulkan.hpp"
#include <cstdint>
#include <stdexcept>

namespace mase {

void Renderer::Init() {
  m_cmdBufs = Context::GetInstance().m_cmdMan.allocCommandBuffers(
      Context::GetInstance().MAX_FRAMES_IN_FLIGHT);

  vk::SemaphoreCreateInfo sem_ci;
  for (size_t i = 0; i < Context::GetInstance().m_swapchain.m_images.size();
       i++) {
    m_renderFinishSems.emplace_back(
        Context::GetInstance().m_device.createSemaphore(sem_ci));
  }

  vk::FenceCreateInfo fence_ci;
  fence_ci.setFlags(vk::FenceCreateFlagBits::eSignaled);

  for (size_t i = 0; i < Context::GetInstance().MAX_FRAMES_IN_FLIGHT; i++) {
    m_presentCompleteSems.emplace_back(
        Context::GetInstance().m_device.createSemaphore(sem_ci));
    m_drawFences.emplace_back(
        Context::GetInstance().m_device.createFence(fence_ci));
  }
}

void Renderer::Render() {
  auto &instance = Context::GetInstance();
  auto &device = Context::GetInstance().m_device;

  auto fenceRes =
      device.waitForFences(m_drawFences[m_frameInd], VK_TRUE, UINT64_MAX);
  if (fenceRes != vk::Result::eSuccess)
    throw std::runtime_error("wait for fence FAILED");

  auto [res, imageInd] =
      device.acquireNextImageKHR(instance.m_swapchain.m_swapchain, UINT64_MAX,
                                 m_presentCompleteSems[m_frameInd], nullptr);

  if (res == vk::Result::eErrorOutOfDateKHR) {
    instance.m_swapchain.recreate();
    return;
  }

  device.resetFences(m_drawFences[m_frameInd]);

  recordCommandBuffer(imageInd);

  vk::PipelineStageFlags waitDestinationStageMask(
      vk::PipelineStageFlagBits::eColorAttachmentOutput);

  vk::SubmitInfo submitI;
  submitI.setWaitSemaphoreCount(1)
      .setPWaitSemaphores(&m_presentCompleteSems[m_frameInd])
      .setPWaitDstStageMask(&waitDestinationStageMask)
      .setCommandBufferCount(1)
      .setPCommandBuffers(&m_cmdBufs[m_frameInd])
      .setSignalSemaphoreCount(1)
      .setPSignalSemaphores(&m_renderFinishSems[imageInd]);
  instance.m_queue.submit(submitI, m_drawFences[m_frameInd]);

  vk::PresentInfoKHR presentInfoKHR;
  presentInfoKHR.setWaitSemaphoreCount(1)
      .setPWaitSemaphores(&m_renderFinishSems[imageInd])
      .setSwapchainCount(1)
      .setPSwapchains(&instance.m_swapchain.m_swapchain)
      .setPImageIndices(&imageInd);
  res = instance.m_queue.presentKHR(presentInfoKHR);
  switch (res) {
  case vk::Result::eSuccess:
    break;
  case vk::Result::eSuboptimalKHR:
    instance.m_swapchain.recreate();
    break;
  case vk::Result::eErrorOutOfDateKHR:
    instance.m_swapchain.recreate();
    break;
  default:
    break; // an unexpected result is returned!
  }
  m_frameInd = (m_frameInd + 1) % instance.MAX_FRAMES_IN_FLIGHT;
}

void Renderer::recordCommandBuffer(uint32_t imageInd) {
  auto &instance = Context::GetInstance();
  auto &m_cmdBuf = m_cmdBufs[m_frameInd];

  vk::CommandBufferBeginInfo bi{};

  m_cmdBuf.begin(bi);

  instance.m_swapchain.transitionImageLayout(
      m_cmdBuf, instance.m_swapchain.m_images[imageInd],
      vk::ImageLayout::eUndefined, vk::ImageLayout::eColorAttachmentOptimal,
      vk::ImageAspectFlagBits::eColor, {},
      vk::AccessFlagBits2::eColorAttachmentWrite,
      vk::PipelineStageFlagBits2::eColorAttachmentOutput,
      vk::PipelineStageFlagBits2::eColorAttachmentOutput);

  instance.m_swapchain.transitionImageLayout(
      m_cmdBuf, instance.m_swapchain.m_depth.img, vk::ImageLayout::eUndefined,
      vk::ImageLayout::eDepthStencilAttachmentOptimal,
      vk::ImageAspectFlagBits::eDepth | vk::ImageAspectFlagBits::eStencil,
      vk::AccessFlagBits2::eNone,
      vk::AccessFlagBits2::eDepthStencilAttachmentWrite,
      vk::PipelineStageFlagBits2::eTopOfPipe,
      vk::PipelineStageFlagBits2::eEarlyFragmentTests);

  vk::ClearValue clearColor = vk::ClearColorValue(0.0f, 0.0f, 0.0f, 1.0f);
  vk::ClearValue clearDepth = vk::ClearDepthStencilValue(1.0f, 0);

  vk::RenderingAttachmentInfo attachmentInfo;
  attachmentInfo.setImageView(instance.m_swapchain.m_imageViews[imageInd])
      .setImageLayout(vk::ImageLayout::eColorAttachmentOptimal)
      .setLoadOp(vk::AttachmentLoadOp::eClear)
      .setStoreOp(vk::AttachmentStoreOp::eStore)
      .setClearValue(clearColor);

  vk::RenderingInfo renderingInfo;
  vk::RenderingAttachmentInfo depthAttachment;
  depthAttachment
      .setImageView(Context::GetInstance().m_swapchain.m_depth.imgView)
      .setImageLayout(vk::ImageLayout::eDepthStencilAttachmentOptimal)
      .setLoadOp(vk::AttachmentLoadOp::eClear)
      .setStoreOp(vk::AttachmentStoreOp::eDontCare)
      .setClearValue(clearDepth);

  renderingInfo.setRenderArea({{0, 0}, instance.m_swapchain.GetExtent()})
      .setLayerCount(1)
      .setColorAttachmentCount(1)
      .setPColorAttachments(&attachmentInfo)
      .setPDepthAttachment(&depthAttachment);

  m_cmdBuf.beginRendering(&renderingInfo);

  m_cmdBuf.bindPipeline(vk::PipelineBindPoint::eGraphics,
                        instance.m_pipeline.m_pipeline);

  m_cmdBuf.setViewport(
      0,
      vk::Viewport(0.0f, 0.0f,
                   static_cast<float>(instance.m_swapchain.GetExtent().width),
                   static_cast<float>(instance.m_swapchain.GetExtent().height),
                   0.0f, 1.0f));
  m_cmdBuf.setScissor(
      0, vk::Rect2D(vk::Offset2D(0, 0), instance.m_swapchain.GetExtent()));

  m_cmdBuf.pushConstants<VkDeviceAddress>(
      instance.m_pipeline.m_pipelineLayout, vk::ShaderStageFlagBits::eVertex, 0,
      instance.m_SDBufs[m_frameInd].deviceAddr);
  vk::DeviceSize offset = 0;
  vk::Buffer _vBuf = instance.vBuffer.buffer;
  m_cmdBuf.bindVertexBuffers(0, 1, &_vBuf, &offset);

  vk::DeviceSize indexOffset = instance.vBuffer.indexOffset;
  m_cmdBuf.bindIndexBuffer(instance.vBuffer.buffer, indexOffset,
                           vk::IndexType::eUint32);

  m_cmdBuf.drawIndexed(instance.m_indexCount, 1, 0, 0, 0);

  m_cmdBuf.endRendering();

  vk::RenderingAttachmentInfo uiAtt{};
  uiAtt.setImageView(instance.m_swapchain.m_imageViews[imageInd])
      .setImageLayout(vk::ImageLayout::eColorAttachmentOptimal)
      .setLoadOp(vk::AttachmentLoadOp::eLoad)
      .setStoreOp(vk::AttachmentStoreOp::eStore);

  vk::RenderingInfo uiRen{};
  uiRen.setRenderArea({{0, 0}, instance.m_swapchain.GetExtent()})
      .setLayerCount(1)
      .setColorAttachmentCount(1)
      .setPColorAttachments(&uiAtt);

  m_cmdBuf.beginRendering(uiRen);
  if (ImGui::GetDrawData()) {
    ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(),
                                    static_cast<VkCommandBuffer>(m_cmdBuf));
  }

  m_cmdBuf.endRendering();

  instance.m_swapchain.transitionImageLayout(
      m_cmdBuf, instance.m_swapchain.m_images[imageInd],
      vk::ImageLayout::eColorAttachmentOptimal, vk::ImageLayout::ePresentSrcKHR,
      vk::ImageAspectFlagBits::eColor,
      vk::AccessFlagBits2::eColorAttachmentWrite, {},
      vk::PipelineStageFlagBits2::eColorAttachmentOutput,
      vk::PipelineStageFlagBits2::eBottomOfPipe);

  m_cmdBuf.end();
}

void Renderer::Destroy() {
  auto &device = Context::GetInstance().m_device;

  for (auto &fence : m_drawFences) {
    device.destroyFence(fence);
  }

  for (auto &sem : m_presentCompleteSems) {
    device.destroySemaphore(sem);
  }

  for (auto &sem : m_renderFinishSems) {
    device.destroySemaphore(sem);
  }
}

void Renderer::DrawLine(glm::vec3 p1, glm::vec3 p2) {}

} // namespace mase
