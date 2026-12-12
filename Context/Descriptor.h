#ifndef DESCRIPTOR_H
#define DESCRIPTOR_H

#include "vulkan/vulkan.hpp"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace mase {

class DescriptorManager {

private:
  struct PoolInfo {
    vk::DescriptorPool pool;
    size_t remainNum;
  };

  vk::DescriptorSetLayout m_layout;
  std::vector<PoolInfo> m_poolInfos;

public:
  struct SetInfo {
    PoolInfo *pi;
    vk::DescriptorSet set;
  };

  void Init(const std::vector<vk::DescriptorSetLayoutBinding> &bindings);
  void Destroy();

  void CreatePool(uint32_t maxNum);

  SetInfo AllocSet();
  void FreeSet(SetInfo &setInfo);
  vk::DescriptorSetLayout GetDescLayout() { return m_layout; }
};

} // namespace mase

#endif // !DESCRIPTOR_H
