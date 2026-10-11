# plainroot-system-info

`plainroot-system-info` is a read-only, in-process Linux system metrics library.
Its first version reports CPU utilization and memory totals from procfs. It
does not run a daemon, change host policy, or own network, audio, storage, or
power controls.

CPU utilization is computed from the difference between two `/proc/stat`
samples. A sampler's first sample therefore has no valid CPU percentage;
memory data is available immediately. Memory availability follows the Linux
`MemAvailable` estimate in `/proc/meminfo`.

The C API is versioned and uses an opaque sampler handle. The C++ header is a
small RAII wrapper over that API. Consumers can use the Meson pkg-config
dependency `plainroot-system-info`.

## License

Copyright © 2026 Alexei Nasra. This project is licensed under the GNU Lesser General Public License, version 3 or any later version. See [LICENSE](LICENSE) and [COPYING](COPYING).
