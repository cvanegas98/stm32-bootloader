"""Signs an app .bin file and puts the header in front of it.

python tools/pack_image.py build/app_a.bin build/app_a.img --version 1 --slot a
"""
import argparse
import hashlib
import os
import struct
import sys
import zlib

from cryptography.hazmat.primitives.serialization import load_pem_private_key

MAGIC = 0x544F4F42
HEADER_SIZE = 148       # same layout as common/image.h
IMAGE_OFFSET = 0x800
IMAGE_MAX = 0x70000 - IMAGE_OFFSET
SLOTS = {"a": 0x08010000, "b": 0x08090000}
KEY_FILE = os.path.join(os.path.expanduser("~"), "stm32-signing-key.pem")


def load_key(path=KEY_FILE):
    with open(path, "rb") as f:
        return load_pem_private_key(f.read(), password=None)


def pack(image, version, slot, key):
    if not 0 < len(image) <= IMAGE_MAX:
        raise ValueError(f"image is {len(image)} bytes, max is {IMAGE_MAX}")
    header = struct.pack("<4I", MAGIC, version, SLOTS[slot] + IMAGE_OFFSET, len(image))
    header += hashlib.sha512(image).digest()
    header += key.sign(header)
    return header + struct.pack("<I", zlib.crc32(header)) + image


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("bin")
    p.add_argument("out")
    p.add_argument("--version", type=int, required=True)
    p.add_argument("--slot", choices=SLOTS, default="a")
    p.add_argument("--key", default=KEY_FILE, help="private key made by make_key.py")
    p.add_argument("--pad", type=int, default=0,
                   help="add filler up to this many bytes, to test a slow update")
    a = p.parse_args()
    if not os.path.exists(a.key):
        sys.exit(f"no private key at {a.key}, run tools/make_key.py first")
    with open(a.bin, "rb") as f:
        data = pack(f.read().ljust(a.pad, b"\x55"), a.version, a.slot, load_key(a.key))
    with open(a.out, "wb") as f:
        f.write(data)
    print(f"{a.out}: {len(data) - HEADER_SIZE} byte image, version {a.version}, "
          f"slot {a.slot}, signed")
