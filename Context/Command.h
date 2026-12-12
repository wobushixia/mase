#ifndef COMMAND_H
#define COMMAND_H

#include "vulkan/vulkan.hpp"
#include <cstdint>
#include <vector>

namespace mase {

class CommandManager {
public:
  vk::CommandPool m_cmdPool;

  void Init();
  void Destroy();
  std::vector<vk::CommandBuffer> allocCommandBuffers(std::uint32_t count);
  vk::CommandBuffer BeginSingleTimeCommands();
  void EndSingleTimeCommands(vk::CommandBuffer &cmdBuf);

private:
  void createCommandPool();
};

} // namespace mase

#endif // !COMMAND_H
