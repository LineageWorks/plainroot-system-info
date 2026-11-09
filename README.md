# plainroot-system-info

`plainroot-system-info` is a read-only, in-process Linux system metrics library.
Its first version reports CPU utilization and memory totals from procfs. It
does not run a daemon, change host policy, or own network, audio, storage, or
power controls.

CPU utilization is computed from the difference between two aggregate
`/proc/stat` samples. Total ticks sum user, nice, system, idle, iowait, irq,
softirq, and steal; idle ticks include iowait. Usage is
`100 × (delta_total - delta_idle) / delta_total`. Guest counters are not added
again because Linux includes them in user and nice. A sampler's first readable
CPU sample establishes a baseline but has no valid CPU percentage.
Memory data is available immediately when `/proc/meminfo` provides both
`MemTotal` and `MemAvailable`; availability follows the Linux `MemAvailable`
estimate.

`RESULT_OK` means at least one source was read, not that every output metric is
valid. Always check `valid_fields`; it can be zero on a readable CPU warmup
sample if memory is unavailable. `IO_ERROR` means neither procfs source could
be read. When one source is unavailable, the other source can still be
returned.

The C API is versioned and uses an opaque sampler handle. The C++ header is a
small RAII wrapper over that API. Consumers can use the Meson pkg-config
dependency `plainroot-system-info`.

The test suite uses procfs text fixtures to cover parsing, CPU warmup and
counter-reset behavior, partial source availability, and snapshot validity.

## License

Copyright © 2026 Alexei Nasra. This project is licensed under the GNU Lesser General Public License, version 3 or any later version. See [LICENSE](LICENSE) and [COPYING](COPYING).
