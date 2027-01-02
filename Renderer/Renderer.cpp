#include "Renderer/Renderer.h"
#include "Base/Time.h"
#include "Context/Context.h"
#include "Context/Logger.h"
#include "Context/Swapchain.h"
#include "Context/Texture.h"
#include "Model/MMDMaterial.h"
#include "Model/MMDModel.h"
#include "vulkan/vulkan.hpp"
#include <cstdint>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <stdexcept>
#include <utility>
#include <vulkan/vulkan_core.h>

namespace mase {

void Renderer::Init() {
  m_cmdBufs =
      Context::GetInstance().m_cmdMan.allocCommandBuffers(MAX_FRAMES_IN_FLIGHT);

  vk::SemaphoreCreateInfo sem_ci;
  for (size_t i = 0; i < Context::GetInstance().m_swapchain.m_images.size();
       i++) {
    m_renderFinishSems.emplace_back(
        Context::GetInstance().m_device.createSemaphore(sem_ci));
  }

  vk::FenceCreateInfo fence_ci;
  fence_ci.setFlags(vk::FenceCreateFlagBits::eSignaled);

  for (size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
    m_presentCompleteSems.emplace_back(
        Context::GetInstance().m_device.createSemaphore(sem_ci));
    m_drawFences.emplace_back(
        Context::GetInstance().m_device.createFence(fence_ci));
  }

  uint32_t white = 0xFFFFFFFF;
  m_defaultTexture = Texture::LoadFromData(&white, 1, 1);
  createSDBuffers();
  start = GetTime();
}

void Renderer::RenderUi() {
  auto &uiMan = Context::GetInstance().m_uiMan;
  uiMan.Begin();
  ImGui::Begin("Mase");
  static float t = 0.0f;
  ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
  ImGui::DragFloat3("eye", &eye.x);
  ImGui::DragFloat3("center", &center.x);
  ImGui::DragFloat3("up", &up.x);
  ImGui::DragFloat("radius", &m_radius);
  ImGui::End();
  uiMan.End();
}

Model Renderer::LoadMMDModel(const std::string &path,
                             const std::string &mmdpath) {
  mase::MMDModel model;
  if (!model.Load(path, mmdpath))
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

  GpuMesh gpu{};
  gpu.buffer = VK_NULL_HANDLE;
  gpu.allocation = VK_NULL_HANDLE;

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
  if (vmaCreateBuffer(Context::GetInstance().m_allocator, &bufferCI,
                      &bufferAllocCI, &gpu.buffer, &gpu.allocation,
                      &bufferAllocInfo) != VK_SUCCESS) {
    throw std::runtime_error("Failed to create mesh buffer");
  }

  memcpy(bufferAllocInfo.pMappedData, vertices.data(), vBufSize);
  memcpy(reinterpret_cast<char *>(bufferAllocInfo.pMappedData) + vBufSize,
         indices.data(), iBufSize);

  gpu.vertexCount = static_cast<uint32_t>(vertices.size());
  gpu.indexCount = static_cast<uint32_t>(indices.size());
  gpu.vertexOffset = 0;
  gpu.indexOffset = vBufSize;

  const uint32_t handle = m_meshHandleIdAlloctor.AllocHandleId();
  if (m_meshes.size() <= handle)
    m_meshes.resize(handle + 1);
  m_meshes[handle] = std::move(gpu);

  const size_t materialsCount = model.GetMaterialCount();
  const MMDMaterial *materials = model.GetMaterials();

  Model _model;
  _model.m_mesh = handle;
  _model.m_materials.reserve(materialsCount);
  for (size_t i = 0; i < materialsCount; i++) {
    Material matId = LoadMaterial(materials[i]);
    _model.m_materials.push_back(matId);
  }

  const size_t subMeshCount = model.GetSubMeshCount();
  const MMDSubMesh *subMeshes = model.GetSubMeshes();
  for (size_t i = 0; i < subMeshCount; i++) {
    auto &sm = subMeshes[i];
    Material matHandle = _model.m_materials[sm.m_materialId];
    if (matHandle < m_materials.size()) {
      m_materials[matHandle].firstIndex = sm.m_beginIndex;
      m_materials[matHandle].indexCount = sm.m_vertexCount;
    }
  }

  return _model;
}

Material Renderer::LoadMaterial(const MMDMaterial &mat) {
  GpuMaterial gpu;

  if (!mat.m_texture.empty())
    gpu.tex = mase::Texture::Load(mat.m_texture);
  if (!mat.m_spTexture.empty())
    gpu.sph = mase::Texture::Load(mat.m_spTexture);
  if (!mat.m_toonTexture.empty())
    gpu.toon = mase::Texture::Load(mat.m_toonTexture);

  auto &ctx = Context::GetInstance();
  VkBufferCreateInfo bufCI{.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
                           .size = sizeof(MaterialData),
                           .usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT |
                                    VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT};

  VmaAllocationCreateInfo allocCI{
      .flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
               VMA_ALLOCATION_CREATE_MAPPED_BIT,
      .usage = VMA_MEMORY_USAGE_AUTO};

  if (vmaCreateBuffer(ctx.m_allocator, &bufCI, &allocCI, &gpu.matBuf.buf,
                      &gpu.matBuf.alloc, &gpu.matBuf.allocInfo) != VK_SUCCESS) {
    MASE_ERROR("Failed to create material buffer");
    throw std::runtime_error("Failed to create material buffer");
  }

  MaterialData md{};
  md.texMulFactor = mat.m_textureMulFactor;
  md.texAddFactor = mat.m_textureAddFactor;
  md.toonTexMulFactor = mat.m_toonTextureMulFactor;
  md.toonTexAddFactor = mat.m_toonTextureAddFactor;
  md.sphereTexMulFactor = mat.m_spTextureMulFactor;
  md.sphereTexAddFactor = mat.m_spTextureAddFactor;
  md.diffuse = mat.m_diffuse;
  md.alpha = mat.m_alpha;
  md.ambient = glm::vec4(mat.m_ambient, 0.0f);
  md.specular = glm::vec4(mat.m_specular, 0.0f);
  md.specularPower = mat.m_specularPower;

  memcpy(gpu.matBuf.allocInfo.pMappedData, &md, sizeof(MaterialData));
  vmaFlushAllocation(ctx.m_allocator, gpu.matBuf.alloc, 0,
                     sizeof(MaterialData));

  VkBufferDeviceAddressInfo bdaInfo{
      .sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,
      .buffer = gpu.matBuf.buf};
  gpu.matBuf.deviceAddr = vkGetBufferDeviceAddress(ctx.m_device, &bdaInfo);

  const uint32_t handle = m_materialHandleIdAllocator.AllocHandleId();
  m_materials.push_back(std::move(gpu));

  return handle;
}

void Renderer::DrawMaterial(Material materialHandle) {
  if (materialHandle >= m_materials.size()) {
    MASE_WARN("materialHandle: {} >= m_material.size(): {}", materialHandle,
              m_materials.size());
    return;
  }

  auto &ctx = Context::GetInstance();
  const GpuMaterial &mat = m_materials[materialHandle];

  PushConstants pc{m_SDBufs[m_frameInd].deviceAddr, mat.matBuf.deviceAddr};
  m_currCmd.pushConstants<PushConstants>(ctx.m_pipeline.m_pipelineLayout,
                                         vk::ShaderStageFlagBits::eVertex |
                                             vk::ShaderStageFlagBits::eFragment,
                                         0, pc);

  auto layout = Context::GetInstance().m_pipeline.m_pipelineLayout;

  m_currCmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, layout, 0,
                               mat.tex.m_setInfo.set
                                   ? mat.tex.m_setInfo.set
                                   : m_defaultTexture.m_setInfo.set,
                               nullptr);
  m_currCmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, layout, 1,
                               mat.toon.m_setInfo.set
                                   ? mat.toon.m_setInfo.set
                                   : m_defaultTexture.m_setInfo.set,
                               nullptr);
  m_currCmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, layout, 2,
                               mat.sph.m_setInfo.set
                                   ? mat.sph.m_setInfo.set
                                   : m_defaultTexture.m_setInfo.set,
                               nullptr);

  if (mat.indexCount == 0)
    return;

  m_currCmd.drawIndexed(mat.indexCount, 1, mat.firstIndex, 0, 0);
}

void Renderer::DrawMMDModel(Model &model) {
  auto &ctx = Context::GetInstance();
  auto &mesh = m_meshes[model.m_mesh];
  auto &cmd = m_currCmd;

  cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, ctx.m_pipeline.m_pipeline);

  cmd.setViewport(
      0, vk::Viewport(
             0, 0, static_cast<float>(ctx.m_swapchain.GetExtent().width),
             static_cast<float>(ctx.m_swapchain.GetExtent().height), 0, 1));
  cmd.setScissor(0, vk::Rect2D({0, 0}, ctx.m_swapchain.GetExtent()));

  vk::Buffer buf = mesh.buffer;
  cmd.bindVertexBuffers(0, 1, &buf, &mesh.vertexOffset);
  cmd.bindIndexBuffer(mesh.buffer, mesh.indexOffset, vk::IndexType::eUint32);

  for (Material matId : model.m_materials) {
    DrawMaterial(matId);
  }
}

void Renderer::createSDBuffers() {
  auto &allocator = Context::GetInstance().m_allocator;

  m_SDBufs.resize(MAX_FRAMES_IN_FLIGHT);
  for (auto i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
    VkBufferCreateInfo uBufferCI{.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
                                 .size = sizeof(ShaderData),
                                 .usage =
                                     VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT |
                                     VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT};

    VmaAllocationCreateInfo uBufferAllocCI{
        .flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                 VMA_ALLOCATION_CREATE_MAPPED_BIT,
        .usage = VMA_MEMORY_USAGE_AUTO};

    vmaCreateBuffer(allocator, &uBufferCI, &uBufferAllocCI, &m_SDBufs[i].buf,
                    &m_SDBufs[i].alloc, &m_SDBufs[i].allocInfo);

    VkBufferDeviceAddressInfo uBufferBdaInfo{
        .sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,
        .buffer = m_SDBufs[i].buf};
    m_SDBufs[i].deviceAddr = vkGetBufferDeviceAddress(
        Context::GetInstance().m_device, &uBufferBdaInfo);
  }
}

void Renderer::updateSDBuffers() {
  auto &instance = Context::GetInstance();

  const float aspect =
      static_cast<float>(instance.m_swapchain.GetExtent().width) /
      static_cast<float>(instance.m_swapchain.GetExtent().height);

  ShaderData sd{};
  sd.projection =
      glm::perspective(glm::radians(45.0f),
                       (float)instance.m_swapchain.GetExtent().width /
                           (float)instance.m_swapchain.GetExtent().height,
                       0.1f, 128.0f);
  sd.projection[1][1] *= -1.0f;

  float m_time = mase::GetTime() - start;
  float angle = m_time * glm::radians(45.0f);
  eye =
      glm::vec3(glm::sin(angle) * m_radius, eye.y, glm::cos(angle) * m_radius);
  sd.view = glm::lookAt(eye, center, up);
  sd.model = glm::mat4(1.0f);

  for (auto i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
    memcpy(m_SDBufs[i].allocInfo.pMappedData, &sd, sizeof(ShaderData));
    vmaFlushAllocation(instance.m_allocator, m_SDBufs[i].alloc, 0,
                       sizeof(ShaderData));
  }
}

void Renderer::DrawMesh(Mesh meshHandle) {
  auto &ctx = Context::GetInstance();
  if (meshHandle >= m_meshes.size())
    return;
  auto &mesh = m_meshes[meshHandle];
  if (mesh.buffer == VK_NULL_HANDLE || mesh.indexCount == 0)
    return;

  auto &cmd = m_currCmd;

  cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, ctx.m_pipeline.m_pipeline);
  cmd.setViewport(
      0, vk::Viewport(
             0, 0, static_cast<float>(ctx.m_swapchain.GetExtent().width),
             static_cast<float>(ctx.m_swapchain.GetExtent().height), 0, 1));
  cmd.setScissor(0, vk::Rect2D({0, 0}, ctx.m_swapchain.GetExtent()));

  cmd.pushConstants<VkDeviceAddress>(ctx.m_pipeline.m_pipelineLayout,
                                     vk::ShaderStageFlagBits::eVertex, 0,
                                     m_SDBufs[m_frameInd].deviceAddr);

  vk::Buffer buf = mesh.buffer;
  cmd.bindVertexBuffers(0, 1, &buf, &mesh.vertexOffset);
  cmd.bindIndexBuffer(mesh.buffer, mesh.indexOffset, vk::IndexType::eUint32);

  cmd.drawIndexed(mesh.indexCount, 1, 0, 0, 0);
}

void Renderer::ReleaseMesh(Mesh meshHandle) {
  if (meshHandle >= m_meshes.size())
    return;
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

  RenderUi();
  updateSDBuffers();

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

  m_frameInd = (m_frameInd + 1) % MAX_FRAMES_IN_FLIGHT;
}

void Renderer::Destroy() {
  auto &device = Context::GetInstance().m_device;
  device.waitIdle();

  for (size_t i = 0; i < m_meshes.size(); i++) {
    if (m_meshes[i].buffer) {
      ReleaseMesh(static_cast<Mesh>(i));
    }
  }
  m_meshes.clear();

  for (auto &mat : m_materials) {
    if (mat.matBuf.buf != VK_NULL_HANDLE) {
      vmaDestroyBuffer(Context::GetInstance().m_allocator, mat.matBuf.buf,
                       mat.matBuf.alloc);
      mat.matBuf.buf = VK_NULL_HANDLE;
      mat.matBuf.alloc = VK_NULL_HANDLE;
    }
  }
  m_materials.clear();
  m_defaultTexture = Texture{};

  for (auto &sd : m_SDBufs) {
    if (sd.buf != VK_NULL_HANDLE) {
      vmaDestroyBuffer(Context::GetInstance().m_allocator, sd.buf, sd.alloc);
      sd.buf = VK_NULL_HANDLE;
    }
  }
  m_SDBufs.clear();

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
