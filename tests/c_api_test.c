#include <plainroot/system_info/system_info.h>

#include <math.h>
#include <stdio.h>

static int failures = 0;

static void check(int condition, const char* expression, int line) {
  if (condition) return;
  fprintf(stderr, "system-info C API test failure at line %d: %s\n", line,
          expression);
  ++failures;
}

#define CHECK(expression) check((expression), #expression, __LINE__)

int main(void) {
  CHECK(plainroot_system_info_abi_version() ==
        PLAINROOT_SYSTEM_INFO_ABI_VERSION);

  plainroot_system_info_sampler* sampler =
      plainroot_system_info_sampler_create_v1();
  CHECK(sampler != NULL);
  if (sampler == NULL) return 1;

  plainroot_system_info_snapshot_v1 invalid_snapshot = {0};
  invalid_snapshot.struct_size = sizeof(invalid_snapshot);
  char error[256] = {0};
  CHECK(plainroot_system_info_sampler_sample_v1(
            NULL, &invalid_snapshot, error, sizeof(error)) ==
        PLAINROOT_SYSTEM_INFO_RESULT_INVALID_ARGUMENT);
  CHECK(error[0] != '\0');

  plainroot_system_info_snapshot_v1 snapshot = {0};
  snapshot.struct_size = sizeof(snapshot);
  const plainroot_system_info_result_v1 result =
      plainroot_system_info_sampler_sample_v1(
          sampler, &snapshot, error, sizeof(error));

  CHECK(result == PLAINROOT_SYSTEM_INFO_RESULT_OK ||
        result == PLAINROOT_SYSTEM_INFO_RESULT_IO_ERROR);
  CHECK((snapshot.valid_fields &
         ~(PLAINROOT_SYSTEM_INFO_CPU_VALID |
           PLAINROOT_SYSTEM_INFO_MEMORY_VALID)) == 0);
  if (result == PLAINROOT_SYSTEM_INFO_RESULT_OK) {
    CHECK(error[0] == '\0');
    if ((snapshot.valid_fields & PLAINROOT_SYSTEM_INFO_CPU_VALID) != 0) {
      CHECK(isfinite(snapshot.cpu_usage_percent));
      CHECK(snapshot.cpu_usage_percent >= 0.0);
      CHECK(snapshot.cpu_usage_percent <= 100.0);
    } else {
      CHECK(snapshot.cpu_usage_percent == 0.0);
    }
    if ((snapshot.valid_fields & PLAINROOT_SYSTEM_INFO_MEMORY_VALID) != 0) {
      CHECK(snapshot.memory_available_bytes <= snapshot.memory_total_bytes);
      CHECK(snapshot.memory_used_bytes == snapshot.memory_total_bytes -
                                               snapshot.memory_available_bytes);
    } else {
      CHECK(snapshot.memory_total_bytes == 0);
      CHECK(snapshot.memory_available_bytes == 0);
      CHECK(snapshot.memory_used_bytes == 0);
    }
  } else {
    CHECK(error[0] != '\0');
    CHECK(snapshot.valid_fields == 0);
  }

  plainroot_system_info_network_snapshot_v1 network = {0};
  network.struct_size = sizeof(network);
  CHECK(plainroot_system_info_network_sample_v1(
            NULL, NULL, 0, error, sizeof(error)) ==
        PLAINROOT_SYSTEM_INFO_RESULT_INVALID_ARGUMENT);
  CHECK(error[0] != '\0');
  plainroot_system_info_network_snapshot_v1 invalid_network = {0};
  invalid_network.struct_size = sizeof(invalid_network) - 1;
  CHECK(plainroot_system_info_network_sample_v1(
            &invalid_network, NULL, 0, error, sizeof(error)) ==
        PLAINROOT_SYSTEM_INFO_RESULT_INVALID_ARGUMENT);
  CHECK(error[0] != '\0');
  network.struct_size = sizeof(network);
  CHECK(plainroot_system_info_network_sample_v1(
            &network, NULL, 1, error, sizeof(error)) ==
        PLAINROOT_SYSTEM_INFO_RESULT_INVALID_ARGUMENT);
  CHECK(error[0] != '\0');

  network.struct_size = sizeof(network);
  const plainroot_system_info_result_v1 count_result =
      plainroot_system_info_network_sample_v1(&network, NULL, 0, error,
                                               sizeof(error));
  CHECK(count_result == PLAINROOT_SYSTEM_INFO_RESULT_OK ||
        count_result == PLAINROOT_SYSTEM_INFO_RESULT_BUFFER_TOO_SMALL);
  CHECK(network.interface_count <=
        PLAINROOT_SYSTEM_INFO_MAX_NETWORK_INTERFACES_V1);
  if (count_result == PLAINROOT_SYSTEM_INFO_RESULT_BUFFER_TOO_SMALL) {
    plainroot_system_info_network_interface_v1 canary = {0};
    canary.interface_index = 0x12345678;
    canary.name_length = 1;
    canary.name[0] = 'x';
    canary.receive_bytes = 0x123456789abcdef0ULL;
    canary.transmit_bytes = 0x0fedcba987654321ULL;
    network.struct_size = sizeof(network);
    const plainroot_system_info_result_v1 small_result =
        plainroot_system_info_network_sample_v1(
            &network, &canary, 0, error, sizeof(error));
    CHECK(small_result == PLAINROOT_SYSTEM_INFO_RESULT_BUFFER_TOO_SMALL);
    CHECK(network.interface_count > 0);
    CHECK(network.interface_count <=
          PLAINROOT_SYSTEM_INFO_MAX_NETWORK_INTERFACES_V1);
    CHECK(canary.interface_index == 0x12345678);
    CHECK(canary.name_length == 1);
    CHECK(canary.name[0] == 'x');
    CHECK(canary.receive_bytes == 0x123456789abcdef0ULL);
    CHECK(canary.transmit_bytes == 0x0fedcba987654321ULL);

    plainroot_system_info_network_interface_v1 interfaces[
        PLAINROOT_SYSTEM_INFO_MAX_NETWORK_INTERFACES_V1] = {{0}};
    network.struct_size = sizeof(network);
    const plainroot_system_info_result_v1 sample_result =
        plainroot_system_info_network_sample_v1(
            &network, interfaces,
            PLAINROOT_SYSTEM_INFO_MAX_NETWORK_INTERFACES_V1, error,
            sizeof(error));
    CHECK(sample_result == PLAINROOT_SYSTEM_INFO_RESULT_OK);
    CHECK(error[0] == '\0');
    CHECK(network.timestamp_monotonic_ns != 0);
    CHECK(network.interface_count <=
          PLAINROOT_SYSTEM_INFO_MAX_NETWORK_INTERFACES_V1);
    for (size_t index = 0; index < network.interface_count; ++index) {
      CHECK(interfaces[index].name_length > 0);
      CHECK(interfaces[index].name_length <
            PLAINROOT_SYSTEM_INFO_NETWORK_INTERFACE_NAME_MAX_V1);
      CHECK(interfaces[index].name[interfaces[index].name_length] == '\0');
      CHECK(interfaces[index].interface_index != 0);
    }
  }

  plainroot_system_info_sampler_destroy(sampler);
  return failures == 0 ? 0 : 1;
}
