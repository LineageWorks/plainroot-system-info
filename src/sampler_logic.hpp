#ifndef PLAINROOT_SYSTEM_INFO_SAMPLER_LOGIC_HPP
#define PLAINROOT_SYSTEM_INFO_SAMPLER_LOGIC_HPP

#include <plainroot/system_info/system_info.h>

#include "procfs.hpp"

namespace plainroot::system_info::detail {

struct SamplerState {
  CpuCounters previous_cpu{};
  bool have_previous_cpu = false;
};

struct SampleSources {
  CpuCounters cpu{};
  MemoryValues memory{};
  bool cpu_available = false;
  bool memory_available = false;
};

plainroot_system_info_result_v1 compose_snapshot(
    SamplerState* state, const SampleSources& sources, uint64_t timestamp_ns,
    plainroot_system_info_snapshot_v1* snapshot);
plainroot_system_info_result_v1 compose_snapshot_v2(
    SamplerState* state, const SampleSources& sources, uint64_t timestamp_ns,
    plainroot_system_info_snapshot_v2* snapshot);
plainroot_system_info_result_v1 compose_snapshot_v3(
    SamplerState* state, const SampleSources& sources, uint64_t timestamp_ns,
    plainroot_system_info_snapshot_v3* snapshot);

} // namespace plainroot::system_info::detail

#endif
