#!/bin/sh
# Show the modem driver its calibration data, or take it away again.
# The data is this phone's own and lives only in EFS, the partition that must
# never be written: the partition is made read-only, mounted without replaying
# its journal, one file is linked for the kernel's firmware loader, and all of
# it is gone again as soon as the modem has started.
set -eu

mnt=/run/samsung-a51-efs
link=/var/lib/firmware/samsung/a51/nv_data.bin

drop() {
	rm -f "$link"
	! mountpoint -q "$mnt" || umount "$mnt"
	[ ! -d "$mnt" ] || rmdir "$mnt"
}

case "${1-}" in
show)
	drop
	dev=$(readlink -f /dev/disk/by-partlabel/efs)
	[ -b "$dev" ]
	blockdev --setro "$dev"
	[ "$(blockdev --getro "$dev")" = 1 ]
	mkdir -m 700 "$mnt"
	mount -t ext4 -o ro,noload,nosuid,nodev,noexec "$dev" "$mnt"
	if [ ! -s "$mnt/nv_data.bin" ]; then
		drop
		echo "no calibration data in EFS" >&2
		exit 1
	fi
	ln -s "$mnt/nv_data.bin" "$link"
	;;
drop)
	drop
	;;
*)
	echo "usage: modem-nv show|drop" >&2
	exit 2
	;;
esac
