#!/bin/bash
# Build the RAM-only bring-up loader from a local kernel tree, without the
# kernel aport and U-Boot that bootchain/build.sh needs:
#
#   bootchain/bringup.sh KERNEL_TREE OUTDIR
#
# Output in OUTDIR: uniLoader (loader + Linux + device tree + init, what goes
# into a BOOT image as the kernel), ramdisk.cpio.gz (a filler for the boot
# image, init is inside the kernel), config, System.map, MANIFEST, and modules/
# when a fragment turns modules on. It flashes nothing and holds no Samsung file; bootchain/bringup-pack.sh makes the image.
#
# env: WORK (default ./build/bringup), JOBS (default nproc),
#      CCPREFIX (default "ccache " when there is a ccache),
#      FRAGMENTS (more kernel config fragments, e.g. bootchain/bringup-storage.config),
#      CHAIN=1 (U-Boot too: uniLoader starts it, and Linux after a watchdog
#      reset or with the board's key held)
set -euo pipefail
R=$(cd "$(dirname "$0")/.." && pwd)
K=$(cd "${1:?usage: bootchain/bringup.sh KERNEL_TREE OUTDIR}" && pwd)
OUT=$(mkdir -p "${2:?usage: bootchain/bringup.sh KERNEL_TREE OUTDIR}" && cd "$2" && pwd)
eval "$("$R/scripts/config" shell)"
W=$(mkdir -p "${WORK:-$R/build/bringup}" && cd "${WORK:-$R/build/bringup}" && pwd)
JOBS=${JOBS:-$(nproc)}
X=aarch64-linux-gnu-
if [ -z "${CCPREFIX+x}" ]; then
	CCPREFIX=
	if command -v ccache >/dev/null; then CCPREFIX="ccache "; fi
fi
DTB=$CFG_BOOTCHAIN_DTB
B=$W/linux
UL=$W/uniloader
mk() { make -s -C "$K" ARCH=arm64 CROSS_COMPILE=$X CC="$CCPREFIX${X}gcc" O="$B" "$@"; }

echo "== init"
mkdir -p "$W/build/initramfs" "$B"
mk headers_install INSTALL_HDR_PATH="$W/hdr/usr" >/dev/null
${X}gcc -Os -Wall -static -nostdlib -fno-stack-protector -fno-asynchronous-unwind-tables \
	-I"$R/initramfs/stub" -I"$K/tools/include/nolibc" -I"$W/hdr/usr/include" \
	-include "$K/tools/include/nolibc/nolibc.h" \
	-o "$W/build/initramfs/init" "$R/initramfs/init.c" -lgcc
sed "s|@P@|$W|g" "$R/bootchain/initramfs.list.in" > "$W/build/initramfs.list"

echo "== kernel"
sed "s|@P@|$W|g" "$R/$CFG_BOOTCHAIN_BRINGUP_CONFIG" > "$W/bringup.config"
# shellcheck disable=SC2086 # a list of files
[ -z "${FRAGMENTS:-}" ] || (cd "$R" && cat $FRAGMENTS) >> "$W/bringup.config"
mk allnoconfig >/dev/null
(cd "$K" && KCONFIG_CONFIG=$B/.config scripts/kconfig/merge_config.sh -m -O "$B" \
	"$B/.config" "$W/bringup.config" >/dev/null)
mk olddefconfig
# an option that does not stick is a missing safety net, not a detail
lost=$(grep -E '^CONFIG_[A-Z0-9_]+=' "$W/bringup.config" | grep -vxFf "$B/.config" || true)
[ -z "$lost" ] || { printf 'options lost in the kernel config:\n%s\n' "$lost" >&2; exit 1; }
mk -j"$JOBS" Image "$DTB"
rm -rf "$OUT/modules"
if grep -qx CONFIG_MODULES=y "$B/.config"; then
	mk -j"$JOBS" modules
	mkdir -p "$OUT/modules"
	while read -r o; do cp "$B/${o%.o}.ko" "$OUT/modules/"; done < "$B/modules.order"
fi

echo "== loader"
rm -rf "$UL"; cp -r "$R/bootchain/uniLoader" "$UL"
LOADER_CONFIG=${CFG_DEVICE_CODENAME}_defconfig
if [ "${CHAIN:-0}" = 1 ]; then
	LOADER_CONFIG=$CFG_BOOTCHAIN_UNILOADER_DEFCONFIG
	UB=$W/u-boot
	make -s -C "$R/bootchain/u-boot" O="$UB" CROSS_COMPILE=$X "$CFG_BOOTCHAIN_U_BOOT_DEFCONFIG"
	make -s -C "$R/bootchain/u-boot" O="$UB" CROSS_COMPILE=$X -j"$JOBS"
	cp "$UB/u-boot.bin" "$UL/blob/u-boot.bin"
	cp "$UB/u-boot.bin" "$OUT/u-boot.bin"
fi
cp "$B/arch/arm64/boot/Image" "$UL/blob/Image"
cp "$B/arch/arm64/boot/dts/$DTB" "$UL/blob/dtb"
# init is inside the Image; uniLoader wants a ramdisk file all the same
"$B/usr/gen_init_cpio" "$W/build/initramfs.list" | gzip -9n > "$UL/blob/ramdisk"
make -s -C "$UL" ARCH=aarch64 CROSS_COMPILE=$X "$LOADER_CONFIG"
make -s -C "$UL" ARCH=aarch64 CROSS_COMPILE=$X -j"$JOBS"
cp "$UL/uniLoader" "$OUT/uniLoader"
cp "$UL/blob/ramdisk" "$OUT/ramdisk.cpio.gz"
cp "$B/.config" "$OUT/config"
cp "$B/System.map" "$OUT/System.map"
{
	echo "linux: $(git -C "$K" describe --tags --always --dirty 2>/dev/null || echo unknown)"
	echo "repo: $(git -C "$R" describe --always --dirty 2>/dev/null || echo unknown)"
	(cd "$OUT" && sha256sum uniLoader ramdisk.cpio.gz config System.map)
} > "$OUT/MANIFEST"
cat "$OUT/MANIFEST"
