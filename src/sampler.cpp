#include <plainroot/system_info/system_info.h>

#include "procfs.hpp"
#include "sampler_logic.hpp"

#include <chrono>
#include <cstdio>
#include <new>

struct plainroot_system_info_sampler {
  plainroot::system_info::detail::SamplerState state{};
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
    SampleSources sources{};
    sources.cpu_available = read_cpu_counters(&sources.cpu);
    sources.memory_available = read_memory(&sources.memory);
    const auto result = compose_snapshot(&sampler->state, sources,
                                         monotonic_now_ns(), snapshot);
    if (result == PLAINROOT_SYSTEM_INFO_RESULT_IO_ERROR)
      set_error(error_buffer, error_buffer_size,
                "unable to read CPU or memory data from procfs");
    return result;
  } catch (const std::bad_alloc&) {
    set_error(error_buffer, error_buffer_size, "out of memory while sampling");
    return PLAINROOT_SYSTEM_INFO_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size, "unexpected sampling error");
    return PLAINROOT_SYSTEM_INFO_RESULT_INTERNAL_ERROR;
  }
}
