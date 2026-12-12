#include <Base/Time.h>
#include <chrono>
#include <ratio>

namespace mase {

double GetTime() {
  auto now = std::chrono::high_resolution_clock::now();
  return std::chrono::duration<double>(now.time_since_epoch()).count();
}

double GetTimeM() {
  auto now = std::chrono::high_resolution_clock::now();
  return std::chrono::duration<double, std::milli>(now.time_since_epoch())
      .count();
}

double GetTimeS() {
  auto now = std::chrono::high_resolution_clock::now();
  return std::chrono::duration<double, std::micro>(now.time_since_epoch())
      .count();
}

} // namespace mase
