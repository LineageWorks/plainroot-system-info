#include "procfs.hpp"

#include <charconv>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>

namespace plainroot::system_info::detail {
namespace {

bool parse_unsigned(const std::string& text, uint64_t* value) {
  if (value == nullptr || text.empty()) return false;
  const auto [end, error] =
      std::from_chars(text.data(), text.data() + text.size(), *value);
  return error == std::errc{} && end == text.data() + text.size();
}

bool add_checked(uint64_t value, uint64_t* total) {
  if (total == nullptr || value > UINT64_MAX - *total) return false;
  *total += value;
  return true;
}

} // namespace

bool parse_cpu_counters(std::istream& input, CpuCounters* counters) {
  if (counters == nullptr) return false;
  std::string line;
  if (!std::getline(input, line)) return false;
  std::istringstream fields(line);
  std::string label;
  if (!(fields >> label) || label != "cpu") return false;

  uint64_t value = 0;
  uint64_t total = 0;
  uint64_t idle = 0;
  size_t index = 0;
  std::string token;
  while (fields >> token) {
    if (!parse_unsigned(token, &value)) return false;
    // guest and guest_nice are already included in user and nice.
    if (index < 8 && !add_checked(value, &total)) return false;
    if ((index == 3 || index == 4) && !add_checked(value, &idle))
      return false;
    ++index;
  }
  if (index < 4 || fields.bad()) return false;
  counters->total = total;
  counters->idle = idle;
  return true;
}

bool parse_memory(std::istream& input, MemoryValues* values) {
  if (values == nullptr) return false;
  std::string line;
  bool have_total = false;
  bool have_available = false;
  uint64_t total = 0;
  uint64_t available = 0;
  while (std::getline(input, line)) {
    std::istringstream fields(line);
    std::string name;
    if (!(fields >> name)) continue;
    if (name != "MemTotal:" && name != "MemAvailable:") continue;
    std::string value_text;
    uint64_t kibibytes = 0;
    std::string unit;
    if (!(fields >> value_text >> unit) ||
        !parse_unsigned(value_text, &kibibytes) || unit != "kB" ||
        kibibytes > UINT64_MAX / 1024)
      return false;
    const uint64_t bytes = kibibytes * 1024;
    if (name == "MemTotal:") {
      if (have_total) return false;
      total = bytes;
      have_total = true;
    } else {
      if (have_available) return false;
      available = bytes;
      have_available = true;
    }
  }
  if (input.bad() || !input.eof() || !have_total || !have_available ||
      available > total)
    return false;
  values->total = total;
  values->available = available;
  values->used = total - available;
  return true;
}

bool read_cpu_counters(CpuCounters* counters) {
  std::ifstream input("/proc/stat");
  return input && parse_cpu_counters(input, counters);
}

bool read_memory(MemoryValues* values) {
  std::ifstream input("/proc/meminfo");
  return input && parse_memory(input, values);
}

} // namespace plainroot::system_info::detail
