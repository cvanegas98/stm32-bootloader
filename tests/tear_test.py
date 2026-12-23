"""Leaves half-written flash on the real board and checks that it recovers.
Needs the bootloader from: make -f tests/tear.mk flash-tear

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
from pack_image import pack
from send_image import BEGIN, BOOT, CHUNK, DATA, END, HELLO, build, command

REPORT = 0x20


def send_all_but_end(port, packed):
    command(port, HELLO)
    command(port, BEGIN, packed[:32], timeout=10)
    for i in range(32, len(packed), CHUNK):
        command(port, DATA, struct.pack("<I", i - 32) + packed[i:i + CHUNK])


def report(port):
    """Returns (saw damage, would start the image, last 8 header bytes)."""
    time.sleep(0.8)     # the bootloader checks the image 0.5 s after a reset
    data = command(port, REPORT, tries=10)
    return struct.unpack("<II", data[:8]) + (data[8:],)


def run(port, step):
    counts = {"not started": 0, "half-written": 0, "ecc error": 0, "finished": 0}
    bad = 0
    image = random.Random(1).randbytes(512)

    for us in range(0, 121, step):
        packed = pack(image, 9000 + us, "a")
        send_all_but_end(port, packed)
        port.write(build(END))          # the board resets during this one
        damage, start, last = report(port)

        if damage:
            result = "ecc error"        # the NMI handler ran
        elif last == packed[24:32]:
            result = "finished"
        elif last == b"\xFF" * 8:
            result = "not started"
        else:
            result = "half-written"
        counts[result] += 1

        # Only a header that was written completely may be accepted.
        ok = start == (result == "finished")
        bad += not ok
        print(f"reset after {us:3} us: {result:12} "
              f"{'would start' if start else 'refused':11} {'ok' if ok else 'WRONG'}", flush=True)

    # After all that damage, a normal update has to work.
    send_all_but_end(port, pack(image, 1, "a"))
    command(port, END, timeout=3)
    port.write(build(BOOT))
    damage, start, _ = report(port)
    recovered = start == 1 and damage == 0

    print()
    print(", ".join(f"{name}: {n}" for name, n in counts.items()))
    print("normal update afterwards:", "ok" if recovered else "FAILED")
    if counts["ecc error"] == 0:
        print("NOT PROVEN: no reset caused an ECC error, so the NMI handler never ran")
    elif bad == 0 and recovered:
        print("PASS: the NMI handler ran and every damaged header was refused")
    if bad or not recovered:
        print("FAIL")
    return bad == 0 and recovered and counts["ecc error"] > 0


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("port", help="for example COM8")
    p.add_argument("--step", type=int, default=3, help="microseconds between tries")
    a = p.parse_args()
    with serial.Serial(a.port, 115200) as port:
        sys.exit(0 if run(port, a.step) else 1)
