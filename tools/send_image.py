"""Sends a new app to the bootloader over the serial port.

python tools/send_image.py COM5 build/app_a.img build/app_b.img
The bootloader says which slot is free, and the image built for that slot is sent.
Then press the black reset button on the board.
"""
import argparse
import struct
import time
import zlib

import serial   # pip install pyserial

from pack_image import HEADER_SIZE, IMAGE_OFFSET

HELLO, BEGIN, DATA, END, BOOT = 1, 2, 3, 4, 5
ACK, NAK = 0x10, 0x11
ERRORS = {1: "damaged packet", 2: "bad header or wrong slot", 3: "out of order",
          4: "flash error", 5: "image does not match its header", 6: "unknown command",
          7: "not signed with the right key",
          8: "older than the app on the board"}
CHUNK = 256


def build(kind, data=b""):
    body = struct.pack("<BH", kind, len(data)) + data
    return b"\xA5" + body + struct.pack("<I", zlib.crc32(body))


def read_reply(port):
    """Returns (type, data), or None if nothing good arrived in time."""
    while True:
        start = port.read(1)
        if not start:
            return None
        if start == b"\xA5":
            break
    head = port.read(3)
    if len(head) < 3:
        return None
    kind, length = struct.unpack("<BH", head)
    if length > 260:
        return None
    rest = port.read(length + 4)
    if len(rest) < length + 4:
        return None
    data, crc = rest[:length], struct.unpack("<I", rest[length:])[0]
    return (kind, data) if crc == zlib.crc32(head + data) else None


def command(port, kind, data=b"", timeout=0.5, tries=5):
    """Sends one packet and waits for the ACK. Tries again if it gets lost."""
    port.timeout = timeout
    for _ in range(tries):
        port.reset_input_buffer()
        port.write(build(kind, data))
        reply = read_reply(port)
        if reply is None:
            continue
        if reply[0] == ACK:
            return reply[1]
        if reply[0] == NAK and reply[1] and reply[1][0] != 1:
            raise RuntimeError("board said no: " + ERRORS.get(reply[1][0], "?"))
    raise TimeoutError("no answer from the board")


def pick(images, slot):
    """Returns the header and content of the image that was built for this slot."""
    for i in images:
        if struct.unpack_from("<I", i, 8)[0] == slot + IMAGE_OFFSET:
            return i[:HEADER_SIZE], i[HEADER_SIZE:]
    raise ValueError("none of these images were built for that slot")


def send(port, images, wait=15):
    print("waiting for the bootloader, press reset on the board...", flush=True)
    info = command(port, HELLO, timeout=0.1, tries=int(wait / 0.1))
    version, slot = struct.unpack("<II", info)
    print(f"bootloader version {version}, free slot at {slot:#010x}", flush=True)

    header, image = pick(images, slot)

    start = time.time()
    command(port, BEGIN, header, timeout=10)    # signature check and erase
    for offset in range(0, len(image), CHUNK):
        command(port, DATA, struct.pack("<I", offset) + image[offset:offset + CHUNK])
        print(f"\r{min(offset + CHUNK, len(image))} / {len(image)} bytes", end="", flush=True)
    command(port, END, timeout=10)
    print(f"\ndone in {time.time() - start:.1f} s")
    try:
        command(port, BOOT, tries=1)
    except TimeoutError:
        pass    # it can restart before we hear the answer, that's fine


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("port", help="for example COM5")
    p.add_argument("images", nargs="+", help="files made by pack_image.py")
    a = p.parse_args()
    images = [open(name, "rb").read() for name in a.images]
    with serial.Serial(a.port, 115200) as port:
        send(port, images)
