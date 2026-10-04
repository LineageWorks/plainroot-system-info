#ifndef LATTICE_SYSTEM_INFO_PROCFS_HPP
#define LATTICE_SYSTEM_INFO_PROCFS_HPP

#include <cstdint>

namespace lattice::system_info::detail {

struct CpuCounters {
  uint64_t total = 0;
  uint64_t idle = 0;
};

struct MemoryValues {
  uint64_t total = 0;
  uint64_t available = 0;
  uint64_t used = 0;
};

bool read_cpu_counters(CpuCounters* counters);
bool read_memory(MemoryValues* values);

} // namespace lattice::system_info::detail

#endif
