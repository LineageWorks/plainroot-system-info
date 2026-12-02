#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 3 ]]; then
  printf 'Usage: %s MESON_BUILD_DIR KERNEL_IMAGE VETH_MODULE\n' "${0##*/}" >&2
  exit 2
fi

test_executable="$(realpath "$1/plainroot-system-info-network-namespace-test")"
kernel_image="$(realpath "$2")"
veth_module="$(realpath "$3")"
busybox_tool="$(command -v busybox)"
qemu_tool="$(command -v qemu-system-x86_64)"
if [[ ! -x "$test_executable" || ! -r "$kernel_image" || ! -r "$veth_module" ]]; then
  printf 'Build the namespace test and supply a matching kernel and veth module.\n' >&2
  exit 2
fi

work_dir="$(mktemp -d "${TMPDIR:-/tmp}/plainroot-system-info-vm.XXXXXXXX")"
rootfs="$work_dir/rootfs"
printf 'Guest image and console log are in %s\n' "$work_dir"
mkdir -p "$rootfs"/{bin,dev,proc,sys,tmp,usr/sbin}
install "$busybox_tool" "$rootfs/bin/busybox"
ln -s busybox "$rootfs/bin/sh"

for executable in "$test_executable" "$(command -v unshare)" "$(command -v ip)"; do
  install -D "$executable" "$rootfs/usr/bin/${executable##*/}"
  dependencies="$(ldd "$executable")"
  if [[ "$dependencies" == *'not found'* ]]; then
    printf '%s\n' "$dependencies" >&2
    exit 1
  fi
  while IFS= read -r library; do
    install -D "$library" "$rootfs/usr/lib/${library##*/}"
    if [[ "$library" == */ld-linux-* ]]; then
      install -D "$library" "$rootfs$library"
    fi
  done < <(awk '$2 == "=>" && $3 ~ /^\// {print $3} $1 ~ /^\// {print $1}' <<<"$dependencies")
done
# Meson can resolve the iproute2 executable from either bin or sbin on the host.
ln -s ../bin/ip "$rootfs/usr/sbin/ip"
mkdir -p "$rootfs/sbin"
ln -s ../usr/bin/ip "$rootfs/sbin/ip"
ln -s ../usr/bin/ip "$rootfs/bin/ip"
case "$veth_module" in
  *.ko.zst) zstd -qdc "$veth_module" > "$rootfs/veth.ko" ;;
  *.ko) install -m 0644 "$veth_module" "$rootfs/veth.ko" ;;
  *) printf 'Expected a .ko or .ko.zst veth module.\n' >&2; exit 2 ;;
esac

cat > "$rootfs/init" <<'GUEST'
#!/bin/sh
set -eu
/bin/busybox --install -s /bin
mount -t devtmpfs devtmpfs /dev
mount -t proc proc /proc
trap 'poweroff -f' EXIT
printf 'Guest kernel %s\n' "$(uname -r)"
insmod /veth.ko
export LD_LIBRARY_PATH=/usr/lib PLAINROOT_SYSTEM_INFO_PRIVATE_NETNS_TEST=1
/usr/bin/unshare --user --map-root-user --net -- /usr/bin/plainroot-system-info-network-namespace-test
printf 'VETH_LIFECYCLE_PASS\n'
/usr/bin/unshare --user --map-root-user --net -- /usr/bin/plainroot-system-info-network-namespace-test --worker-namespace
printf 'WORKER_NAMESPACE_PASS\n'
GUEST
chmod 0755 "$rootfs/init"
(cd "$rootfs" && find . -print0 | "$busybox_tool" cpio -0 -o -H newc) |
  gzip -1 > "$work_dir/guest.cpio.gz"

qemu_data=()
if [[ -n "${QEMU_DATA_DIR:-}" ]]; then qemu_data=(-L "$QEMU_DATA_DIR"); fi
timeout 90s "$qemu_tool" "${qemu_data[@]}" -machine microvm -accel tcg -m 512M -smp 2 \
  -kernel "$kernel_image" -initrd "$work_dir/guest.cpio.gz" \
  -append 'console=ttyS0 rdinit=/init quiet panic=3' \
  -display none -serial stdio -monitor none -nic none -no-reboot | tee "$work_dir/guest.log"
grep -q '^VETH_LIFECYCLE_PASS' "$work_dir/guest.log"
grep -q '^WORKER_NAMESPACE_PASS' "$work_dir/guest.log"
