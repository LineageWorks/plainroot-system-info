#include "procfs.hpp"

#include <fstream>
#include <sstream>
#include <string>

namespace plainroot::system_info::detail {

bool read_cpu_counters(CpuCounters* counters) {
  std::ifstream input("/proc/stat");
  std::string label;
  if (!(input >> label) || label != "cpu") return false;

  uint64_t value = 0;
  uint64_t total = 0;
  uint64_t idle = 0;
  size_t index = 0;
  while (input >> value) {
    // guest and guest_nice are already included in user and nice.
    if (index < 8) total += value;
    if (index == 3 || index == 4) idle += value;
    ++index;
  }
  if (index < 4 || input.bad()) return false;
  counters->total = total;
  counters->idle = idle;
  return true;
}

bool read_memory(MemoryValues* values) {
  std::ifstream input("/proc/meminfo");
  std::string line;
  bool have_total = false;
  bool have_available = false;
  while (std::getline(input, line)) {
    std::istringstream fields(line);
    std::string name;
    uint64_t kibibytes = 0;
    std::string unit;
    if (!(fields >> name >> kibibytes >> unit) || unit != "kB") continue;
    if (name == "MemTotal:") {
      values->total = kibibytes * 1024;
      have_total = true;
    } else if (name == "MemAvailable:") {
      values->available = kibibytes * 1024;
      have_available = true;
    }
  }
  if (input.bad() || !have_total || !have_available ||
      values->available > values->total)
    return false;
  values->used = values->total - values->available;
  return true;
}

} // namespace plainroot::system_info::detail
