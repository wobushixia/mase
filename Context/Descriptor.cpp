#include "Context/Descriptor.h"
#include "Context/Context.h"
#include "vulkan/vulkan.hpp"
#include <algorithm>

namespace mase {

void DescriptorManager::Init(
    const std::vector<vk::DescriptorSetLayoutBinding> &bindings) {
  vk::DescriptorSetLayoutCreateInfo ci;
  ci.setPBindings(bindings.data()).setBindingCount(bindings.size());

  m_layout = Context::GetInstance().m_device.createDescriptorSetLayout(ci);
}

void DescriptorManager::Destroy() {
  auto device = Context::GetInstance().m_device;
  for (auto &pi : m_poolInfos) {
    device.destroyDescriptorPool(pi.pool);
  }
}

void DescriptorManager::CreatePool(uint32_t maxNum) {
  auto &instance = Context::GetInstance();
  vk::DescriptorPoolSize size;
  size.setDescriptorCount(maxNum).setType(
      vk::DescriptorType::eCombinedImageSampler);

  vk::DescriptorPoolCreateInfo ci;
  ci.setPoolSizeCount(maxNum).setPoolSizes(size);

  auto pool = instance.m_device.createDescriptorPool(ci);
  m_poolInfos.push_back({pool, maxNum});
}

DescriptorManager::SetInfo DescriptorManager::AllocSet() {
  auto it = std::find_if(m_poolInfos.begin(), m_poolInfos.end(),
                         [](const PoolInfo &p) { return p.remainNum > 0; });
  if (it == m_poolInfos.end())
    throw std::runtime_error("all pools exhausted");

  vk::DescriptorSetAllocateInfo ai;
  ai.setDescriptorPool(it->pool).setDescriptorSetCount(1).setSetLayouts(
      m_layout);

  auto sets = Context::GetInstance().m_device.allocateDescriptorSets(ai);

  it->remainNum--;
  return {&*it, sets[0]};
}

void DescriptorManager::FreeSet(SetInfo &setInfo) {
  if (!setInfo.set)
    return;

  auto device = Context::GetInstance().m_device;
  device.freeDescriptorSets(setInfo.pi->pool, setInfo.set);
  setInfo.pi->remainNum++;
}

} // namespace mase
