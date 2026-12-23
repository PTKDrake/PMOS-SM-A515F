"""Firmware files built into a stock arm64 kernel (CONFIG_EXTRA_FIRMWARE).

    builtinfw.py KERNEL OUT NAME...

Writes OUT/NAME for each NAME; exits 1 if one is not there. KERNEL is the
kernel of a stock boot.img, plain or gzip.

The kernel keeps a table of {name, data, size}. In a relocatable kernel the
two pointers are zero in the file and stand in the relocation table instead,
as {address of the pointer, R_AARCH64_RELATIVE, what it points to}. The load
address follows from the name: it is what the pointer has more than the
name's place in the file. The right one is a multiple of 2 MiB plus the text
offset in the kernel's header.
"""
import os
import struct
import sys
import zlib

RELATIVE = struct.pack("<Q", 0x403)
MAX_SIZE = 8 << 20


def relocations(k):
    rel = {}
    i = k.find(RELATIVE)
    while i != -1:
        if i >= 8 and i % 8 == 0 and i + 16 <= len(k):
            where, _, target = struct.unpack_from("<QQQ", k, i - 8)
            if where >> 48 == 0xffff and target >> 48 == 0xffff:
                rel[where] = target
        i = k.find(RELATIVE, i + 1)
    return rel


def find(k, rel, name):
    text_offset = struct.unpack_from("<Q", k, 8)[0]
    s = b"\0" + name.encode() + b"\0"
    at = k.find(s)
    while at != -1:
        off = at + 1
        for where, target in rel.items():
            base = target - off
            slot = where - base
            if (base - text_offset) & 0x1fffff or not 0 <= slot <= len(k) - 24 or where + 8 not in rel:
                continue
            data = rel[where + 8] - base
            size = struct.unpack_from("<Q", k, slot + 16)[0]
            if 0 < size <= MAX_SIZE and 0 <= data <= len(k) - size:
                return k[data:data + size]
        at = k.find(s, at + 1)
    return None


def main():
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    with open(sys.argv[1], "rb") as f:
        k = f.read()
    if k[:2] == b"\x1f\x8b":
        k = zlib.decompressobj(31).decompress(k)
    rel = relocations(k)
    missing = 0
    for name in sys.argv[3:]:
        if name.startswith("/") or ".." in name.split("/"):
            sys.exit("bad name: " + name)
        blob = find(k, rel, name)
        if blob is None:
            print("not in this kernel:", name)
            missing = 1
            continue
        path = os.path.join(sys.argv[2], name)
        os.makedirs(os.path.dirname(path) or ".", exist_ok=True)
        with open(path, "wb") as f:
            f.write(blob)
        print(name, len(blob))
    return missing


if __name__ == "__main__":
    sys.exit(main())
