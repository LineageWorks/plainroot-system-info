#ifndef PLAINROOT_SYSTEM_INFO_SYSTEM_INFO_HPP
#define PLAINROOT_SYSTEM_INFO_SYSTEM_INFO_HPP

#include <plainroot/system_info/system_info.h>

#include <optional>
#include <string>

namespace plainroot::system_info {

using Snapshot = plainroot_system_info_snapshot_v1;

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

private:
  plainroot_system_info_sampler* sampler_ = nullptr;
};

} // namespace plainroot::system_info

#endif
