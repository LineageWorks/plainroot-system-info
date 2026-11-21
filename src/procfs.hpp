#ifndef PLAINROOT_SYSTEM_INFO_PROCFS_HPP
#define PLAINROOT_SYSTEM_INFO_PROCFS_HPP

#include <plainroot/system_info/system_info.h>

#include <cstdint>
#include <iosfwd>
#include <string>
#include <vector>

namespace plainroot::system_info::detail {

struct CpuCounters {
  uint64_t total = 0;
  uint64_t idle = 0;
};

struct CpuCoreCounters {
  uint32_t core_index = 0;
  CpuCounters counters{};
};

struct MemoryValues {
  uint64_t total = 0;
  uint64_t available = 0;
  uint64_t used = 0;
  uint64_t swap_total = 0;
  uint64_t swap_available = 0;
  uint64_t swap_used = 0;
  bool swap_valid = false;
  uint64_t free = 0;
  uint64_t cached = 0;
  uint64_t shared = 0;
  bool breakdown_valid = false;
};

struct NetworkInterfaceValues {
  uint32_t interface_index = 0;
  std::string name;
  uint64_t receive_bytes = 0;
  uint64_t transmit_bytes = 0;
};

struct NetworkInterfaceIdentity {
  uint32_t interface_index = 0;
  std::string name;
};

bool parse_cpu_counters(std::istream& input, CpuCounters* counters);
bool parse_cpu_core_counters(std::istream& input,
                             std::vector<CpuCoreCounters>* counters);
bool parse_memory(std::istream& input, MemoryValues* values);
plainroot_system_info_result_v1 parse_network_counters(
    std::istream& input, std::vector<NetworkInterfaceValues>* interfaces);
plainroot_system_info_result_v1 filter_stable_network_interfaces(
    const std::vector<NetworkInterfaceValues>& counters,
    const std::vector<NetworkInterfaceIdentity>& before,
    const std::vector<NetworkInterfaceIdentity>& after,
    std::vector<NetworkInterfaceValues>* interfaces);
bool read_cpu_counters(CpuCounters* counters);
bool read_cpu_core_counters(std::vector<CpuCoreCounters>* counters);
bool read_memory(MemoryValues* values);
plainroot_system_info_result_v1 enumerate_network_interface_identities(
    std::vector<NetworkInterfaceIdentity>* interfaces);
plainroot_system_info_result_v1 read_network_interfaces(
    std::vector<NetworkInterfaceValues>* interfaces);

} // namespace plainroot::system_info::detail

#endif
