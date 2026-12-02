# plainroot-system-info

`plainroot-system-info` is a read-only, in-process Linux system metrics library.
It reports CPU utilization and physical-memory totals from procfs, optional
swap totals, and network interface byte counters from `/proc/net/dev`. It does
not run a daemon, change host policy, or own network, audio, storage, or power
controls.

CPU utilization is computed from the difference between two aggregate
`/proc/stat` samples. Total ticks sum user, nice, system, idle, iowait, irq,
softirq, and steal; idle ticks include iowait. Usage is
`100 × (delta_total - delta_idle) / delta_total`. Guest counters are not added
again because Linux includes them in user and nice. A sampler's first readable
CPU sample establishes a baseline but has no valid CPU percentage.
Memory data is available immediately when `/proc/meminfo` provides both
`MemTotal` and `MemAvailable`; availability follows the Linux `MemAvailable`
estimate. The original `plainroot_system_info_snapshot_v1` API reports
physical-memory values. The additive v2 snapshot API also reports swap totals
when `/proc/meminfo` provides both `SwapTotal` and `SwapFree`; check
`PLAINROOT_SYSTEM_INFO_SWAP_VALID` before reading those fields. A valid zero
swap total means the host has swap disabled.
The additive v3 API exposes raw `MemFree`, `Cached`, and `Shmem` values when
available. Linux reports shared memory as part of `Cached`; consumers building
disjoint categories should subtract `Shmem` from `Cached` before displaying
both as separate slices.

Per-core CPU counter snapshots are available through the additive
`plainroot_system_info_cpu_cores_sample_v1` API and the C++ `sample_cpu_cores()`
wrapper. They return cumulative total and idle ticks keyed by Linux CPU index;
consumers derive per-core utilization from successive snapshots, just as they
derive network rates from interface counters.

`RESULT_OK` means at least one source was read, not that every output metric is
valid. Always check `valid_fields`; it can be zero on a readable CPU warmup
sample if memory is unavailable. `IO_ERROR` means neither procfs source could
be read. When one source is unavailable, the other source can still be
returned.

Network sampling is stateless. Each call returns a monotonic timestamp and a
bounded list of interface names, kernel interface indices, and cumulative RX/TX
byte counters. The maximum is 256 interfaces. Names use the kernel's native
bytes and fit the Linux interface-name limit; they are not guaranteed to be
UTF-8. Interface identity should be tracked by both index and name because an
index can be reused after removal. Since procfs counters and interface
identities are read separately, each sample brackets the procfs read with two
interface identity snapshots. Records whose name/index pair changed during
that interval are omitted; the next sample can report the settled interface.
A removal and recreation that reuses the same name and index entirely between
observations cannot be distinguished from a continuously present interface,
so consumers should also detect counter decreases. The API reports a complete
stable sample or an error; it does not return a partially filled list. The
consumer derives rates from successive counters and timestamps, and should
suppress the first sample and any sample after an interface change or counter
reset.

The C API accepts a caller-owned array. A null array with zero capacity queries
the required count and returns `BUFFER_TOO_SMALL` when interfaces exist. The
C++ `sample_network()` wrapper provides an owned vector for ordinary callers.

The C API is versioned and uses an opaque sampler handle. The C++ header is a
small RAII wrapper over that API. Consumers can use the Meson pkg-config
dependency `plainroot-system-info`.

The C++ test suite uses procfs text fixtures to cover CPU, memory, and network
counter parsing, including native interface-name bytes, maximum counter values,
malformed records, interface-count limits, and filtering records across a
same-name interface replacement. It also covers CPU warmup and
counter-reset behavior, partial source availability, and snapshot validity.
The C ABI smoke test exercises host sampling and network count queries; when
interfaces are present, it also verifies buffer-too-small behavior without
partially writing interface records.

An opt-in integration test uses `unshare --user --map-root-user --net` and
iproute2 to rename the namespace's loopback interface and create, remove, and
recreate a veth pair. It verifies each snapshot, including the recreated
interfaces' current kernel indices, without changing host network links.
Enable it with
`-Denable_namespace_tests=true`; the test requires user namespaces and the
`ip` executable, commonly packaged as iproute2.

When veth is unavailable on the host, the same test executable can run under
a matching x86-64 guest kernel and veth module. With QEMU, static BusyBox and
the host's iproute2 and util-linux tools available, run:

```sh
meson setup build-netns -Denable_namespace_tests=true -Dbuild_tests=true
meson compile -C build-netns
bash tests/run-namespace-vm.sh build-netns /path/to/vmlinuz /path/to/veth.ko.zst
```

The guest has no network device and loads veth before running both namespace
tests. The console log records the kernel version and a pass marker for each
test. QEMU uses software acceleration.

## License

Copyright © 2026 Alexei Nasra. This project is licensed under the GNU Lesser General Public License, version 3 or any later version. See [LICENSE](LICENSE) and [COPYING](COPYING).
