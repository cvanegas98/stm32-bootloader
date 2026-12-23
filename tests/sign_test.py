"""Tries to get apps past the signature check on the real board. All must be refused.
Needs the normal bootloader with one of your apps already running, and apps built
with your key.

python tests/sign_test.py COM8 build/app_a.img build/app_b.img

It also saves two copies of the slot A app for writing straight into flash with
the ST-LINK: build/own_key.bin and build/other_key.bin.
"""
import argparse
import os
import struct
import sys
import zlib

import serial
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
from pack_image import HEADER_SIZE, IMAGE_OFFSET, load_key, pack
from send_image import BEGIN, CHUNK, DATA, END, HELLO, command

SIGNATURE = slice(80, 144)      # where it is in the header


def fix_crc(header):
    """Makes a changed header look undamaged, like an attacker would."""
    return header[:-4] + struct.pack("<I", zlib.crc32(header[:-4]))


def refused(port, header, image):
    """Tries a whole update. Returns why the board said no, or None if it didn't."""
    try:
        command(port, BEGIN, header, timeout=10)
        for i in range(0, len(image), CHUNK):
            command(port, DATA, struct.pack("<I", i) + image[i:i + CHUNK])
        command(port, END, timeout=10)
    except RuntimeError as e:
        return str(e)
    return None


def save_for_programmer(files):
    app = [f for f in files if struct.unpack_from("<I", f, 8)[0] == 0x08010800][0]
    image = app[HEADER_SIZE:]
    other = pack(image, 99, "a", Ed25519PrivateKey.generate())
    for name, header in (("own", app[:HEADER_SIZE]), ("other", other[:HEADER_SIZE])):
        with open(f"build/{name}_key.bin", "wb") as f:
            f.write(header.ljust(IMAGE_OFFSET, b"\xFF") + image)


def run(port, files):
    print("press reset on the board...", flush=True)
    version, slot = struct.unpack("<II", command(port, HELLO, timeout=0.1, tries=150))
    print(f"bootloader version {version}, free slot at {slot:#010x}")
    good = [f for f in files
            if struct.unpack_from("<I", f, 8)[0] == slot + IMAGE_OFFSET][0]
    header, image = good[:HEADER_SIZE], good[HEADER_SIZE:]
    name = "a" if slot == 0x08010000 else "b"

    other = pack(image, 99, name, Ed25519PrivateKey.generate())[:HEADER_SIZE]
    unsigned = bytearray(header)
    unsigned[SIGNATURE] = bytes(64)
    newer = bytearray(header)
    newer[4] ^= 1                           # different version number
    old = pack(image, 0, name, load_key())[:HEADER_SIZE]     # really signed, version 0
    changed = bytearray(image)
    changed[100] ^= 1

    key, content = "not signed with the right key", "image does not match its header"
    tests = [("signed with another key", other, image, key),
             ("no signature", fix_crc(bytes(unsigned)), image, key),
             ("version number changed", fix_crc(bytes(newer)), image, key),
             ("signed, but an old version", old, image, "older than the app on the board"),
             ("one bit of the app changed", header, bytes(changed), content)]
    failed = 0
    for what, h, i, expected in tests:
        why = refused(port, h, i)
        ok = why is not None and expected in why
        failed += not ok
        print(f"{what:27} {why or 'ACCEPTED'}  {'ok' if ok else 'WRONG'}", flush=True)
    print("FAIL" if failed else "PASS: nothing got past the signature check")
    return failed == 0


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("port", help="for example COM8")
    p.add_argument("images", nargs="+", help="the apps made by make")
    a = p.parse_args()
    files = [open(name, "rb").read() for name in a.images]
    save_for_programmer(files)
    with serial.Serial(a.port, 115200) as port:
        sys.exit(0 if run(port, files) else 1)
