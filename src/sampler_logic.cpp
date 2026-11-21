#include "sampler_logic.hpp"

namespace plainroot::system_info::detail {

plainroot_system_info_result_v1 compose_snapshot(
    SamplerState* state, const SampleSources& sources, uint64_t timestamp_ns,
    plainroot_system_info_snapshot_v1* snapshot) {
  if (state == nullptr || snapshot == nullptr ||
      snapshot->struct_size < sizeof(*snapshot))
    return PLAINROOT_SYSTEM_INFO_RESULT_INVALID_ARGUMENT;

  snapshot->valid_fields = 0;
  snapshot->timestamp_monotonic_ns = timestamp_ns;
  snapshot->cpu_usage_percent = 0.0;
  snapshot->memory_total_bytes = 0;
  snapshot->memory_available_bytes = 0;
  snapshot->memory_used_bytes = 0;

  if (sources.memory_available) {
    snapshot->memory_total_bytes = sources.memory.total;
    snapshot->memory_available_bytes = sources.memory.available;
    snapshot->memory_used_bytes = sources.memory.used;
    snapshot->valid_fields |= PLAINROOT_SYSTEM_INFO_MEMORY_VALID;
  }

  if (sources.cpu_available) {
    if (state->have_previous_cpu &&
        sources.cpu.total > state->previous_cpu.total &&
        sources.cpu.idle >= state->previous_cpu.idle) {
      const auto total_delta = sources.cpu.total - state->previous_cpu.total;
      const auto idle_delta = sources.cpu.idle - state->previous_cpu.idle;
      if (idle_delta <= total_delta) {
        snapshot->cpu_usage_percent =
            100.0 * static_cast<double>(total_delta - idle_delta) /
            static_cast<double>(total_delta);
        snapshot->valid_fields |= PLAINROOT_SYSTEM_INFO_CPU_VALID;
      }
    }
    state->previous_cpu = sources.cpu;
    state->have_previous_cpu = true;
  }

  // OK means at least one procfs source was readable. The validity bits remain
  // authoritative because a readable first CPU sample has no delta yet.
  if (sources.cpu_available || sources.memory_available)
    return PLAINROOT_SYSTEM_INFO_RESULT_OK;
  return PLAINROOT_SYSTEM_INFO_RESULT_IO_ERROR;
}

plainroot_system_info_result_v1 compose_snapshot_v2(
    SamplerState* state, const SampleSources& sources, uint64_t timestamp_ns,
    plainroot_system_info_snapshot_v2* snapshot) {
  if (state == nullptr || snapshot == nullptr ||
      snapshot->struct_size < sizeof(*snapshot))
    return PLAINROOT_SYSTEM_INFO_RESULT_INVALID_ARGUMENT;

  auto base = plainroot_system_info_snapshot_v1{};
  base.struct_size = sizeof(base);
  const auto result = compose_snapshot(state, sources, timestamp_ns, &base);
  snapshot->valid_fields = base.valid_fields;
  snapshot->timestamp_monotonic_ns = base.timestamp_monotonic_ns;
  snapshot->cpu_usage_percent = base.cpu_usage_percent;
  snapshot->memory_total_bytes = base.memory_total_bytes;
  snapshot->memory_available_bytes = base.memory_available_bytes;
  snapshot->memory_used_bytes = base.memory_used_bytes;
  snapshot->swap_total_bytes = 0;
  snapshot->swap_available_bytes = 0;
  snapshot->swap_used_bytes = 0;

  if (sources.memory_available && sources.memory.swap_valid) {
    snapshot->swap_total_bytes = sources.memory.swap_total;
    snapshot->swap_available_bytes = sources.memory.swap_available;
    snapshot->swap_used_bytes = sources.memory.swap_used;
    snapshot->valid_fields |= PLAINROOT_SYSTEM_INFO_SWAP_VALID;
  }
  return result;
}

plainroot_system_info_result_v1 compose_snapshot_v3(
    SamplerState* state, const SampleSources& sources, uint64_t timestamp_ns,
    plainroot_system_info_snapshot_v3* snapshot) {
  if (state == nullptr || snapshot == nullptr ||
      snapshot->struct_size < sizeof(*snapshot))
    return PLAINROOT_SYSTEM_INFO_RESULT_INVALID_ARGUMENT;

  auto base = plainroot_system_info_snapshot_v2{};
  base.struct_size = sizeof(base);
  const auto result = compose_snapshot_v2(state, sources, timestamp_ns, &base);
  snapshot->valid_fields = base.valid_fields;
  snapshot->timestamp_monotonic_ns = base.timestamp_monotonic_ns;
  snapshot->cpu_usage_percent = base.cpu_usage_percent;
  snapshot->memory_total_bytes = base.memory_total_bytes;
  snapshot->memory_available_bytes = base.memory_available_bytes;
  snapshot->memory_used_bytes = base.memory_used_bytes;
  snapshot->swap_total_bytes = base.swap_total_bytes;
  snapshot->swap_available_bytes = base.swap_available_bytes;
  snapshot->swap_used_bytes = base.swap_used_bytes;
  snapshot->memory_free_bytes = 0;
  snapshot->memory_cached_bytes = 0;
  snapshot->memory_shared_bytes = 0;

  if (sources.memory_available && sources.memory.breakdown_valid) {
    snapshot->memory_free_bytes = sources.memory.free;
    snapshot->memory_cached_bytes = sources.memory.cached;
    snapshot->memory_shared_bytes = sources.memory.shared;
    snapshot->valid_fields |= PLAINROOT_SYSTEM_INFO_MEMORY_BREAKDOWN_VALID;
  }
  return result;
}

} // namespace plainroot::system_info::detail
