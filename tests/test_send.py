"""Runs send_image.py against the pretend board (Linux only)."""
import os
import random
import subprocess
import sys
from hashlib import sha512

import serial
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
from pack_image import pack
from send_image import send

KEY = Ed25519PrivateKey.from_private_bytes(b"\x01" * 32)    # same as tests/test_key.c


def run(image, damage, slot):
    args = ["build/sim_board", str(damage)] + (["b"] if slot == "b" else [])
    board = subprocess.Popen(args, stdout=subprocess.PIPE, text=True)
    try:
        with serial.Serial(board.stdout.readline().strip(), 115200) as port:
            send(port, [pack(image, 1, "a", KEY), pack(image, 1, "b", KEY)], wait=5)
            return board.communicate(timeout=10)[0].strip()
    finally:
        board.kill()


random.seed(1)
image = random.randbytes(20001)
for slot in "ab":
    for damage in (0, 2000):
        result = run(image, damage, slot)
        assert result == f"starts {slot} {len(image)} {sha512(image).hexdigest()[:4]}", result
        print(f"ok, slot {slot},", f"one damaged byte every {damage}" if damage else "clean line")
