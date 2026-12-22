#!/bin/bash
# Pack the output of bootchain/bringup.sh into a BOOT image, on the owner's PC:
#
#   bootchain/bringup-pack.sh BRINGUP_DIR STOCK_BOOT_IMG OUT_IMG
#
# Same layout as scripts/installer/lib/bootimg.sh: header values and the DTB
# section come from the stock image unchanged, because S-Boot applies its
# overlay to that DTB and stops when it cannot; ours is inside uniLoader.
# The result holds Samsung's DTB: never publish it. Flashes nothing.
#
# env: WORK (default ./build/bringup) keeps the local AVB key;
#      MKBOOTIMG, AVBTOOL (default: from PATH)
set -euo pipefail
R=$(cd "$(dirname "$0")/.." && pwd)
usage="usage: bootchain/bringup-pack.sh BRINGUP_DIR STOCK_BOOT_IMG OUT_IMG"
IN=${1:?$usage} STOCK=${2:?$usage} OUT=${3:?$usage}
WORK=${WORK:-$R/build/bringup}
MKBOOTIMG=${MKBOOTIMG:-mkbootimg} AVBTOOL=${AVBTOOL:-avbtool}
eval "$("$R/scripts/config" shell)"
SIZE=$CFG_INSTALLER_BOOT_PARTITION_BYTES
bootimg() { python3 -I "$R/scripts/installer/py/bootimg.py" "$@"; }
die() { echo "bringup-pack: $*" >&2; exit 1; }

(cd "$IN" && sha256sum --quiet -c <(grep -E '^[0-9a-f]{64}  ' MANIFEST)) || die "$IN does not match its MANIFEST"
[ "$(stat -c %s "$STOCK")" -le "$SIZE" ] || die "$STOCK is larger than $CFG_INSTALLER_BOOT_PARTITION"
w=$(mktemp -d); trap 'rm -rf "$w"' EXIT
eval "$(bootimg info "$STOCK" | grep -E '^BI_[A-Z_]+=')"
[ "$BI_HEADER_VERSION" = 2 ] || die "$STOCK has header v$BI_HEADER_VERSION, expected 2"
[ "$BI_DTBO_SIZE" = 0 ] || die "$STOCK has a recovery_dtbo, expected none"
bootimg extract "$STOCK" dtb "$w/dtb"
[ "$(head -c 4 "$w/dtb" | od -An -tx1 | tr -d ' ')" = d7b7ab1e ] || die "$STOCK has no dt_table"

"$MKBOOTIMG" --header_version 2 --kernel "$IN/uniLoader" --ramdisk "$IN/ramdisk.cpio.gz" \
	--dtb "$w/dtb" --base "$BI_BASE" --kernel_offset "$BI_KERNEL_OFFSET" \
	--ramdisk_offset "$BI_RAMDISK_OFFSET" --tags_offset "$BI_TAGS_OFFSET" \
	--dtb_offset "$BI_DTB_OFFSET" --pagesize "$BI_PAGE_SIZE" --os_version "$BI_OS_VERSION" \
	--os_patch_level "$BI_OS_PATCH_LEVEL" --board "$BI_BOARD" --cmdline "" -o "$w/boot.img"
printf 'SEANDROIDENFORCE' >> "$w/boot.img"
key=$WORK/avb-local.pem
mkdir -p "$WORK"
[ -s "$key" ] || (umask 077; openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:4096 -out "$key" 2>/dev/null)
"$AVBTOOL" add_hash_footer --image "$w/boot.img" --partition_name boot --partition_size "$SIZE" \
	--algorithm SHA256_RSA4096 --key "$key" --rollback_index 0

# read it back: what S-Boot will see is what went in
bootimg extract "$w/boot.img" dtb "$w/dtb2"
bootimg extract "$w/boot.img" kernel "$w/kernel2"
cmp "$w/dtb" "$w/dtb2" && cmp "$IN/uniLoader" "$w/kernel2" || die "the packed image differs from its parts"
[ "$(stat -c %s "$w/boot.img")" = "$SIZE" ] || die "the packed image is not $SIZE bytes"
mkdir -p "$(dirname "$OUT")"
mv -f "$w/boot.img" "$OUT"
sha256sum "$OUT"
