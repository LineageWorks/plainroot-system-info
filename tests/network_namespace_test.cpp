#include <plainroot/system_info/system_info.hpp>

#include <fcntl.h>
#include <linux/netlink.h>
#include <linux/nsfs.h>
#include <linux/rtnetlink.h>
#include <net/if.h>
#include <sched.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {

bool fail(std::string_view message) {
  std::cerr << "private network namespace test: " << message << '\n';
  return false;
}

bool is_private_network_namespace() {
  if (geteuid() != 0)
    return fail("test must run as root inside its mapped user namespace");

  std::ifstream uid_map("/proc/self/uid_map");
  uint64_t inside = 0;
  [[maybe_unused]] uint64_t outside = 0;
  uint64_t length = 0;
  std::string trailing;
  if (!(uid_map >> inside >> outside >> length) || (uid_map >> trailing) ||
      inside != 0 || length != 1)
    return fail("test is not running in a single-UID mapped user namespace");

  const int user_fd = open("/proc/self/ns/user", O_RDONLY | O_CLOEXEC);
  const int net_fd = open("/proc/self/ns/net", O_RDONLY | O_CLOEXEC);
  if (user_fd < 0 || net_fd < 0) {
    if (user_fd >= 0)
      close(user_fd);
    if (net_fd >= 0)
      close(net_fd);
    return fail("unable to inspect namespace ownership");
  }
  const int owner_fd = ioctl(net_fd, NS_GET_USERNS);
  struct stat current_user{};
  struct stat network_owner{};
  const bool inspected = owner_fd >= 0 && fstat(user_fd, &current_user) == 0 &&
                         fstat(owner_fd, &network_owner) == 0;
  if (owner_fd >= 0)
    close(owner_fd);
  close(net_fd);
  close(user_fd);
  if (!inspected)
    return fail("unable to verify network namespace owner");
  if (current_user.st_dev != network_owner.st_dev ||
      current_user.st_ino != network_owner.st_ino)
    return fail("network namespace is not owned by this mapped user namespace");
  return true;
}

bool rename_interface(unsigned int index, std::string_view new_name) {
  const int socket_fd =
      socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, NETLINK_ROUTE);
  if (socket_fd < 0)
    return fail("unable to open route netlink socket");

  sockaddr_nl local{};
  local.nl_family = AF_NETLINK;
  if (bind(socket_fd, reinterpret_cast<sockaddr *>(&local), sizeof(local)) !=
      0) {
    close(socket_fd);
    return fail("unable to bind route netlink socket");
  }

  struct Request {
    nlmsghdr header;
    ifinfomsg interface;
    std::array<std::byte, RTA_SPACE(IFNAMSIZ)> attributes;
  } request{};
  request.header.nlmsg_len = NLMSG_LENGTH(sizeof(ifinfomsg));
  request.header.nlmsg_type = RTM_NEWLINK;
  request.header.nlmsg_flags = NLM_F_REQUEST | NLM_F_ACK;
  request.header.nlmsg_seq = 1;
  request.interface.ifi_family = AF_UNSPEC;
  request.interface.ifi_index = static_cast<int>(index);

  auto *attribute =
      reinterpret_cast<rtattr *>(reinterpret_cast<std::byte *>(&request) +
                                 NLMSG_ALIGN(request.header.nlmsg_len));
  attribute->rta_type = IFLA_IFNAME;
  attribute->rta_len = RTA_LENGTH(new_name.size() + 1);
  std::memcpy(RTA_DATA(attribute), new_name.data(), new_name.size());
  static_cast<char *>(RTA_DATA(attribute))[new_name.size()] = '\0';
  request.header.nlmsg_len = static_cast<unsigned int>(
      NLMSG_ALIGN(request.header.nlmsg_len) + RTA_LENGTH(new_name.size() + 1));

  sockaddr_nl kernel{};
  kernel.nl_family = AF_NETLINK;
  const auto sent =
      sendto(socket_fd, &request, request.header.nlmsg_len, 0,
             reinterpret_cast<sockaddr *>(&kernel), sizeof(kernel));
  if (sent != static_cast<ssize_t>(request.header.nlmsg_len)) {
    close(socket_fd);
    return fail("unable to send interface rename request");
  }

  alignas(nlmsghdr) std::array<std::byte, 4096> response{};
  const auto received = recv(socket_fd, response.data(), response.size(), 0);
  close(socket_fd);
  if (received < 0)
    return fail("unable to receive interface rename response");

  int remaining = static_cast<int>(received);
  for (auto *header = reinterpret_cast<nlmsghdr *>(response.data());
       NLMSG_OK(header, remaining); header = NLMSG_NEXT(header, remaining)) {
    if (header->nlmsg_type != NLMSG_ERROR ||
        header->nlmsg_len < NLMSG_LENGTH(sizeof(nlmsgerr)))
      continue;
    const auto *error = static_cast<const nlmsgerr *>(NLMSG_DATA(header));
    if (error->error == 0)
      return true;
    return fail("kernel rejected interface rename request");
  }
  return fail("kernel returned no acknowledgement for interface rename");
}

bool run_ip(std::initializer_list<const char *> arguments) {
  std::vector<char *> argv;
  argv.reserve(arguments.size() + 2);
  argv.push_back(const_cast<char *>(PLAINROOT_SYSTEM_INFO_TEST_IP_PATH));
  for (const auto *argument : arguments)
    argv.push_back(const_cast<char *>(argument));
  argv.push_back(nullptr);

  const pid_t child = fork();
  if (child < 0) return fail("unable to start iproute2 test helper");
  if (child == 0) {
    execv(argv.front(), argv.data());
    _exit(127);
  }

  int status = 0;
  pid_t waited = 0;
  do {
    waited = waitpid(child, &status, 0);
  } while (waited < 0 && errno == EINTR);
  if (waited < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0)
    return fail("iproute2 link operation failed inside the private namespace");
  return true;
}

bool create_test_veth_pair() {
  if (if_nametoindex("prmon0") != 0 || if_nametoindex("prmon1") != 0)
    return fail("test veth interface name is already present");
  return run_ip({"link", "add", "prmon0", "type", "veth", "peer", "name",
                 "prmon1"});
}

bool delete_test_veth_pair() {
  return run_ip({"link", "delete", "prmon0"});
}

bool has_interface(std::string_view name, unsigned int expected_index,
                   bool expected_present) {
  std::string error;
  const auto snapshot = plainroot::system_info::sample_network(&error);
  if (!snapshot) {
    std::cerr << "private network namespace test: snapshot failed: " << error
              << '\n';
    return false;
  }

  bool found = false;
  for (const auto &interface : snapshot->interfaces) {
    if (interface.name != name)
      continue;
    found = true;
    if (expected_index != 0 && interface.interface_index != expected_index)
      return fail("interface appeared with an unexpected index");
  }
  if (found != expected_present) {
    std::cerr << "private network namespace test: interface '" << name
              << (expected_present ? "' was not found\n"
                                   : "' was not removed\n");
    return false;
  }
  return true;
}

class LoopbackRestore final {
public:
  explicit LoopbackRestore(unsigned int index) : index_(index) {}
  ~LoopbackRestore() {
    if (renamed_)
      (void)rename_interface(index_, "lo");
  }

  bool rename(std::string_view name) {
    if (!rename_interface(index_, name))
      return false;
    renamed_ = name != "lo";
    return true;
  }

private:
  unsigned int index_;
  bool renamed_ = false;
};

bool worker_network_namespace(unsigned int loopback_index) {
  bool worker_ok = false;
  std::thread worker([&] {
    // Only this thread enters the new network namespace. Its interface
    // identities and byte counters must both come from that namespace.
    if (unshare(CLONE_NEWNET) != 0) return;
    const auto index = if_nametoindex("lo");
    if (!index || !rename_interface(index, "prworker")) return;
    worker_ok = has_interface("prworker", index, true) && has_interface("lo", 0, false);
  });
  worker.join();
  return worker_ok && has_interface("lo", loopback_index, true);
}

} // namespace

int main(int argc, char **argv) {
  if (std::getenv("PLAINROOT_SYSTEM_INFO_PRIVATE_NETNS_TEST") == nullptr) {
    fail("missing private namespace test marker");
    return 1;
  }
  if (!is_private_network_namespace())
    return 1;

  const auto loopback_index = if_nametoindex("lo");
  if (loopback_index == 0) {
    fail("loopback interface is unavailable");
    return 1;
  }
  if (argc == 2 && std::string_view(argv[1]) == "--worker-namespace")
    return worker_network_namespace(loopback_index) ? 0 : 1;
  LoopbackRestore restore(loopback_index);
  if (!has_interface("lo", loopback_index, true) ||
      !has_interface("prmon0", 0, false) ||
      !has_interface("prmon1", 0, false))
    return 1;

  if (!restore.rename("prmon0") ||
      !has_interface("prmon0", loopback_index, true) ||
      !has_interface("lo", 0, false))
    return 1;

  if (!restore.rename("lo") || !has_interface("lo", loopback_index, true) ||
      !has_interface("prmon0", 0, false) ||
      !has_interface("prmon1", 0, false))
    return 1;

  if (!restore.rename("prmon0") ||
      !has_interface("prmon0", loopback_index, true) ||
      !has_interface("lo", 0, false))
    return 1;

  if (!restore.rename("lo") || !has_interface("lo", loopback_index, true) ||
      !has_interface("prmon0", 0, false) ||
      !has_interface("prmon1", 0, false))
    return 1;

  if (!create_test_veth_pair() ||
      !has_interface("prmon0", 0, true) ||
      !has_interface("prmon1", 0, true))
    return 1;
  const auto first_veth_index = if_nametoindex("prmon0");
  if (first_veth_index == 0 ||
      !has_interface("prmon0", first_veth_index, true) ||
      !delete_test_veth_pair() || !has_interface("prmon0", 0, false) ||
      !has_interface("prmon1", 0, false) ||
      !create_test_veth_pair())
    return 1;

  const auto recreated_veth_index = if_nametoindex("prmon0");
  const auto recreated_peer_index = if_nametoindex("prmon1");
  if (recreated_veth_index == 0 || recreated_peer_index == 0 ||
      !has_interface("prmon0", recreated_veth_index, true) ||
      !has_interface("prmon1", recreated_peer_index, true) ||
      !delete_test_veth_pair() || !has_interface("prmon0", 0, false) ||
      !has_interface("prmon1", 0, false))
    return 1;

  std::cout << "private network interface rename and veth lifecycle "
               "snapshots passed\n";
  return 0;
}
