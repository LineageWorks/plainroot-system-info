#include "procfs.hpp"
#include "sampler_logic.hpp"

#include <plainroot/system_info/system_info.h>
#include <plainroot/system_info/system_info.hpp>

#include <cmath>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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
using plainroot::system_info::detail::NetworkInterfaceValues;
using plainroot::system_info::detail::NetworkInterfaceIdentity;
using plainroot::system_info::detail::SampleSources;
using plainroot::system_info::detail::SamplerState;
using plainroot::system_info::detail::compose_snapshot;
using plainroot::system_info::detail::parse_cpu_counters;
using plainroot::system_info::detail::parse_memory;
using plainroot::system_info::detail::parse_network_counters;
using plainroot::system_info::detail::filter_stable_network_interfaces;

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

  // /proc/stat contains one aggregate "cpu" line followed by per-core lines.
  // Only the aggregate counters should feed the system-wide CPU percentage.
  std::istringstream live_shape(
      "cpu 100 5 20 200 5 3 2 1 10 2\n"
      "cpu0 900 50 200 100 50 30 20 10 100 20\n");
  CHECK(parse_cpu_counters(live_shape, &counters));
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

std::string network_record(std::string_view name, std::string_view receive,
                           std::string_view transmit) {
  return std::string(name) + ": " + std::string(receive) +
         " 1 2 3 4 5 6 7 " + std::string(transmit) +
         " 9 10 11 12 13 14 15\n";
}

void test_network_procfs_parser() {
  std::vector<NetworkInterfaceValues> interfaces;
  const auto maximum = std::numeric_limits<uint64_t>::max();
  std::ostringstream fixture;
  fixture << "Inter-| Receive | Transmit\n"
             " face |bytes packets errs drop fifo frame compressed multicast|"
             "bytes packets errs drop fifo colls carrier compressed\n"
          << network_record("lo", "42", "84")
          << network_record("eth0:1", "18446744073709551615",
                            "18446744073709551615");
  std::istringstream valid(fixture.str());
  CHECK(parse_network_counters(valid, &interfaces) ==
        PLAINROOT_SYSTEM_INFO_RESULT_OK);
  CHECK(interfaces.size() == 2);
  CHECK(interfaces[0].name == "lo");
  CHECK(interfaces[0].receive_bytes == 42);
  CHECK(interfaces[0].transmit_bytes == 84);
  CHECK(interfaces[1].name == "eth0:1");
  CHECK(interfaces[1].receive_bytes == maximum);
  CHECK(interfaces[1].transmit_bytes == maximum);

  const std::string native_name{"eth\xff", 4};
  std::istringstream native_name_fixture(
      "h1\nh2\n" + network_record(native_name, "7", "9"));
  CHECK(parse_network_counters(native_name_fixture, &interfaces) ==
        PLAINROOT_SYSTEM_INFO_RESULT_OK);
  CHECK(interfaces.size() == 1);
  CHECK(interfaces[0].name == native_name);

  const auto original = interfaces;
  std::istringstream missing_header("only one line\n");
  CHECK(parse_network_counters(missing_header, &interfaces) ==
        PLAINROOT_SYSTEM_INFO_RESULT_IO_ERROR);
  CHECK(interfaces.size() == original.size());
  CHECK(interfaces[0].name == original[0].name);

  std::istringstream missing_delimiter("h1\nh2\nmalformed record\n");
  CHECK(parse_network_counters(missing_delimiter, &interfaces) ==
        PLAINROOT_SYSTEM_INFO_RESULT_IO_ERROR);
  std::istringstream bad_counter(
      "h1\nh2\n" + network_record("eth0", "12x", "34"));
  CHECK(parse_network_counters(bad_counter, &interfaces) ==
        PLAINROOT_SYSTEM_INFO_RESULT_IO_ERROR);
  std::istringstream too_few_counters("h1\nh2\neth0: 1 2 3\n");
  CHECK(parse_network_counters(too_few_counters, &interfaces) ==
        PLAINROOT_SYSTEM_INFO_RESULT_IO_ERROR);

  std::string long_name(PLAINROOT_SYSTEM_INFO_NETWORK_INTERFACE_NAME_MAX_V1,
                        'n');
  std::istringstream oversized_name(
      "h1\nh2\n" + network_record(long_name, "1", "2"));
  CHECK(parse_network_counters(oversized_name, &interfaces) ==
        PLAINROOT_SYSTEM_INFO_RESULT_IO_ERROR);

  std::ostringstream many_interfaces;
  many_interfaces << "h1\nh2\n";
  for (size_t i = 0;
       i < PLAINROOT_SYSTEM_INFO_MAX_NETWORK_INTERFACES_V1 + 1; ++i)
    many_interfaces << network_record("eth0", "1", "2");
  std::istringstream over_limit(many_interfaces.str());
  CHECK(parse_network_counters(over_limit, &interfaces) ==
        PLAINROOT_SYSTEM_INFO_RESULT_LIMIT_EXCEEDED);
  CHECK(interfaces.size() == original.size());
}

void test_network_procfs_interface_set_changes() {
  std::vector<NetworkInterfaceValues> interfaces;
  const std::string headers = "Inter-| Receive | Transmit\n"
                              " face |bytes packets errs drop fifo frame "
                              "compressed multicast|bytes packets errs drop "
                              "fifo colls carrier compressed\n";
  std::istringstream initial(
      headers + network_record("eth0", "100", "200") +
      network_record("wlan0", "300", "400"));
  CHECK(parse_network_counters(initial, &interfaces) ==
        PLAINROOT_SYSTEM_INFO_RESULT_OK);
  CHECK(interfaces.size() == 2);
  CHECK(interfaces[0].name == "eth0");
  CHECK(interfaces[1].name == "wlan0");

  std::istringstream removed(headers + network_record("eth0", "150", "250"));
  CHECK(parse_network_counters(removed, &interfaces) ==
        PLAINROOT_SYSTEM_INFO_RESULT_OK);
  CHECK(interfaces.size() == 1);
  CHECK(interfaces[0].name == "eth0");
  CHECK(interfaces[0].receive_bytes == 150);
  CHECK(interfaces[0].transmit_bytes == 250);

  std::istringstream reinserted(
      headers + network_record("eth0", "175", "275") +
      network_record("wlan0", "10", "20"));
  CHECK(parse_network_counters(reinserted, &interfaces) ==
        PLAINROOT_SYSTEM_INFO_RESULT_OK);
  CHECK(interfaces.size() == 2);
  CHECK(interfaces[0].name == "eth0");
  CHECK(interfaces[1].name == "wlan0");
  CHECK(interfaces[1].receive_bytes == 10);
  CHECK(interfaces[1].transmit_bytes == 20);
}

void test_network_snapshot_filters_identity_changes() {
  const std::vector<NetworkInterfaceValues> counters{
      {0, "lo", 10, 20},
      {0, "wlan0", 1000, 2000},
      {0, "eth0", 3000, 4000},
      {0, "new0", 5000, 6000},
  };
  const std::vector<NetworkInterfaceIdentity> before{
      {1, "lo"}, {7, "wlan0"}, {8, "eth0"}};
  const std::vector<NetworkInterfaceIdentity> after{
      {1, "lo"}, {12, "wlan0"}, {9, "new0"}};

  std::vector<NetworkInterfaceValues> stable;
  CHECK(filter_stable_network_interfaces(counters, before, after, &stable) ==
        PLAINROOT_SYSTEM_INFO_RESULT_OK);
  CHECK(stable.size() == 1);
  CHECK(stable[0].name == "lo");
  CHECK(stable[0].interface_index == 1);
  CHECK(stable[0].receive_bytes == 10);
  CHECK(stable[0].transmit_bytes == 20);

  CHECK(filter_stable_network_interfaces(counters, before, after, nullptr) ==
        PLAINROOT_SYSTEM_INFO_RESULT_INVALID_ARGUMENT);
}

void test_cpp_network_snapshot_ownership() {
  auto snapshot = plainroot::system_info::sample_network();
  CHECK(snapshot.has_value());
  if (!snapshot.has_value()) return;

  CHECK(snapshot->timestamp_monotonic_ns != 0);
  CHECK(snapshot->interfaces.size() <=
        PLAINROOT_SYSTEM_INFO_MAX_NETWORK_INTERFACES_V1);
  if (!snapshot->interfaces.empty()) {
    const std::string expected_name = snapshot->interfaces.front().name;
    auto moved_snapshot = std::move(*snapshot);
    snapshot.reset();
    CHECK(!moved_snapshot.interfaces.empty());
    CHECK(moved_snapshot.interfaces.front().name == expected_name);
  }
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
  test_network_procfs_parser();
  test_network_procfs_interface_set_changes();
  test_network_snapshot_filters_identity_changes();
  test_cpp_network_snapshot_ownership();
  test_first_cpu_sample_and_warmup_status();
  test_partial_sources_and_io_error();
  test_counter_reset_reestablishes_baseline();
  test_snapshot_argument_validation();
  return failures == 0 ? 0 : 1;
}
