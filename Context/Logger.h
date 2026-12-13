#ifndef LOGGER_H
#define LOGGER_H

namespace mase {}

#define MASE_INFO(message, ...) mase::Info(message, ##__VA_ARGS__)

#define MASE_WARN(message, ...) mase::Warn(message, ##__VA_ARGS__)

#define MASE_ERROR(message, ...) mase::Error(message, ##__VA_ARGS__)

#endif /* ifndef LOGGER_H */
