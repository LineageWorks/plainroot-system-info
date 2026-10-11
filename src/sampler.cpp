#include <plainroot/system_info/system_info.h>

#include "procfs.hpp"

#include <chrono>
#include <cstdio>
#include <new>

struct plainroot_system_info_sampler {
  plainroot::system_info::detail::CpuCounters previous_cpu{};
  bool have_previous_cpu = false;
};

namespace {

void set_error(char* buffer, size_t size, const char* message) {
  if (buffer == nullptr || size == 0) return;
  std::snprintf(buffer, size, "%s", message);
}

uint64_t monotonic_now_ns() {
  const auto now = std::chrono::steady_clock::now().time_since_epoch();
  return static_cast<uint64_t>(
      std::chrono::duration_cast<std::chrono::nanoseconds>(now).count());
}

} // namespace

extern "C" uint32_t plainroot_system_info_abi_version(void) {
  return PLAINROOT_SYSTEM_INFO_ABI_VERSION;
}

extern "C" plainroot_system_info_sampler*
plainroot_system_info_sampler_create_v1(void) {
  try {
    return new plainroot_system_info_sampler{};
  } catch (...) {
    return nullptr;
  }
}

extern "C" void plainroot_system_info_sampler_destroy(
    plainroot_system_info_sampler* sampler) {
  delete sampler;
}

extern "C" plainroot_system_info_result_v1
plainroot_system_info_sampler_sample_v1(
    plainroot_system_info_sampler* sampler,
    plainroot_system_info_snapshot_v1* snapshot, char* error_buffer,
    size_t error_buffer_size) {
  if (error_buffer != nullptr && error_buffer_size > 0) error_buffer[0] = '\0';
  if (sampler == nullptr || snapshot == nullptr ||
      snapshot->struct_size < sizeof(*snapshot)) {
    set_error(error_buffer, error_buffer_size, "invalid sampler or snapshot");
    return PLAINROOT_SYSTEM_INFO_RESULT_INVALID_ARGUMENT;
  }

  try {
    using namespace plainroot::system_info::detail;
    CpuCounters current_cpu{};
    MemoryValues memory{};
    const bool cpu_available = read_cpu_counters(&current_cpu);
    const bool memory_available = read_memory(&memory);
    snapshot->valid_fields = 0;
    snapshot->timestamp_monotonic_ns = monotonic_now_ns();
    snapshot->cpu_usage_percent = 0.0;
    snapshot->memory_total_bytes = 0;
    snapshot->memory_available_bytes = 0;
    snapshot->memory_used_bytes = 0;

    if (memory_available) {
      snapshot->memory_total_bytes = memory.total;
      snapshot->memory_available_bytes = memory.available;
      snapshot->memory_used_bytes = memory.used;
      snapshot->valid_fields |= PLAINROOT_SYSTEM_INFO_MEMORY_VALID;
    }
    if (cpu_available) {
      if (sampler->have_previous_cpu &&
          current_cpu.total > sampler->previous_cpu.total &&
          current_cpu.idle >= sampler->previous_cpu.idle) {
        const auto total_delta = current_cpu.total - sampler->previous_cpu.total;
        const auto idle_delta = current_cpu.idle - sampler->previous_cpu.idle;
        if (idle_delta <= total_delta) {
          snapshot->cpu_usage_percent =
              100.0 * static_cast<double>(total_delta - idle_delta) /
              static_cast<double>(total_delta);
          snapshot->valid_fields |= PLAINROOT_SYSTEM_INFO_CPU_VALID;
        }
      }
      sampler->previous_cpu = current_cpu;
      sampler->have_previous_cpu = true;
    }
    if (memory_available || cpu_available) return PLAINROOT_SYSTEM_INFO_RESULT_OK;
    set_error(error_buffer, error_buffer_size,
              "unable to read CPU or memory data from procfs");
    return PLAINROOT_SYSTEM_INFO_RESULT_IO_ERROR;
  } catch (const std::bad_alloc&) {
    set_error(error_buffer, error_buffer_size, "out of memory while sampling");
    return PLAINROOT_SYSTEM_INFO_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size, "unexpected sampling error");
    return PLAINROOT_SYSTEM_INFO_RESULT_INTERNAL_ERROR;
  }
}
