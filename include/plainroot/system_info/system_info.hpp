/**
 * @file
 * @brief C++ ownership and access helpers for Linux resource samples.
 *
 * Use the sampler for aggregate CPU deltas and memory snapshots. The C++
 * network helper owns its returned vector of interface counters.
 */

#ifndef PLAINROOT_SYSTEM_INFO_SYSTEM_INFO_HPP
#define PLAINROOT_SYSTEM_INFO_SYSTEM_INFO_HPP

#include <plainroot/system_info/system_info.h>

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace plainroot::system_info {

using Snapshot = plainroot_system_info_snapshot_v1;
using SnapshotV2 = plainroot_system_info_snapshot_v2;
using SnapshotV3 = plainroot_system_info_snapshot_v3;

struct NetworkInterface {
  uint32_t interface_index = 0;
  std::string name;
  uint64_t receive_bytes = 0;
  uint64_t transmit_bytes = 0;
};

struct NetworkSnapshot {
  uint64_t timestamp_monotonic_ns = 0;
  std::vector<NetworkInterface> interfaces;
};

struct CpuCoreCounter {
  uint32_t core_index = 0;
  uint64_t total_ticks = 0;
  uint64_t idle_ticks = 0;
};

struct CpuCoresSnapshot {
  uint64_t timestamp_monotonic_ns = 0;
  std::vector<CpuCoreCounter> cores;
};

inline std::optional<CpuCoresSnapshot> sample_cpu_cores(
    std::string* error = nullptr) {
  std::array<plainroot_system_info_cpu_core_counter_v1,
             PLAINROOT_SYSTEM_INFO_MAX_CPU_CORES_V1>
      records{};
  plainroot_system_info_cpu_cores_snapshot_v1 snapshot{};
  snapshot.struct_size = sizeof(snapshot);
  char message[512]{};
  const auto result = plainroot_system_info_cpu_cores_sample_v1(
      &snapshot, records.data(), records.size(), message, sizeof(message));
  if (error != nullptr) *error = message;
  if (result != PLAINROOT_SYSTEM_INFO_RESULT_OK) return std::nullopt;

  CpuCoresSnapshot output{};
  output.timestamp_monotonic_ns = snapshot.timestamp_monotonic_ns;
  output.cores.reserve(snapshot.core_count);
  for (size_t index = 0; index < snapshot.core_count; ++index) {
    const auto& record = records[index];
    output.cores.push_back(
        {record.core_index, record.total_ticks, record.idle_ticks});
  }
  return output;
}

inline std::optional<NetworkSnapshot> sample_network(
    std::string* error = nullptr) {
  std::array<plainroot_system_info_network_interface_v1,
             PLAINROOT_SYSTEM_INFO_MAX_NETWORK_INTERFACES_V1>
      records{};
  plainroot_system_info_network_snapshot_v1 snapshot{};
  snapshot.struct_size = sizeof(snapshot);
  char message[512]{};
  const auto result = plainroot_system_info_network_sample_v1(
      &snapshot, records.data(), records.size(), message, sizeof(message));
  if (error != nullptr) *error = message;
  if (result != PLAINROOT_SYSTEM_INFO_RESULT_OK) return std::nullopt;

  NetworkSnapshot output{};
  output.timestamp_monotonic_ns = snapshot.timestamp_monotonic_ns;
  output.interfaces.reserve(snapshot.interface_count);
  for (size_t i = 0; i < snapshot.interface_count; ++i) {
    const auto& record = records[i];
    output.interfaces.push_back(
        {record.interface_index,
         std::string(record.name, record.name_length),
         record.receive_bytes,
         record.transmit_bytes});
  }
  return output;
}

class Sampler final {
public:
  Sampler() : sampler_(plainroot_system_info_sampler_create_v1()) {}
  ~Sampler() { plainroot_system_info_sampler_destroy(sampler_); }
  Sampler(const Sampler&) = delete;
  Sampler& operator=(const Sampler&) = delete;
  Sampler(Sampler&& other) noexcept : sampler_(other.sampler_) {
    other.sampler_ = nullptr;
  }
  Sampler& operator=(Sampler&& other) noexcept {
    if (this != &other) {
      plainroot_system_info_sampler_destroy(sampler_);
      sampler_ = other.sampler_;
      other.sampler_ = nullptr;
    }
    return *this;
  }

  bool valid() const noexcept { return sampler_ != nullptr; }
  std::optional<Snapshot> sample(std::string* error = nullptr) {
    Snapshot snapshot{};
    snapshot.struct_size = sizeof(snapshot);
    char message[512]{};
    const auto result = plainroot_system_info_sampler_sample_v1(
        sampler_, &snapshot, message, sizeof(message));
    if (error != nullptr) *error = message;
    if (result != PLAINROOT_SYSTEM_INFO_RESULT_OK) return std::nullopt;
    return snapshot;
  }

  std::optional<SnapshotV2> sample_v2(std::string* error = nullptr) {
    SnapshotV2 snapshot{};
    snapshot.struct_size = sizeof(snapshot);
    char message[512]{};
    const auto result = plainroot_system_info_sampler_sample_v2(
        sampler_, &snapshot, message, sizeof(message));
    if (error != nullptr) *error = message;
    if (result != PLAINROOT_SYSTEM_INFO_RESULT_OK) return std::nullopt;
    return snapshot;
  }

  std::optional<SnapshotV3> sample_v3(std::string* error = nullptr) {
    SnapshotV3 snapshot{};
    snapshot.struct_size = sizeof(snapshot);
    char message[512]{};
    const auto result = plainroot_system_info_sampler_sample_v3(
        sampler_, &snapshot, message, sizeof(message));
    if (error != nullptr) *error = message;
    if (result != PLAINROOT_SYSTEM_INFO_RESULT_OK) return std::nullopt;
    return snapshot;
  }

private:
  plainroot_system_info_sampler* sampler_ = nullptr;
};

} // namespace plainroot::system_info

#endif
