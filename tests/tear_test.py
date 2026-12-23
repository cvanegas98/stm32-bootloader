"""Leaves half-written boot records on the real board and checks that the old app
is still picked. Needs the bootloader from: make -f tests/tear.mk flash-tear

python tests/tear_test.py COM8
"""
import argparse
import os
import random
import struct
import sys
import time

import serial

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
from pack_image import HEADER_SIZE, load_key, pack
from send_image import BEGIN, BOOT, CHUNK, DATA, END, HELLO, build, command

REPORT, CONFIRM = 0x20, 0x21
APP_A, APP_B = 0x08010800, 0x08090800


def send_all_but_end(port, packed):
    command(port, HELLO)
    command(port, BEGIN, packed[:HEADER_SIZE], timeout=10)
    for i in range(HEADER_SIZE, len(packed), CHUNK):
        command(port, DATA, struct.pack("<I", i - HEADER_SIZE) + packed[i:i + CHUNK])


def report(port):
    """Returns (ECC error, app it picked, bytes in flash, bytes there should be)."""
    time.sleep(0.8)     # the bootloader picks an app 0.5 s after a reset
    data = command(port, REPORT, tries=10)
    return struct.unpack("<II", data[:8]) + (data[8:16], data[16:])


def normal_update(port, packed):
    send_all_but_end(port, packed)
    command(port, END, timeout=10)
    port.write(build(BOOT))
    return report(port)[1]


def run(port, last, step):
    counts = {"not started": 0, "half-written": 0, "ecc error": 0, "finished": 0}
    bad = 0
    image = random.Random(1).randbytes(512)
    key = load_key()

    # Start with a working app in slot A, so every new image goes to slot B. The
    # version numbers only go up, because older ones are refused.
    slot = struct.unpack("<II", command(port, HELLO))[1]
    if slot == APP_A - 0x800:
        if normal_update(port, pack(image, 8000, "a", key)) != APP_A:
            print("FAIL: could not put an app in slot A")
            return False
        command(port, CONFIRM)

    for us in range(0, last + 1, step):
        send_all_but_end(port, pack(image, 9000 + us, "b", key))
        port.write(build(END))      # resets while recording "try slot B"
        ecc, picked, found, wanted = report(port)

        if ecc:
            result = "ecc error"    # the NMI handler ran
        elif found == wanted:
            result = "finished"
        elif found == b"\xFF" * 8:
            result = "not started"
        else:
            result = "half-written"
        counts[result] += 1

        # The new app may only be picked if its record is complete.
        ok = picked == (APP_B if result == "finished" else APP_A)
        bad += not ok
        name = {APP_A: "old app", APP_B: "new app"}.get(picked, "NO APP")
        print(f"reset after {us:3} us: {result:12} picked {name}  {'ok' if ok else 'WRONG'}",
              flush=True)

    # After all that damage, a normal update has to work.
    recovered = normal_update(port, pack(image, 10000, "b", key)) == APP_B

    print()
    print(", ".join(f"{name}: {n}" for name, n in counts.items()))
    print("normal update afterwards:", "ok" if recovered else "FAILED")
    if bad or not recovered:
        print("FAIL")
    elif counts["ecc error"] == 0:
        print("NOT PROVEN: no reset caused an ECC error, so the NMI handler never ran")
    else:
        print("PASS: the NMI handler ran and the right app was picked every time")
    return bad == 0 and recovered and counts["ecc error"] > 0


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("port", help="for example COM8")
    p.add_argument("--last", type=int, default=60, help="longest time, in microseconds")
    p.add_argument("--step", type=int, default=1, help="microseconds between tries")
    a = p.parse_args()
    with serial.Serial(a.port, 115200) as port:
        sys.exit(0 if run(port, a.last, a.step) else 1)
