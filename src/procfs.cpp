#include "procfs.hpp"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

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

bool parse_cpu_fields(std::istringstream& fields, CpuCounters* counters) {
  if (counters == nullptr) return false;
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

} // namespace

bool parse_cpu_counters(std::istream& input, CpuCounters* counters) {
  if (counters == nullptr) return false;
  std::string line;
  if (!std::getline(input, line)) return false;
  std::istringstream fields(line);
  std::string label;
  if (!(fields >> label) || label != "cpu") return false;
  return parse_cpu_fields(fields, counters);
}

bool parse_cpu_core_counters(std::istream& input,
                             std::vector<CpuCoreCounters>* counters) {
  if (counters == nullptr) return false;
  std::vector<CpuCoreCounters> parsed;
  std::string line;
  while (std::getline(input, line)) {
    std::istringstream fields(line);
    std::string label;
    if (!(fields >> label) || label.size() <= 3 ||
        label.compare(0, 3, "cpu") != 0)
      continue;
    const std::string_view index_text(label.data() + 3, label.size() - 3);
    if (index_text.find_first_not_of("0123456789") != std::string_view::npos)
      continue;
    uint32_t core_index = 0;
    const auto [end, error] = std::from_chars(
        index_text.data(), index_text.data() + index_text.size(), core_index);
    if (error != std::errc{} || end != index_text.data() + index_text.size())
      return false;
    CpuCounters values{};
    if (!parse_cpu_fields(fields, &values)) return false;
    parsed.push_back({core_index, values});
  }
  if (input.bad() || parsed.empty()) return false;
  std::sort(parsed.begin(), parsed.end(), [](const auto& left,
                                             const auto& right) {
    return left.core_index < right.core_index;
  });
  for (size_t index = 1; index < parsed.size(); ++index)
    if (parsed[index - 1].core_index == parsed[index].core_index) return false;
  *counters = std::move(parsed);
  return true;
}

bool parse_memory(std::istream& input, MemoryValues* values) {
  if (values == nullptr) return false;
  std::string line;
  bool have_total = false;
  bool have_available = false;
  bool have_swap_total = false;
  bool have_swap_available = false;
  bool have_free = false;
  bool have_cached = false;
  bool have_shared = false;
  uint64_t total = 0;
  uint64_t available = 0;
  uint64_t swap_total = 0;
  uint64_t swap_available = 0;
  uint64_t free = 0;
  uint64_t cached = 0;
  uint64_t shared = 0;
  while (std::getline(input, line)) {
    std::istringstream fields(line);
    std::string name;
    if (!(fields >> name)) continue;
    if (name != "MemTotal:" && name != "MemAvailable:" &&
        name != "SwapTotal:" && name != "SwapFree:" &&
        name != "MemFree:" && name != "Cached:" && name != "Shmem:")
      continue;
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
    } else if (name == "MemAvailable:") {
      if (have_available) return false;
      available = bytes;
      have_available = true;
    } else if (name == "SwapTotal:") {
      if (have_swap_total) return false;
      swap_total = bytes;
      have_swap_total = true;
    } else if (name == "SwapFree:") {
      if (have_swap_available) return false;
      swap_available = bytes;
      have_swap_available = true;
    } else if (name == "MemFree:") {
      if (have_free) return false;
      free = bytes;
      have_free = true;
    } else if (name == "Cached:") {
      if (have_cached) return false;
      cached = bytes;
      have_cached = true;
    } else {
      if (have_shared) return false;
      shared = bytes;
      have_shared = true;
    }
  }
  if (input.bad() || !input.eof() || !have_total || !have_available ||
      available > total || have_swap_total != have_swap_available ||
      (have_swap_total && swap_available > swap_total))
    return false;
  values->total = total;
  values->available = available;
  values->used = total - available;
  values->swap_total = swap_total;
  values->swap_available = swap_available;
  values->swap_used = swap_total - swap_available;
  values->swap_valid = have_swap_total;
  values->free = free;
  values->cached = cached;
  values->shared = shared;
  values->breakdown_valid = have_free && have_cached && have_shared &&
                            free <= total && cached <= total && shared <= total;
  return true;
}

bool read_cpu_counters(CpuCounters* counters) {
  std::ifstream input("/proc/stat");
  return input && parse_cpu_counters(input, counters);
}

bool read_cpu_core_counters(std::vector<CpuCoreCounters>* counters) {
  std::ifstream input("/proc/stat");
  return input && parse_cpu_core_counters(input, counters);
}

bool read_memory(MemoryValues* values) {
  std::ifstream input("/proc/meminfo");
  return input && parse_memory(input, values);
}

} // namespace plainroot::system_info::detail
