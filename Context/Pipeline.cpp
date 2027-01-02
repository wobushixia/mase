#include "Context/Pipeline.h"
#include "Context/Context.h"
#include "vulkan/vulkan.hpp"
#include <Context/ShaderData.h>
#include <array>
#include <stdexcept>
#include <vulkan/vulkan_core.h>

namespace mase {

void Pipeline::Init() {
  vk::StructureChain<vk::GraphicsPipelineCreateInfo,
                     vk::PipelineRenderingCreateInfo>
      chain;
  auto &ci = chain.get<vk::GraphicsPipelineCreateInfo>();
  auto &renderingCI = chain.get<vk::PipelineRenderingCreateInfo>();

  vk::PipelineVertexInputStateCreateInfo vertexCI{};
  ci.setPVertexInputState(&vertexCI);

  vk::PipelineInputAssemblyStateCreateInfo inputAssemblyCI{};
  inputAssemblyCI.setPrimitiveRestartEnable(false).setTopology(
      vk::PrimitiveTopology::eTriangleList);
  ci.setPInputAssemblyState(&inputAssemblyCI);

  auto vertexShaderModule = Context::GetInstance().m_shader.GetShaderModule();
  auto fragmentShaderModule = Context::GetInstance().m_shader.GetShaderModule();
  vk::PipelineShaderStageCreateInfo vertexShaderCI{}, fragmentShaderCI{};
  vertexShaderCI.setModule(vertexShaderModule)
      .setPName("main")
      .setStage(vk::ShaderStageFlagBits::eVertex);
  fragmentShaderCI.setModule(fragmentShaderModule)
      .setPName("main")
      .setStage(vk::ShaderStageFlagBits::eFragment);
  std::array stagesCI{vertexShaderCI, fragmentShaderCI};
  ci.setStages(stagesCI);

  vk::PushConstantRange range{};
  range
      .setStageFlags(vk::ShaderStageFlagBits::eVertex |
                     vk::ShaderStageFlagBits::eFragment)
      .setOffset(0)
      .setSize(sizeof(PushConstants));

  vk::PipelineViewportStateCreateInfo viewportCI{};
  vk::Viewport viewport(
      0, 0, Context::GetInstance().m_swapchain.GetExtent().width,
      Context::GetInstance().m_swapchain.GetExtent().height, 0, 1);
  vk::Rect2D scissor(
      vk::Rect2D({0, 0, Context::GetInstance().m_swapchain.GetExtent().width,
                  Context::GetInstance().m_swapchain.GetExtent().height}));
  viewportCI.setPScissors(&scissor)
      .setPViewports(&viewport)
      .setScissorCount(1)
      .setViewportCount(1);
  ci.setPViewportState(&viewportCI);

  vk::VertexInputBindingDescription binding{};
  binding.setBinding(0)
      .setStride(sizeof(Vertex))
      .setInputRate(vk::VertexInputRate::eVertex);

  std::array<vk::VertexInputAttributeDescription, 3> attrs{};
  attrs[0]
      .setBinding(0)
      .setLocation(0)
      .setFormat(vk::Format::eR32G32B32Sfloat) // vec3 pos
      .setOffset(offsetof(Vertex, pos));
  attrs[1]
      .setBinding(0)
      .setLocation(1)
      .setFormat(vk::Format::eR32G32B32Sfloat) // vec3 normal
      .setOffset(offsetof(Vertex, normal));
  attrs[2]
      .setBinding(0)
      .setLocation(2)
      .setFormat(vk::Format::eR32G32Sfloat) // vec2 uv
      .setOffset(offsetof(Vertex, uv));

  vk::PipelineVertexInputStateCreateInfo vertexInput{};
  vertexInput.setVertexBindingDescriptionCount(1)
      .setPVertexBindingDescriptions(&binding)
      .setVertexAttributeDescriptionCount(attrs.size())
      .setPVertexAttributeDescriptions(attrs.data());
  ci.setPVertexInputState(&vertexInput);

  auto layout = Context::GetInstance().m_descMan.GetDescLayout();
  std::vector<vk::DescriptorSetLayout> setLayouts{layout, layout, layout};

  vk::PipelineRasterizationStateCreateInfo rasterizationCI{};
  rasterizationCI.setCullMode(vk::CullModeFlagBits::eBack)
      .setRasterizerDiscardEnable(false)
      .setFrontFace(vk::FrontFace::eCounterClockwise)
      .setPolygonMode(vk::PolygonMode::eFill)
      .setLineWidth(1.0f);
  ci.setPRasterizationState(&rasterizationCI);

  vk::PipelineDepthStencilStateCreateInfo depthStencilCI;
  depthStencilCI.setDepthTestEnable(VK_TRUE)
      .setDepthWriteEnable(VK_TRUE)
      .setDepthCompareOp(vk::CompareOp::eLess)
      .setDepthBoundsTestEnable(VK_FALSE)
      .setStencilTestEnable(VK_FALSE);
  ci.setPDepthStencilState(&depthStencilCI);

  vk::PipelineMultisampleStateCreateInfo msCI{};
  msCI.setSampleShadingEnable(false).setRasterizationSamples(
      vk::SampleCountFlagBits::e1);
  ci.setPMultisampleState(&msCI);

  vk::PipelineColorBlendStateCreateInfo blendCI{};
  vk::PipelineColorBlendAttachmentState attach{};
  attach.setBlendEnable(VK_TRUE)
      .setSrcColorBlendFactor(vk::BlendFactor::eSrcAlpha)
      .setDstColorBlendFactor(vk::BlendFactor::eOneMinusSrcAlpha)
      .setColorBlendOp(vk::BlendOp::eAdd)
      .setSrcAlphaBlendFactor(vk::BlendFactor::eOne)
      .setDstAlphaBlendFactor(vk::BlendFactor::eZero)
      .setAlphaBlendOp(vk::BlendOp::eAdd)
      .setColorWriteMask(
          vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
          vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA);
  std::array attachments{attach};
  blendCI.setLogicOpEnable(false).setAttachments(attachments);
  ci.setPColorBlendState(&blendCI);

  vk::PipelineLayoutCreateInfo layoutCI{};
  layoutCI.setPushConstantRangeCount(1)
      .setPPushConstantRanges(&range)
      .setSetLayoutCount(3)
      .setPSetLayouts(setLayouts.data());
  m_pipelineLayout =
      Context::GetInstance().m_device.createPipelineLayout(layoutCI);
  if (!m_pipelineLayout) {
    throw std::runtime_error("create pipeline layout FAILED");
  }
  ci.setLayout(m_pipelineLayout);

  std::vector<vk::DynamicState> dynamicStates = {vk::DynamicState::eViewport,
                                                 vk::DynamicState::eScissor};
  vk::PipelineDynamicStateCreateInfo dynamicState{};
  dynamicState.setDynamicStateCount(dynamicStates.size())
      .setPDynamicStates(dynamicStates.data());
  ci.setPDynamicState(&dynamicState);

  renderingCI.setColorAttachmentCount(1)
      .setPColorAttachmentFormats(
          &Context::GetInstance().m_swapchain.m_info.format.format)
      .setDepthAttachmentFormat(
          vk::Format(Context::GetInstance().m_swapchain.m_depth.format));

  auto res =
      Context::GetInstance().m_device.createGraphicsPipeline(nullptr, ci);
  if (res.result != vk::Result::eSuccess) {
    throw std::runtime_error("create graphics pipeline FAILED");
  }

  m_pipeline = res.value;
}

void Pipeline::Destroy() {
  Context::GetInstance().m_device.destroyPipelineLayout(m_pipelineLayout);
  Context::GetInstance().m_device.destroyPipeline(m_pipeline);
}

} // namespace mase
