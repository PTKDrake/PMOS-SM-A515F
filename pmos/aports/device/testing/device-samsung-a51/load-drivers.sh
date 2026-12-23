#!/bin/sh
# load-drivers NAME MODULE...: loads the modules in this order, once per boot.
# Should one of them bring the phone down, the marker is still there at the
# next start and NAME is left out, so that the phone starts. To try again:
# rm /var/lib/samsung-a51/NAME.failed
set -eu
name=$1
shift
dir=/var/lib/samsung-a51
mkdir -p "$dir"
if [ -e "$dir/$name.loading" ]; then
	mv "$dir/$name.loading" "$dir/$name.failed"
fi
if [ -e "$dir/$name.failed" ]; then
	echo "$name: the phone went down while loading it, left out" >&2
	exit 0
fi
date > "$dir/$name.loading"
sync
for m in "$@"; do
	modprobe "$m"
done
# a late crash counts too
sleep 5
rm "$dir/$name.loading"
sync
