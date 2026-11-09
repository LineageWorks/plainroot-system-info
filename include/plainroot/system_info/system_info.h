#ifndef PLAINROOT_SYSTEM_INFO_SYSTEM_INFO_H
#define PLAINROOT_SYSTEM_INFO_SYSTEM_INFO_H

#include <stddef.h>
#include <stdint.h>

#if defined _WIN32 || defined __CYGWIN__
#  ifdef PLAINROOT_SYSTEM_INFO_BUILD
#    define PLAINROOT_SYSTEM_INFO_API __declspec(dllexport)
#  else
#    define PLAINROOT_SYSTEM_INFO_API __declspec(dllimport)
#  endif
#elif defined __GNUC__
#  define PLAINROOT_SYSTEM_INFO_API __attribute__((visibility("default")))
#else
#  define PLAINROOT_SYSTEM_INFO_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define PLAINROOT_SYSTEM_INFO_ABI_VERSION 1u

typedef struct plainroot_system_info_sampler plainroot_system_info_sampler;

typedef enum plainroot_system_info_result_v1 {
  PLAINROOT_SYSTEM_INFO_RESULT_OK = 0,
  PLAINROOT_SYSTEM_INFO_RESULT_INVALID_ARGUMENT = 1,
  PLAINROOT_SYSTEM_INFO_RESULT_IO_ERROR = 2,
  PLAINROOT_SYSTEM_INFO_RESULT_OUT_OF_MEMORY = 3,
  PLAINROOT_SYSTEM_INFO_RESULT_INTERNAL_ERROR = 4,
} plainroot_system_info_result_v1;

enum {
  PLAINROOT_SYSTEM_INFO_CPU_VALID = 1u << 0,
  PLAINROOT_SYSTEM_INFO_MEMORY_VALID = 1u << 1,
};

/* CPU usage is available after two readable CPU-counter samples. Total ticks
 * sum user, nice, system, idle, iowait, irq, softirq, and steal; idle ticks
 * include iowait. Usage is 100 * (delta_total - delta_idle) / delta_total.
 * Guest counters are not added twice. Memory sizes use bytes. The snapshot
 * timestamp uses CLOCK_MONOTONIC ns. */
typedef struct plainroot_system_info_snapshot_v1 {
  uint32_t struct_size;
  uint32_t valid_fields;
  uint64_t timestamp_monotonic_ns;
  double cpu_usage_percent;
  uint64_t memory_total_bytes;
  uint64_t memory_available_bytes;
  uint64_t memory_used_bytes;
} plainroot_system_info_snapshot_v1;

PLAINROOT_SYSTEM_INFO_API uint32_t plainroot_system_info_abi_version(void);

/* Create a sampler for read-only Linux host metrics from procfs. Each sampler
 * retains CPU counters between calls and must not be sampled concurrently. */
PLAINROOT_SYSTEM_INFO_API plainroot_system_info_sampler *
plainroot_system_info_sampler_create_v1(void);
PLAINROOT_SYSTEM_INFO_API void plainroot_system_info_sampler_destroy(
    plainroot_system_info_sampler *sampler);

/* CPU validity is clear until two CPU-counter samples are available. OK means
 * at least one procfs source was read; valid_fields is authoritative and can
 * be zero on a readable CPU warmup sample when memory is unavailable. If one
 * source fails, the other source can still be returned. IO_ERROR means both
 * sources were unavailable. On OK, error_buffer is empty. The caller must
 * initialize `snapshot->struct_size`. */
PLAINROOT_SYSTEM_INFO_API plainroot_system_info_result_v1
plainroot_system_info_sampler_sample_v1(
    plainroot_system_info_sampler *sampler,
    plainroot_system_info_snapshot_v1 *snapshot, char *error_buffer,
    size_t error_buffer_size);

#ifdef __cplusplus
}
#endif

#endif
