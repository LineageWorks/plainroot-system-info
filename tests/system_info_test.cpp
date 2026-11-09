#include "procfs.hpp"
#include "sampler_logic.hpp"

#include <plainroot/system_info/system_info.h>

#include <cmath>
#include <iostream>
#include <sstream>

namespace {

int failures = 0;

void check(bool condition, const char* expression, int line) {
  if (condition) return;
  std::cerr << "system-info test failure at line " << line << ": "
            << expression << '\n';
  ++failures;
}

#define CHECK(expression) check((expression), #expression, __LINE__)

using plainroot::system_info::detail::CpuCounters;
using plainroot::system_info::detail::MemoryValues;
using plainroot::system_info::detail::SampleSources;
using plainroot::system_info::detail::SamplerState;
using plainroot::system_info::detail::compose_snapshot;
using plainroot::system_info::detail::parse_cpu_counters;
using plainroot::system_info::detail::parse_memory;

plainroot_system_info_snapshot_v1 empty_snapshot() {
  plainroot_system_info_snapshot_v1 snapshot{};
  snapshot.struct_size = sizeof(snapshot);
  return snapshot;
}

void test_cpu_procfs_parser() {
  CpuCounters counters{7, 9};
  std::istringstream valid("cpu 100 5 20 200 5 3 2 1 10 2\n");
  CHECK(parse_cpu_counters(valid, &counters));
  CHECK(counters.total == 336);
  CHECK(counters.idle == 205);

  std::istringstream minimum("cpu 1 2 3 4\n");
  CHECK(parse_cpu_counters(minimum, &counters));
  CHECK(counters.total == 10);
  CHECK(counters.idle == 4);

  const CpuCounters unchanged = counters;
  std::istringstream wrong_label("cpu0 1 2 3 4\n");
  CHECK(!parse_cpu_counters(wrong_label, &counters));
  CHECK(counters.total == unchanged.total && counters.idle == unchanged.idle);

  std::istringstream malformed("cpu 1 2 3 4 broken\n");
  CHECK(!parse_cpu_counters(malformed, &counters));

  std::istringstream overflow("cpu 18446744073709551615 1 0 0\n");
  CHECK(!parse_cpu_counters(overflow, &counters));
  CHECK(!parse_cpu_counters(valid, nullptr));
}

void test_memory_procfs_parser() {
  MemoryValues memory{};
  std::istringstream valid(
      "MemTotal:       1024 kB\n"
      "MemFree:         100 kB\n"
      "MemAvailable:    256 kB\n");
  CHECK(parse_memory(valid, &memory));
  CHECK(memory.total == 1024 * 1024);
  CHECK(memory.available == 256 * 1024);
  CHECK(memory.used == 768 * 1024);

  std::istringstream missing_available("MemTotal: 1024 kB\n");
  CHECK(!parse_memory(missing_available, &memory));

  std::istringstream wrong_unit(
      "MemTotal: 1024 MB\nMemAvailable: 256 kB\n");
  CHECK(!parse_memory(wrong_unit, &memory));

  std::istringstream available_exceeds_total(
      "MemTotal: 100 kB\nMemAvailable: 101 kB\n");
  CHECK(!parse_memory(available_exceeds_total, &memory));

  std::istringstream overflow(
      "MemTotal: 18446744073709551615 kB\nMemAvailable: 0 kB\n");
  CHECK(!parse_memory(overflow, &memory));
  CHECK(!parse_memory(valid, nullptr));
}

void test_first_cpu_sample_and_warmup_status() {
  SamplerState state{};
  SampleSources first{};
  first.cpu_available = true;
  first.cpu = {1000, 400};
  auto snapshot = empty_snapshot();

  CHECK(compose_snapshot(&state, first, 100, &snapshot) ==
        PLAINROOT_SYSTEM_INFO_RESULT_OK);
  CHECK(snapshot.valid_fields == 0);
  CHECK(snapshot.timestamp_monotonic_ns == 100);
  CHECK(snapshot.cpu_usage_percent == 0.0);
  CHECK(state.have_previous_cpu);

  SampleSources second{};
  second.cpu_available = true;
  second.cpu = {1100, 450};
  CHECK(compose_snapshot(&state, second, 200, &snapshot) ==
        PLAINROOT_SYSTEM_INFO_RESULT_OK);
  CHECK(snapshot.valid_fields == PLAINROOT_SYSTEM_INFO_CPU_VALID);
  CHECK(std::abs(snapshot.cpu_usage_percent - 50.0) < 1e-12);
}

void test_partial_sources_and_io_error() {
  SamplerState state{};
  auto snapshot = empty_snapshot();
  SampleSources memory_only{};
  memory_only.memory_available = true;
  memory_only.memory = {1000, 250, 750};

  CHECK(compose_snapshot(&state, memory_only, 123, &snapshot) ==
        PLAINROOT_SYSTEM_INFO_RESULT_OK);
  CHECK(snapshot.valid_fields == PLAINROOT_SYSTEM_INFO_MEMORY_VALID);
  CHECK(snapshot.memory_total_bytes == 1000);
  CHECK(snapshot.memory_available_bytes == 250);
  CHECK(snapshot.memory_used_bytes == 750);
  CHECK(snapshot.cpu_usage_percent == 0.0);

  SampleSources no_sources{};
  CHECK(compose_snapshot(&state, no_sources, 456, &snapshot) ==
        PLAINROOT_SYSTEM_INFO_RESULT_IO_ERROR);
  CHECK(snapshot.valid_fields == 0);
  CHECK(snapshot.timestamp_monotonic_ns == 456);
  CHECK(snapshot.memory_total_bytes == 0);
  CHECK(snapshot.memory_available_bytes == 0);
  CHECK(snapshot.memory_used_bytes == 0);
}

void test_counter_reset_reestablishes_baseline() {
  SamplerState state{};
  SampleSources source{};
  source.cpu_available = true;
  auto snapshot = empty_snapshot();

  source.cpu = {100, 40};
  CHECK(compose_snapshot(&state, source, 1, &snapshot) ==
        PLAINROOT_SYSTEM_INFO_RESULT_OK);
  CHECK(snapshot.valid_fields == 0);

  source.cpu = {10, 5};
  CHECK(compose_snapshot(&state, source, 2, &snapshot) ==
        PLAINROOT_SYSTEM_INFO_RESULT_OK);
  CHECK(snapshot.valid_fields == 0);

  source.cpu = {30, 15};
  CHECK(compose_snapshot(&state, source, 3, &snapshot) ==
        PLAINROOT_SYSTEM_INFO_RESULT_OK);
  CHECK(snapshot.valid_fields == PLAINROOT_SYSTEM_INFO_CPU_VALID);
  CHECK(std::abs(snapshot.cpu_usage_percent - 50.0) < 1e-12);

  source.cpu = {40, 35};
  CHECK(compose_snapshot(&state, source, 4, &snapshot) ==
        PLAINROOT_SYSTEM_INFO_RESULT_OK);
  CHECK(snapshot.valid_fields == 0);
}

void test_snapshot_argument_validation() {
  SamplerState state{};
  SampleSources sources{};
  auto snapshot = empty_snapshot();
  snapshot.struct_size = sizeof(snapshot) - 1;
  CHECK(compose_snapshot(&state, sources, 0, &snapshot) ==
        PLAINROOT_SYSTEM_INFO_RESULT_INVALID_ARGUMENT);
  CHECK(compose_snapshot(nullptr, sources, 0, &snapshot) ==
        PLAINROOT_SYSTEM_INFO_RESULT_INVALID_ARGUMENT);
}

} // namespace

int main() {
  test_cpu_procfs_parser();
  test_memory_procfs_parser();
  test_first_cpu_sample_and_warmup_status();
  test_partial_sources_and_io_error();
  test_counter_reset_reestablishes_baseline();
  test_snapshot_argument_validation();
  return failures == 0 ? 0 : 1;
}
