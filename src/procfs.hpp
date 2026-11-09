#ifndef PLAINROOT_SYSTEM_INFO_PROCFS_HPP
#define PLAINROOT_SYSTEM_INFO_PROCFS_HPP

#include <cstdint>
#include <iosfwd>

namespace plainroot::system_info::detail {

struct CpuCounters {
  uint64_t total = 0;
  uint64_t idle = 0;
};

struct MemoryValues {
  uint64_t total = 0;
  uint64_t available = 0;
  uint64_t used = 0;
};

bool parse_cpu_counters(std::istream& input, CpuCounters* counters);
bool parse_memory(std::istream& input, MemoryValues* values);
bool read_cpu_counters(CpuCounters* counters);
bool read_memory(MemoryValues* values);

} // namespace plainroot::system_info::detail

#endif
