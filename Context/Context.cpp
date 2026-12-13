#include "Base/Time.h"
#include "Model/PMXFile.h"
#include "imgui.h"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <iostream>
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#define VMA_IMPLEMENTATION
#define TINYOBJLOADER_IMPLEMENTATION
#include "Base/File.h"
#include "Context/Context.h"
#include "Context/Shader.h"
#include "Context/Swapchain.h"
#include "Context/tiny_obj_loader.h"
#include "Window/Window.h"
#include "vulkan/vulkan.hpp"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_vulkan.h>
#include <cstring>
#include <stdexcept>
#include <vector>
#include <vk_mem_alloc.h>
#include <vulkan/vulkan_core.h>

namespace mase {

Context::Context() {}

void Context::Shutdown() {
  m_device.waitIdle();

  if (m_sampler)
    m_device.destroySampler(m_sampler);

  if (vBuffer.buffer != VK_NULL_HANDLE) {
    vmaDestroyBuffer(m_allocator, vBuffer.buffer, vBuffer.allocation);
    vBuffer.buffer = VK_NULL_HANDLE;
  }

  for (auto &sd : m_SDBufs) {
    if (sd.buf != VK_NULL_HANDLE) {
      vmaDestroyBuffer(m_allocator, sd.buf, sd.alloc);
      sd.buf = VK_NULL_HANDLE;
    }
  }

  m_descMan.Destroy();
  m_uiMan.Destroy();
  m_renderer.Destroy();
  m_cmdMan.Destroy();
  m_pipeline.Destroy();
  m_shader.Destroy();
  m_swapchain.Destroy();
  vmaDestroyAllocator(m_allocator);
  m_device.destroy();
  m_instance.destroySurfaceKHR(m_surface);
  m_instance.destroy();
  m_window.Destroy();
  SDL_Quit();
}

void Context::Update() {
  while (SDL_PollEvent(&m_event)) {
    ImGui_ImplSDL3_ProcessEvent(&m_event);
    switch (m_event.type) {
    case SDL_EVENT_QUIT:
      m_windowShouldClose = true;
      break;
    default:
      break;
    }
  }

  updateSDBuffers();
  RenderUi();
  m_renderer.Render();
}

void Context::RenderUi() {
  m_uiMan.Begin();
  ImGui::Begin("Mase");
  static float t = 0.0f;
  ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
  ImGui::DragFloat3("eye", &eye.x);
  ImGui::DragFloat3("center", &center.x);
  ImGui::DragFloat3("up", &up.x);
  ImGui::DragFloat("radius", &m_radius);
  ImGui::End();
  m_uiMan.End();
}

void Context::Init() {
  createWindow();
  createInstance();
  createSurface();
  pickupPhysicalDevice();
  queryQueueFamily();
  createDevice();
  getQueues();
  initVma();
  createCommandManager();
  createSwapchain();
  createShaders();
  createPipeline();
  createRenderer();
  loadModel();
  createSDBuffers();
  start = GetTime();
  updateSDBuffers();
  createUiManager();
  createSampler();
  ReadPMXFile(
      pmx,
      "../Assets/models/どっと式初音ミクV3ver.2.00/どっと式初音ミク_V3.pmx");
  std::cout << "magic: [" << pmx.m_header.m_magic.ToString() << "]\n";
  std::cout << "version: " << pmx.m_header.m_version << "\n";
  std::cout << "globalsCount: " << (int)pmx.m_header.m_globalsCount << "\n";
  std::cout << "encoding: " << (int)pmx.m_header.m_encoding << "\n";
  std::cout << "additionalUVCount: " << (int)pmx.m_header.m_additionalUVCount
            << "\n";
  std::cout << "vertexIndexSize: " << (int)pmx.m_header.m_vertexIndexSize
            << "\n";
  std::cout << "boneIndexSize: " << (int)pmx.m_header.m_boneIndexSize << "\n";
  std::cout << "vertices: " << pmx.m_vertices.size() << "\n";
  std::cout << "faces: " << pmx.m_faces.size() << "\n";
  std::cout << "bones: " << pmx.m_bones.size() << "\n";
  std::cout << "model name: [" << pmx.m_modelInfo.m_modelNameLocal << "]\n";
}

void Context::createSampler() {
  auto &instance = Context::GetInstance();

  vk::SamplerCreateInfo ci;
  ci.setMagFilter(vk::Filter::eLinear)
      .setMinFilter(vk::Filter::eLinear)
      .setAddressModeU(vk::SamplerAddressMode::eRepeat)
      .setAddressModeV(vk::SamplerAddressMode::eRepeat)
      .setAddressModeW(vk::SamplerAddressMode::eRepeat)
      .setAnisotropyEnable(VK_FALSE)
      .setMaxAnisotropy(1.0f)
      .setBorderColor(vk::BorderColor::eIntOpaqueBlack)
      .setUnnormalizedCoordinates(VK_FALSE)
      .setCompareEnable(VK_FALSE)
      .setCompareOp(vk::CompareOp::eAlways)
      .setMipmapMode(vk::SamplerMipmapMode::eLinear)
      .setMipLodBias(0.0f)
      .setMinLod(0.0f)
      .setMaxLod(0.0f);

  m_sampler = instance.m_device.createSampler(ci);
}

void Context::createDescriptorManager() {
  std::vector<vk::DescriptorSetLayoutBinding> bindings{
      {0, vk::DescriptorType::eCombinedImageSampler, 1,
       vk::ShaderStageFlagBits::eFragment},
      {1, vk::DescriptorType::eCombinedImageSampler, 1,
       vk::ShaderStageFlagBits::eFragment},
      {2, vk::DescriptorType::eCombinedImageSampler, 1,
       vk::ShaderStageFlagBits::eFragment},
  };

  m_descMan.Init(bindings);
}

void Context::createUiManager() { m_uiMan.Init(); }

void Context::createSDBuffers() {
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

    vmaCreateBuffer(m_allocator, &uBufferCI, &uBufferAllocCI, &m_SDBufs[i].buf,
                    &m_SDBufs[i].alloc, &m_SDBufs[i].allocInfo);

    VkBufferDeviceAddressInfo uBufferBdaInfo{
        .sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,
        .buffer = m_SDBufs[i].buf};
    m_SDBufs[i].deviceAddr =
        vkGetBufferDeviceAddress(m_device, &uBufferBdaInfo);
  }
}

void Context::updateSDBuffers() {
  const float aspect = static_cast<float>(m_swapchain.GetExtent().width) /
                       static_cast<float>(m_swapchain.GetExtent().height);

  ShaderData sd{};
  sd.projection = glm::perspective(glm::radians(45.0f),
                                   (float)m_swapchain.GetExtent().width /
                                       (float)m_swapchain.GetExtent().height,
                                   0.1f, 128.0f);

  float m_time = GetTime() - start;
  float angle = m_time * glm::radians(45.0f);
  eye =
      glm::vec3(glm::sin(angle) * m_radius, eye.y, glm::cos(angle) * m_radius);
  sd.view = glm::lookAt(eye, center, up);
  sd.model = glm::mat4(1.0f);

  for (auto i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
    memcpy(m_SDBufs[i].allocInfo.pMappedData, &sd, sizeof(ShaderData));
    vmaFlushAllocation(m_allocator, m_SDBufs[i].alloc, 0, sizeof(ShaderData));
  }
}

void Context::loadModel() {
  tinyobj::attrib_t attrib;
  std::vector<tinyobj::shape_t> shapes;
  std::vector<tinyobj::material_t> materials;
  std::string warn, err;
  if (!tinyobj::LoadObj(&attrib, &shapes, &materials, &warn, &err,
                        "../Assets/models/miku.obj")) {
    throw std::runtime_error("load obj failed: " + warn + err);
  }

  std::vector<Vertex> vertices;
  std::vector<uint32_t> indices;

  for (auto &shape : shapes) {
    for (auto &index : shape.mesh.indices) {
      Vertex v{};
      v.pos = {attrib.vertices[index.vertex_index * 3],
               -attrib.vertices[index.vertex_index * 3 + 1],
               attrib.vertices[index.vertex_index * 3 + 2]};
      if (index.normal_index >= 0) {
        v.normal = {attrib.normals[index.normal_index * 3],
                    -attrib.normals[index.normal_index * 3 + 1],
                    attrib.normals[index.normal_index * 3 + 2]};
      }
      if (index.texcoord_index >= 0) {
        v.uv = {attrib.texcoords[index.texcoord_index * 2],
                1.0f - attrib.texcoords[index.texcoord_index * 2 + 1]};
      }
      indices.push_back(static_cast<uint32_t>(vertices.size()));
      vertices.push_back(v);
    }
  }

  m_indexCount = static_cast<uint32_t>(indices.size());

  VkDeviceSize vBufSize = sizeof(Vertex) * vertices.size();
  VkDeviceSize iBufSize = sizeof(uint32_t) * indices.size();

  VkBufferCreateInfo bufferCI{.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
                              .size = vBufSize + iBufSize,
                              .usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
                                       VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                                       VK_BUFFER_USAGE_TRANSFER_DST_BIT};

  VmaAllocationCreateInfo vBufferAllocCI{
      .flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
               VMA_ALLOCATION_CREATE_MAPPED_BIT,
      .usage = VMA_MEMORY_USAGE_AUTO};

  VmaAllocationInfo vBufferAllocInfo{};
  vmaCreateBuffer(m_allocator, &bufferCI, &vBufferAllocCI, &vBuffer.buffer,
                  &vBuffer.allocation, &vBufferAllocInfo);

  memcpy(vBufferAllocInfo.pMappedData, vertices.data(), vBufSize);
  memcpy(reinterpret_cast<char *>(vBufferAllocInfo.pMappedData) + vBufSize,
         indices.data(), iBufSize);

  vmaFlushAllocation(m_allocator, vBuffer.allocation, 0, VK_WHOLE_SIZE);

  vBuffer.vertexOffset = 0;
  vBuffer.indexOffset = vBufSize;
}

void Context::initVma() {
  VmaVulkanFunctions vkFunctions{.vkGetInstanceProcAddr = vkGetInstanceProcAddr,
                                 .vkGetDeviceProcAddr = vkGetDeviceProcAddr};
  VmaAllocatorCreateInfo allocatorCI{
      .flags = VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT,
      .physicalDevice = m_phyDevice,
      .device = m_device,
      .pVulkanFunctions = &vkFunctions,
      .instance = m_instance};
  vmaCreateAllocator(&allocatorCI, &m_allocator);
}

void Context::createRenderer() { m_renderer.Init(); }

void Context::createWindow() { m_window.Init(); }

void Context::createCommandManager() { m_cmdMan.Init(); }

void Context::createPipeline() { m_pipeline.Init(); }

void Context::createSwapchain() { m_swapchain.Init(); }

Context &Context::GetInstance() {
  static Context instance;
  return instance;
}

void Context::createSurface() {
  VkSurfaceKHR _surface;
  if (!SDL_Vulkan_CreateSurface(m_window.GetWindow(), m_instance, nullptr,
                                &_surface))
    throw std::runtime_error("create SDL3 surface FAILED");
  m_surface = vk::SurfaceKHR(_surface);
}

void Context::createInstance() {
  vk::InstanceCreateInfo ci;
  const std::vector<const char *> layers = {"VK_LAYER_KHRONOS_validation"};

  Uint32 sdlExtCount = 0;
  const char *const *sdlExts = SDL_Vulkan_GetInstanceExtensions(&sdlExtCount);
  std::vector<const char *> extensions(sdlExts, sdlExts + sdlExtCount);

  vk::ApplicationInfo ai;
  ai.setApiVersion(VK_API_VERSION_1_4);
  ci.setPApplicationInfo(&ai)
      .setPEnabledLayerNames(layers)
      .setPEnabledExtensionNames(extensions);

  m_instance = vk::createInstance(ci);
}

bool isDeviceSuitable(vk::PhysicalDevice const &device) {
  auto features = device.getFeatures();
  if (!features.geometryShader)
    return false;

  auto exts = device.enumerateDeviceExtensionProperties();
  bool hasSwapchain = false;
  for (auto &e : exts) {
    if (std::strcmp(e.extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0) {
      hasSwapchain = true;
      break;
    }
  }
  if (!hasSwapchain)
    return false;

  return true;
}

void Context::pickupPhysicalDevice() {
  auto devices = m_instance.enumeratePhysicalDevices();
  if (devices.empty())
    throw std::runtime_error("no Vulkan device");

  m_phyDevice = devices[0];
  bool found = false;
  for (auto &device : devices) {
    if (isDeviceSuitable(device)) {
      m_phyDevice = device;
      found = true;
      break;
    }
  }
  if (!found)
    throw std::runtime_error("no suitable Vulkan device");
}

void Context::queryQueueFamily() {
  auto queueFamilies = m_phyDevice.getQueueFamilyProperties();
  m_qfpIndex = UINT32_MAX;

  for (uint32_t i = 0; i < queueFamilies.size(); i++) {
    const auto &queueFamily = queueFamilies[i];
    if ((queueFamily.queueFlags & vk::QueueFlagBits::eGraphics) &&
        m_phyDevice.getSurfaceSupportKHR(i, m_surface)) {
      m_qfpIndex = i;
      break;
    }
  }
  if (m_qfpIndex == UINT32_MAX)
    throw std::runtime_error("no suitable queue family");
}

void Context::createDevice() {
  vk::DeviceCreateInfo deviceCI;
  std::vector<vk::DeviceQueueCreateInfo> queueCIs;

  float priorities = 1.0f;
  vk::DeviceQueueCreateInfo queueCI;
  queueCI.setPQueuePriorities(&priorities)
      .setQueueCount(1)
      .setQueueFamilyIndex(m_qfpIndex);
  queueCIs.push_back(queueCI);

  std::vector<const char *> deviceExtensions = {
      VK_KHR_SWAPCHAIN_EXTENSION_NAME};

  vk::PhysicalDeviceVulkan12Features features12;
  features12.setBufferDeviceAddress(true);

  vk::PhysicalDeviceDynamicRenderingFeatures dynFeatures;
  dynFeatures.setDynamicRendering(true);
  features12.pNext = &dynFeatures;

  vk::PhysicalDeviceSynchronization2Features sync2Features;
  sync2Features.setSynchronization2(true);
  dynFeatures.pNext = &sync2Features;

  deviceCI.setQueueCreateInfos(queueCIs)
      .setPEnabledExtensionNames(deviceExtensions)
      .setPNext(&features12);

  m_device = m_phyDevice.createDevice(deviceCI);
}

void Context::getQueues() { m_queue = m_device.getQueue(m_qfpIndex, 0); }

void Context::createShaders() {
  File shaderFile;
  if (!shaderFile.OpenBinary("../Assets/shaders/slang.spv"))
    throw std::runtime_error("Failed to open shader file");
  std::string shaderCode;
  shaderFile.ReadAll(&shaderCode);
  m_shader.Create(shaderCode);
}

Context::~Context() {}

Window &Context::GetWindow() { return m_window; }

} // namespace mase
