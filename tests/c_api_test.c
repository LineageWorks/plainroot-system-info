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

  plainroot_system_info_snapshot_v1 snapshot = {0};
  snapshot.struct_size = sizeof(snapshot);
  char error[256] = {0};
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
  const plainroot_system_info_result_v1 count_result =
      plainroot_system_info_network_sample_v1(&network, NULL, 0, error,
                                               sizeof(error));
  CHECK(count_result == PLAINROOT_SYSTEM_INFO_RESULT_OK ||
        count_result == PLAINROOT_SYSTEM_INFO_RESULT_BUFFER_TOO_SMALL);
  CHECK(network.interface_count <=
        PLAINROOT_SYSTEM_INFO_MAX_NETWORK_INTERFACES_V1);
  if (count_result == PLAINROOT_SYSTEM_INFO_RESULT_BUFFER_TOO_SMALL) {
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
