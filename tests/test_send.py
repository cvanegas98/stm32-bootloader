"""Runs send_image.py against the pretend board (Linux only)."""
import os
import random
import subprocess
import sys
import zlib

import serial

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
from pack_image import pack
from send_image import send


def run(image, damage):
    board = subprocess.Popen(["build/sim_board", str(damage)], stdout=subprocess.PIPE, text=True)
    try:
        with serial.Serial(board.stdout.readline().strip(), 115200) as port:
            send(port, pack(image, 1, "a"), wait=5)
            return board.communicate(timeout=10)[0].strip()
    finally:
        board.kill()


random.seed(1)
image = random.randbytes(20001)
for damage in (0, 2000):
    result = run(image, damage)
    assert result == f"valid {len(image)} {zlib.crc32(image):08x}", result
    print(f"ok, one damaged byte every {damage}" if damage else "ok, clean line")
