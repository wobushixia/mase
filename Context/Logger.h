#ifndef MASE_LOGGER_H
#define MASE_LOGGER_H

#include <memory>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>
#include <string>

namespace mase {

class Logger {
public:
  static Logger &GetInstance() {
    static Logger instance;
    return instance;
  }

  template <typename... Args>
  void Info(fmt::format_string<Args...> fmt, Args &&...args) {
    m_logger->info(fmt, std::forward<Args>(args)...);
  }

  template <typename... Args>
  void Warn(fmt::format_string<Args...> fmt, Args &&...args) {
    m_logger->warn(fmt, std::forward<Args>(args)...);
  }

  template <typename... Args>
  void Error(fmt::format_string<Args...> fmt, Args &&...args) {
    m_logger->error(fmt, std::forward<Args>(args)...);
  }

  void SetLevel(spdlog::level::level_enum level) { m_logger->set_level(level); }

  void SetPattern(const std::string &pattern) {
    m_logger->set_pattern(pattern);
  }

private:
  Logger();

  std::shared_ptr<spdlog::logger> m_logger;
};

} // namespace mase

#define MASE_INFO(...) mase::Logger::GetInstance().Info(__VA_ARGS__)
#define MASE_WARN(...) mase::Logger::GetInstance().Warn(__VA_ARGS__)
#define MASE_ERROR(...) mase::Logger::GetInstance().Error(__VA_ARGS__)

#endif // MASE_LOGGER_H
