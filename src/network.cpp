#include <plainroot/system_info/system_info.h>

#include "procfs.hpp"

#include <charconv>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <net/if.h>
#include <memory>
#include <new>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace plainroot::system_info::detail {
namespace {

bool parse_unsigned(const std::string& text, uint64_t* value) {
  if (value == nullptr || text.empty()) return false;
  const auto [end, error] =
      std::from_chars(text.data(), text.data() + text.size(), *value);
  return error == std::errc{} && end == text.data() + text.size();
}

const NetworkInterfaceIdentity* find_identity(
    const std::vector<NetworkInterfaceIdentity>& interfaces,
    const std::string& name) {
  for (const auto& interface : interfaces) {
    if (interface.name == name) return &interface;
  }
  return nullptr;
}

} // namespace

plainroot_system_info_result_v1 parse_network_counters(
    std::istream& input, std::vector<NetworkInterfaceValues>* interfaces) {
  if (interfaces == nullptr)
    return PLAINROOT_SYSTEM_INFO_RESULT_INVALID_ARGUMENT;

  std::string header;
  if (!std::getline(input, header) || !std::getline(input, header))
    return PLAINROOT_SYSTEM_INFO_RESULT_IO_ERROR;

  std::vector<NetworkInterfaceValues> parsed;
  std::string line;
  while (std::getline(input, line)) {
    const auto delimiter = line.rfind(':');
    if (delimiter == std::string::npos)
      return PLAINROOT_SYSTEM_INFO_RESULT_IO_ERROR;

    const auto name_begin = line.find_first_not_of(" \t");
    if (name_begin == std::string::npos || name_begin >= delimiter)
      return PLAINROOT_SYSTEM_INFO_RESULT_IO_ERROR;
    auto name_end = delimiter;
    while (name_end > name_begin &&
           (line[name_end - 1] == ' ' || line[name_end - 1] == '\t'))
      --name_end;
    const auto name_length = name_end - name_begin;
    if (name_length == 0 ||
        name_length >=
            PLAINROOT_SYSTEM_INFO_NETWORK_INTERFACE_NAME_MAX_V1)
      return PLAINROOT_SYSTEM_INFO_RESULT_IO_ERROR;

    std::istringstream fields(line.substr(delimiter + 1));
    std::string token;
    uint64_t receive_bytes = 0;
    uint64_t transmit_bytes = 0;
    size_t counter_index = 0;
    while (fields >> token) {
      uint64_t value = 0;
      if (!parse_unsigned(token, &value))
        return PLAINROOT_SYSTEM_INFO_RESULT_IO_ERROR;
      if (counter_index == 0) receive_bytes = value;
      if (counter_index == 8) transmit_bytes = value;
      ++counter_index;
    }
    if (fields.bad() || !fields.eof() || counter_index < 16)
      return PLAINROOT_SYSTEM_INFO_RESULT_IO_ERROR;

    if (parsed.size() >= PLAINROOT_SYSTEM_INFO_MAX_NETWORK_INTERFACES_V1)
      return PLAINROOT_SYSTEM_INFO_RESULT_LIMIT_EXCEEDED;
    parsed.push_back({0, line.substr(name_begin, name_length), receive_bytes,
                      transmit_bytes});
  }
  if (input.bad() || !input.eof())
    return PLAINROOT_SYSTEM_INFO_RESULT_IO_ERROR;

  *interfaces = std::move(parsed);
  return PLAINROOT_SYSTEM_INFO_RESULT_OK;
}

plainroot_system_info_result_v1 filter_stable_network_interfaces(
    const std::vector<NetworkInterfaceValues>& counters,
    const std::vector<NetworkInterfaceIdentity>& before,
    const std::vector<NetworkInterfaceIdentity>& after,
    std::vector<NetworkInterfaceValues>* interfaces) {
  if (interfaces == nullptr)
    return PLAINROOT_SYSTEM_INFO_RESULT_INVALID_ARGUMENT;

  std::vector<NetworkInterfaceValues> stable;
  stable.reserve(counters.size());
  for (const auto& counter : counters) {
    const auto* initial = find_identity(before, counter.name);
    const auto* current = find_identity(after, counter.name);
    if (initial == nullptr || current == nullptr ||
        initial->interface_index == 0 ||
        initial->interface_index != current->interface_index)
      continue;

    auto record = counter;
    record.interface_index = initial->interface_index;
    stable.push_back(std::move(record));
  }

  *interfaces = std::move(stable);
  return PLAINROOT_SYSTEM_INFO_RESULT_OK;
}

plainroot_system_info_result_v1 enumerate_network_interface_identities(
    std::vector<NetworkInterfaceIdentity>* interfaces) {
  if (interfaces == nullptr)
    return PLAINROOT_SYSTEM_INFO_RESULT_INVALID_ARGUMENT;

  errno = 0;
  std::unique_ptr<struct if_nameindex, decltype(&if_freenameindex)> names(
      if_nameindex(), &if_freenameindex);
  if (names == nullptr) {
    return errno == ENOMEM || errno == ENOBUFS
               ? PLAINROOT_SYSTEM_INFO_RESULT_OUT_OF_MEMORY
               : PLAINROOT_SYSTEM_INFO_RESULT_IO_ERROR;
  }

  std::vector<NetworkInterfaceIdentity> current;
  for (auto* entry = names.get(); entry->if_index != 0; ++entry) {
    if (entry->if_name == nullptr)
      return PLAINROOT_SYSTEM_INFO_RESULT_IO_ERROR;
    const size_t name_length = std::strlen(entry->if_name);
    if (name_length == 0 ||
        name_length >=
            PLAINROOT_SYSTEM_INFO_NETWORK_INTERFACE_NAME_MAX_V1)
      return PLAINROOT_SYSTEM_INFO_RESULT_IO_ERROR;
    if (current.size() >= PLAINROOT_SYSTEM_INFO_MAX_NETWORK_INTERFACES_V1)
      return PLAINROOT_SYSTEM_INFO_RESULT_LIMIT_EXCEEDED;
    current.push_back(
        {static_cast<uint32_t>(entry->if_index), entry->if_name});
  }

  *interfaces = std::move(current);
  return PLAINROOT_SYSTEM_INFO_RESULT_OK;
}

plainroot_system_info_result_v1 read_network_interfaces(
    std::vector<NetworkInterfaceValues>* interfaces) {
  if (interfaces == nullptr)
    return PLAINROOT_SYSTEM_INFO_RESULT_INVALID_ARGUMENT;

  std::vector<NetworkInterfaceIdentity> identities_before;
  auto result = enumerate_network_interface_identities(&identities_before);
  if (result != PLAINROOT_SYSTEM_INFO_RESULT_OK) return result;

  std::ifstream input("/proc/thread-self/net/dev");
  if (!input) return PLAINROOT_SYSTEM_INFO_RESULT_IO_ERROR;

  std::vector<NetworkInterfaceValues> parsed;
  result = parse_network_counters(input, &parsed);
  if (result != PLAINROOT_SYSTEM_INFO_RESULT_OK) return result;

  std::vector<NetworkInterfaceIdentity> identities_after;
  result = enumerate_network_interface_identities(&identities_after);
  if (result != PLAINROOT_SYSTEM_INFO_RESULT_OK) return result;

  // The procfs counters and if_nameindex() are separate kernel snapshots. Omit any
  // record whose name/index identity changed across the procfs read so stale
  // counters cannot be paired with a same-name replacement that has a new
  // kernel interface index.
  return filter_stable_network_interfaces(parsed, identities_before,
                                            identities_after, interfaces);
}

} // namespace plainroot::system_info::detail

namespace {

uint64_t monotonic_now_ns() {
  const auto now = std::chrono::steady_clock::now().time_since_epoch();
  return static_cast<uint64_t>(
      std::chrono::duration_cast<std::chrono::nanoseconds>(now).count());
}

void set_error(char* buffer, size_t size, const char* message) {
  if (buffer == nullptr || size == 0) return;
  std::snprintf(buffer, size, "%s", message);
}

} // namespace

extern "C" plainroot_system_info_result_v1
plainroot_system_info_network_sample_v1(
    plainroot_system_info_network_snapshot_v1* snapshot,
    plainroot_system_info_network_interface_v1* interfaces,
    size_t interface_capacity, char* error_buffer, size_t error_buffer_size) {
  if (error_buffer != nullptr && error_buffer_size > 0) error_buffer[0] = '\0';
  if (snapshot == nullptr ||
      snapshot->struct_size <
          sizeof(plainroot_system_info_network_snapshot_v1) ||
      (interfaces == nullptr && interface_capacity != 0)) {
    set_error(error_buffer, error_buffer_size,
              "invalid snapshot or interface buffer");
    return PLAINROOT_SYSTEM_INFO_RESULT_INVALID_ARGUMENT;
  }

  snapshot->reserved = 0;
  snapshot->timestamp_monotonic_ns = monotonic_now_ns();
  snapshot->interface_count = 0;

  try {
    std::vector<plainroot::system_info::detail::NetworkInterfaceValues>
        current;
    const auto result =
        plainroot::system_info::detail::read_network_interfaces(&current);
    if (result != PLAINROOT_SYSTEM_INFO_RESULT_OK) {
      if (result == PLAINROOT_SYSTEM_INFO_RESULT_LIMIT_EXCEEDED)
        set_error(error_buffer, error_buffer_size,
                  "network interface limit exceeded");
      else if (result == PLAINROOT_SYSTEM_INFO_RESULT_OUT_OF_MEMORY)
        set_error(error_buffer, error_buffer_size,
                  "out of memory while enumerating network interfaces");
      else
        set_error(error_buffer, error_buffer_size,
                  "unable to capture a network interface snapshot");
      return result;
    }

    snapshot->timestamp_monotonic_ns = monotonic_now_ns();
    snapshot->interface_count = current.size();
    if (interface_capacity < current.size()) {
      set_error(error_buffer, error_buffer_size,
                "network interface output buffer is too small");
      return PLAINROOT_SYSTEM_INFO_RESULT_BUFFER_TOO_SMALL;
    }

    for (size_t i = 0; i < current.size(); ++i) {
      auto& output = interfaces[i];
      const auto& source = current[i];
      output.interface_index = source.interface_index;
      output.name_length = static_cast<uint32_t>(source.name.size());
      std::memset(output.name, 0, sizeof(output.name));
      std::memcpy(output.name, source.name.data(), source.name.size());
      output.receive_bytes = source.receive_bytes;
      output.transmit_bytes = source.transmit_bytes;
    }
    return PLAINROOT_SYSTEM_INFO_RESULT_OK;
  } catch (const std::bad_alloc&) {
    set_error(error_buffer, error_buffer_size,
              "out of memory while sampling network interfaces");
    return PLAINROOT_SYSTEM_INFO_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unexpected network sampling error");
    return PLAINROOT_SYSTEM_INFO_RESULT_INTERNAL_ERROR;
  }
}
