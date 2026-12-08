/**
 * @file
 * @brief Linux CPU, memory, swap, and network interface sampling.
 *
 * The first readable aggregate CPU sample establishes a baseline. Check each
 * sample's valid_fields mask before reading metrics. Per-core tick counts and
 * interface byte counts are cumulative and can be compared across samples.
 */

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
  PLAINROOT_SYSTEM_INFO_RESULT_BUFFER_TOO_SMALL = 5,
  PLAINROOT_SYSTEM_INFO_RESULT_LIMIT_EXCEEDED = 6,
} plainroot_system_info_result_v1;

enum {
  PLAINROOT_SYSTEM_INFO_CPU_VALID = 1u << 0,
  PLAINROOT_SYSTEM_INFO_MEMORY_VALID = 1u << 1,
  PLAINROOT_SYSTEM_INFO_SWAP_VALID = 1u << 2,
  PLAINROOT_SYSTEM_INFO_MEMORY_BREAKDOWN_VALID = 1u << 3,
};

/** CPU usage is available after two readable CPU-counter samples. Total ticks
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

/** Extended snapshot with optional swap metrics. The v1 type and sampling
 * function remain available with their original layout and behavior. Swap
 * metrics are valid only when SWAP_VALID is set; a zero total means swap is
 * disabled or unavailable on the host. */
typedef struct plainroot_system_info_snapshot_v2 {
  uint32_t struct_size;
  uint32_t valid_fields;
  uint64_t timestamp_monotonic_ns;
  double cpu_usage_percent;
  uint64_t memory_total_bytes;
  uint64_t memory_available_bytes;
  uint64_t memory_used_bytes;
  uint64_t swap_total_bytes;
  uint64_t swap_available_bytes;
  uint64_t swap_used_bytes;
} plainroot_system_info_snapshot_v2;

/** Extended snapshot with optional raw memory-composition fields. Cached is
 * the kernel's Cached value, which includes Shmem; consumers that display
 * these as exclusive slices should subtract shared bytes from cached bytes. */
typedef struct plainroot_system_info_snapshot_v3 {
  uint32_t struct_size;
  uint32_t valid_fields;
  uint64_t timestamp_monotonic_ns;
  double cpu_usage_percent;
  uint64_t memory_total_bytes;
  uint64_t memory_available_bytes;
  uint64_t memory_used_bytes;
  uint64_t swap_total_bytes;
  uint64_t swap_available_bytes;
  uint64_t swap_used_bytes;
  uint64_t memory_free_bytes;
  uint64_t memory_cached_bytes;
  uint64_t memory_shared_bytes;
} plainroot_system_info_snapshot_v3;

#define PLAINROOT_SYSTEM_INFO_MAX_CPU_CORES_V1 1024u

/** One logical CPU's cumulative procfs counters. Core indices are Linux CPU
 * numbers; the records are returned in increasing index order. */
typedef struct plainroot_system_info_cpu_core_counter_v1 {
  uint32_t core_index;
  uint32_t reserved;
  uint64_t total_ticks;
  uint64_t idle_ticks;
} plainroot_system_info_cpu_core_counter_v1;

typedef struct plainroot_system_info_cpu_cores_snapshot_v1 {
  uint32_t struct_size;
  uint32_t reserved;
  uint64_t timestamp_monotonic_ns;
  size_t core_count;
} plainroot_system_info_cpu_cores_snapshot_v1;

#define PLAINROOT_SYSTEM_INFO_NETWORK_INTERFACE_NAME_MAX_V1 16u
#define PLAINROOT_SYSTEM_INFO_MAX_NETWORK_INTERFACES_V1 256u

/** One interface's cumulative Linux byte counters. `name` is NUL-terminated;
 * `name_length` excludes the terminator and counts native interface-name
 * bytes, which are not guaranteed to be UTF-8. Interface records have a fixed
 * v1 layout. */
typedef struct plainroot_system_info_network_interface_v1 {
  uint32_t interface_index;
  uint32_t name_length;
  char name[PLAINROOT_SYSTEM_INFO_NETWORK_INTERFACE_NAME_MAX_V1];
  uint64_t receive_bytes;
  uint64_t transmit_bytes;
} plainroot_system_info_network_interface_v1;

typedef struct plainroot_system_info_network_snapshot_v1 {
  uint32_t struct_size;
  uint32_t reserved;
  uint64_t timestamp_monotonic_ns;
  size_t interface_count;
} plainroot_system_info_network_snapshot_v1;

PLAINROOT_SYSTEM_INFO_API uint32_t plainroot_system_info_abi_version(void);

/** Create a sampler for read-only Linux host metrics from procfs. Each sampler
 * retains CPU counters between calls and must not be sampled concurrently. */
PLAINROOT_SYSTEM_INFO_API plainroot_system_info_sampler *
plainroot_system_info_sampler_create_v1(void);
PLAINROOT_SYSTEM_INFO_API void plainroot_system_info_sampler_destroy(
    plainroot_system_info_sampler *sampler);

/** CPU validity is clear until two CPU-counter samples are available. OK means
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

/** Samples the same CPU and physical-memory metrics as v1 and adds optional
 * swap totals from /proc/meminfo. Initialize `struct_size` to sizeof(v2). */
PLAINROOT_SYSTEM_INFO_API plainroot_system_info_result_v1
plainroot_system_info_sampler_sample_v2(
    plainroot_system_info_sampler *sampler,
    plainroot_system_info_snapshot_v2 *snapshot, char *error_buffer,
    size_t error_buffer_size);

/** Samples v2 metrics and optional MemFree, Cached, and Shmem values from
 * /proc/meminfo. Initialize `struct_size` to sizeof(v3), and check
 * MEMORY_BREAKDOWN_VALID before reading the composition fields. */
PLAINROOT_SYSTEM_INFO_API plainroot_system_info_result_v1
plainroot_system_info_sampler_sample_v3(
    plainroot_system_info_sampler *sampler,
    plainroot_system_info_snapshot_v3 *snapshot, char *error_buffer,
    size_t error_buffer_size);

/** Reads cumulative counters for each logical CPU from /proc/stat. The output
 * array is caller-owned. If capacity is insufficient, core_count reports the
 * required size, no entries are written, and BUFFER_TOO_SMALL is returned. A
 * zero capacity with a null array is valid for count queries. The snapshot
 * struct_size must be initialized by the caller. */
PLAINROOT_SYSTEM_INFO_API plainroot_system_info_result_v1
plainroot_system_info_cpu_cores_sample_v1(
    plainroot_system_info_cpu_cores_snapshot_v1 *snapshot,
    plainroot_system_info_cpu_core_counter_v1 *cores, size_t core_capacity,
    char *error_buffer, size_t error_buffer_size);

/** Reads one bounded snapshot from /proc/net/dev. Interfaces are identified by
 * the pair of interface index and name; index/name can be reused after
 * removal. The library checks interface identities before and after the
 * procfs read and omits records that changed during sampling, so counters
 * from a removed interface are not paired with a same-name replacement that
 * has a different kernel index. A removal and recreation that reuses the same
 * name and index entirely between observations is indistinguishable from a
 * continuously present interface; consumers should also detect counter
 * decreases. Caller owns the output array. If capacity is insufficient, the
 * snapshot reports the required interface_count, no array entries are
 * written, and BUFFER_TOO_SMALL is returned. A zero capacity with a null
 * array is valid for count queries. The snapshot struct_size must be
 * initialized by the caller. */
PLAINROOT_SYSTEM_INFO_API plainroot_system_info_result_v1
plainroot_system_info_network_sample_v1(
    plainroot_system_info_network_snapshot_v1 *snapshot,
    plainroot_system_info_network_interface_v1 *interfaces,
    size_t interface_capacity, char *error_buffer, size_t error_buffer_size);

#ifdef __cplusplus
}
#endif

#endif
