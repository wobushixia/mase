#include "Renderer/Renderer.h"
#include "Context/Context.h"
#include "Context/Swapchain.h"
#include "Model/MMDModel.h"
#include "imgui.h"
#include "imgui_impl_vulkan.h"
#include "vulkan/vulkan.hpp"
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <vulkan/vulkan_core.h>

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

  m_meshes.emplace_back();
}

Mesh Renderer::LoadMMDModel(const std::string &path) {
  mase::MMDModel model;
  if (!model.Load(path))
    throw std::runtime_error("load MMDModel Failed");

  auto positions = model.GetPositions();
  auto normals = model.GetNormals();
  auto uvs = model.GetUVs();

  std::vector<uint32_t> indices;
  uint32_t count = model.GetIndexCount();

  if (model.GetIndexElementSize() == 1) {
    uint8_t *raw_indices = (uint8_t *)model.GetIndices();
    indices.assign(raw_indices, raw_indices + count);
  } else if (model.GetIndexElementSize() == 2) {
    uint16_t *raw_indices = (uint16_t *)model.GetIndices();
    indices.assign(raw_indices, raw_indices + count);
  } else if (model.GetIndexElementSize() == 4) {
    uint32_t *raw_indices = (uint32_t *)model.GetIndices();
    indices.assign(raw_indices, raw_indices + count);
  }

  std::vector<Vertex> vertices;
  vertices.resize(positions.size());

  for (size_t i = 0; i < vertices.size(); i++) {
    vertices[i].pos = positions[i];
    vertices[i].normal = normals[i];
    vertices[i].uv = uvs[i];
  }

  GpuMesh gpu;

  VkDeviceSize vBufSize = sizeof(Vertex) * vertices.size();
  VkDeviceSize iBufSize = sizeof(uint32_t) * indices.size();

  VkBufferCreateInfo bufferCI{.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
                              .size = vBufSize + iBufSize,
                              .usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
                                       VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                                       VK_BUFFER_USAGE_TRANSFER_DST_BIT};

  VmaAllocationCreateInfo bufferAllocCI{
      .flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
               VMA_ALLOCATION_CREATE_MAPPED_BIT,
      .usage = VMA_MEMORY_USAGE_AUTO};

  VmaAllocationInfo bufferAllocInfo{};
  vmaCreateBuffer(Context::GetInstance().m_allocator, &bufferCI, &bufferAllocCI,
                  &gpu.buffer, &gpu.allocation, &bufferAllocInfo);

  memcpy(bufferAllocInfo.pMappedData, vertices.data(), vBufSize);
  memcpy(reinterpret_cast<char *>(bufferAllocInfo.pMappedData) + vBufSize,
         indices.data(), iBufSize);

  gpu.vertexCount = static_cast<uint32_t>(vertices.size());
  gpu.indexCount = static_cast<uint32_t>(indices.size());
  gpu.vertexOffset = 0;
  gpu.indexOffset = vBufSize;

  const uint32_t handle = AllocHandleId();
  m_meshes.push_back(std::move(gpu));

  return handle;
}

void Renderer::DrawMesh(Mesh meshHandle) {
  auto &ctx = Context::GetInstance();
  auto &mesh = m_meshes[meshHandle];
  auto &cmd = m_currCmd;

  cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, ctx.m_pipeline.m_pipeline);
  cmd.setViewport(
      0, vk::Viewport(
             0, 0, static_cast<float>(ctx.m_swapchain.GetExtent().width),
             static_cast<float>(ctx.m_swapchain.GetExtent().height), 0, 1));
  cmd.setScissor(0, vk::Rect2D({0, 0}, ctx.m_swapchain.GetExtent()));

  cmd.pushConstants<VkDeviceAddress>(ctx.m_pipeline.m_pipelineLayout,
                                     vk::ShaderStageFlagBits::eVertex, 0,
                                     ctx.m_SDBufs[m_frameInd].deviceAddr);

  vk::Buffer buf = mesh.buffer;
  cmd.bindVertexBuffers(0, 1, &buf, &mesh.vertexOffset);

  cmd.bindIndexBuffer(mesh.buffer, mesh.indexOffset, vk::IndexType::eUint32);

  cmd.drawIndexed(mesh.indexCount, 1, 0, 0, 0);
}

void Renderer::ReleaseMesh(Mesh meshHandle) {
  auto &gpu = m_meshes[meshHandle];
  if (gpu.buffer == VK_NULL_HANDLE)
    return;

  vmaDestroyBuffer(Context::GetInstance().m_allocator, gpu.buffer,
                   gpu.allocation);
  gpu.buffer = VK_NULL_HANDLE;
  gpu.allocation = VK_NULL_HANDLE;
}

bool Renderer::begin() {
  auto &ctx = Context::GetInstance();
  auto &device = ctx.m_device;

  auto fenceRes =
      device.waitForFences(m_drawFences[m_frameInd], VK_TRUE, UINT64_MAX);
  if (fenceRes != vk::Result::eSuccess)
    throw std::runtime_error("wait for fence FAILED");

  auto [res, imageInd] =
      device.acquireNextImageKHR(ctx.m_swapchain.m_swapchain, UINT64_MAX,
                                 m_presentCompleteSems[m_frameInd], nullptr);

  if (res == vk::Result::eErrorOutOfDateKHR) {
    ctx.m_swapchain.recreate();
    return false;
  }

  m_imageInd = imageInd;
  device.resetFences(m_drawFences[m_frameInd]);

  m_currCmd = m_cmdBufs[m_frameInd];
  vk::CommandBufferBeginInfo bi{};
  m_currCmd.begin(bi);

  ctx.m_swapchain.transitionImageLayout(
      m_currCmd, ctx.m_swapchain.m_images[m_imageInd],
      vk::ImageLayout::eUndefined, vk::ImageLayout::eColorAttachmentOptimal,
      vk::ImageAspectFlagBits::eColor, {},
      vk::AccessFlagBits2::eColorAttachmentWrite,
      vk::PipelineStageFlagBits2::eColorAttachmentOutput,
      vk::PipelineStageFlagBits2::eColorAttachmentOutput);

  ctx.m_swapchain.transitionImageLayout(
      m_currCmd, ctx.m_swapchain.m_depth.img, vk::ImageLayout::eUndefined,
      vk::ImageLayout::eDepthStencilAttachmentOptimal,
      vk::ImageAspectFlagBits::eDepth | vk::ImageAspectFlagBits::eStencil,
      vk::AccessFlagBits2::eNone,
      vk::AccessFlagBits2::eDepthStencilAttachmentWrite,
      vk::PipelineStageFlagBits2::eTopOfPipe,
      vk::PipelineStageFlagBits2::eEarlyFragmentTests);

  vk::ClearValue clearColor = vk::ClearColorValue(0.0f, 0.0f, 0.0f, 1.0f);
  vk::ClearValue clearDepth = vk::ClearDepthStencilValue(1.0f, 0);

  vk::RenderingAttachmentInfo colorAtt{};
  colorAtt.setImageView(ctx.m_swapchain.m_imageViews[m_imageInd])
      .setImageLayout(vk::ImageLayout::eColorAttachmentOptimal)
      .setLoadOp(vk::AttachmentLoadOp::eClear)
      .setStoreOp(vk::AttachmentStoreOp::eStore)
      .setClearValue(clearColor);

  vk::RenderingAttachmentInfo depthAtt{};
  depthAtt.setImageView(ctx.m_swapchain.m_depth.imgView)
      .setImageLayout(vk::ImageLayout::eDepthStencilAttachmentOptimal)
      .setLoadOp(vk::AttachmentLoadOp::eClear)
      .setStoreOp(vk::AttachmentStoreOp::eDontCare)
      .setClearValue(clearDepth);

  vk::RenderingInfo ren{};
  ren.setRenderArea({{0, 0}, ctx.m_swapchain.GetExtent()})
      .setLayerCount(1)
      .setColorAttachmentCount(1)
      .setPColorAttachments(&colorAtt)
      .setPDepthAttachment(&depthAtt);

  m_currCmd.beginRendering(&ren);

  return true;
}

void Renderer::end() {
  auto &ctx = Context::GetInstance();
  auto &cmd = m_currCmd;

  cmd.endRendering();

  vk::RenderingAttachmentInfo uiAtt{};
  uiAtt.setImageView(ctx.m_swapchain.m_imageViews[m_imageInd])
      .setImageLayout(vk::ImageLayout::eColorAttachmentOptimal)
      .setLoadOp(vk::AttachmentLoadOp::eLoad)
      .setStoreOp(vk::AttachmentStoreOp::eStore);

  vk::RenderingInfo uiRen{};
  uiRen.setRenderArea({{0, 0}, ctx.m_swapchain.GetExtent()})
      .setLayerCount(1)
      .setColorAttachmentCount(1)
      .setPColorAttachments(&uiAtt);

  cmd.beginRendering(uiRen);
  if (ImGui::GetDrawData()) {
    ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(),
                                    static_cast<VkCommandBuffer>(cmd));
  }
  cmd.endRendering();

  ctx.m_swapchain.transitionImageLayout(
      cmd, ctx.m_swapchain.m_images[m_imageInd],
      vk::ImageLayout::eColorAttachmentOptimal, vk::ImageLayout::ePresentSrcKHR,
      vk::ImageAspectFlagBits::eColor,
      vk::AccessFlagBits2::eColorAttachmentWrite, {},
      vk::PipelineStageFlagBits2::eColorAttachmentOutput,
      vk::PipelineStageFlagBits2::eBottomOfPipe);

  cmd.end();

  vk::PipelineStageFlags waitStage(
      vk::PipelineStageFlagBits::eColorAttachmentOutput);
  vk::SubmitInfo submitI;
  submitI.setWaitSemaphoreCount(1)
      .setPWaitSemaphores(&m_presentCompleteSems[m_frameInd])
      .setPWaitDstStageMask(&waitStage)
      .setCommandBufferCount(1)
      .setPCommandBuffers(&m_cmdBufs[m_frameInd])
      .setSignalSemaphoreCount(1)
      .setPSignalSemaphores(&m_renderFinishSems[m_imageInd]);
  ctx.m_queue.submit(submitI, m_drawFences[m_frameInd]);

  vk::PresentInfoKHR presentInfo;
  presentInfo.setWaitSemaphoreCount(1)
      .setPWaitSemaphores(&m_renderFinishSems[m_imageInd])
      .setSwapchainCount(1)
      .setPSwapchains(&ctx.m_swapchain.m_swapchain)
      .setPImageIndices(&m_imageInd);

  auto res = ctx.m_queue.presentKHR(presentInfo);
  if (res == vk::Result::eSuboptimalKHR ||
      res == vk::Result::eErrorOutOfDateKHR) {
    ctx.m_swapchain.recreate();
  }

  m_frameInd = (m_frameInd + 1) % ctx.MAX_FRAMES_IN_FLIGHT;
}

void Renderer::Destroy() {
  auto &device = Context::GetInstance().m_device;
  device.waitIdle();

  for (size_t i = 1; i < m_meshes.size(); i++) {
    if (m_meshes[i].buffer) {
      ReleaseMesh(i);
    }
  }
  m_meshes.clear();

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

} // namespace mase
