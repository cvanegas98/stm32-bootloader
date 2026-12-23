"""Puts the 32-byte header in front of an app .bin file.

python tools/pack_image.py build/app_a.bin build/app_a.img --version 1 --slot a
"""
import argparse
import struct
import zlib

MAGIC = 0x544F4F42
IMAGE_OFFSET = 0x800
IMAGE_MAX = 0x70000 - IMAGE_OFFSET
SLOTS = {"a": 0x08010000, "b": 0x08090000}


def pack(image, version, slot):
    if not 0 < len(image) <= IMAGE_MAX:
        raise ValueError(f"image is {len(image)} bytes, max is {IMAGE_MAX}")
    header = struct.pack("<7I", MAGIC, version, SLOTS[slot] + IMAGE_OFFSET,
                         len(image), zlib.crc32(image), 0, 0)
    return header + struct.pack("<I", zlib.crc32(header)) + image


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("bin")
    p.add_argument("out")
    p.add_argument("--version", type=int, required=True)
    p.add_argument("--slot", choices=SLOTS, default="a")
    p.add_argument("--pad", type=int, default=0,
                   help="add filler up to this many bytes, to test a slow update")
    a = p.parse_args()
    with open(a.bin, "rb") as f:
        data = pack(f.read().ljust(a.pad, b"\x55"), a.version, a.slot)
    with open(a.out, "wb") as f:
        f.write(data)
    print(f"{a.out}: {len(data) - 32} byte image, version {a.version}, slot {a.slot}")
