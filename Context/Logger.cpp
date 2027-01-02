#include "Context/Logger.h"
#include <spdlog/sinks/stdout_color_sinks.h>

namespace mase {

Logger::Logger() {

  auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
  console_sink->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] %v");
  m_logger = std::make_shared<spdlog::logger>("mase", console_sink);
  m_logger->set_level(spdlog::level::info);
  m_logger->flush_on(spdlog::level::warn);
}

} // namespace mase
