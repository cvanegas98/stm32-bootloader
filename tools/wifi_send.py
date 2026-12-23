"""Sends a new app to the Nucleo over Wi-Fi, through the ESP32.

python tools/wifi_send.py 192.168.1.50 build/app_a.img build/app_b.img
Use the address that the ESP32 prints. Without any images it only checks that
the ESP32 and the Nucleo answer.
"""
import argparse
import socket
import struct
import sys
import threading
import time

from send_image import CHUNK, ERRORS, pick

PORT = 3333
PROBLEMS = {"no nucleo": "the Nucleo didn't answer the ESP32, check the wires",
            "wifi stopped": "the ESP32 stopped getting data",
            "silent": "the app was sent, but it didn't print anything",
            "error -1": "the Nucleo stopped answering"}


def send(address, images):
    """Returns True if it all worked."""
    with socket.create_connection((address, PORT), timeout=10) as s:
        s.settimeout(70)        # rolling back takes a while
        lines = s.makefile("r", encoding="ascii", newline="\n")
        print("ESP32 answered")

        def next_line():
            line = lines.readline().strip()
            if not line:
                raise ConnectionError("the ESP32 disconnected")
            return line

        line = next_line()
        if not line.startswith("slot"):
            print(PROBLEMS.get(line, line))
            return False
        slot, version = map(int, line.split()[1:])
        print(f"bootloader version {version}, free slot at {slot:#010x}", flush=True)

        # Each piece is sent as its length and then the data. 0 means the end.
        pieces, size = [], 0
        if images:
            header, image = pick(images, slot)
            size = len(image)
            pieces = [header] + [image[i:i + CHUNK] for i in range(0, size, CHUNK)]
        start = time.time()

        def feed():
            try:
                for piece in pieces + [b""]:
                    s.sendall(struct.pack("<H", len(piece)) + piece)
            except OSError:
                pass            # it stopped early, the reason is in the lines below

        # In the background, so we can show the ESP32's messages meanwhile.
        threading.Thread(target=feed, daemon=True).start()

        while True:
            line = next_line()
            if line.startswith("sent"):
                print(f"\r{line[5:]} / {size} bytes", end="", flush=True)
            elif line == "accepted":
                print(f"\nsignature ok, done in {time.time() - start:.1f} s", flush=True)
            elif line.startswith("app "):
                print("  the Nucleo says:", line[4:], flush=True)
            elif line == "only checking":
                print("everything answers")
                return True
            elif line == "confirmed":
                print("the new app works")
                return True
            elif line == "rolled back":
                print("the new app never confirmed, so the old one is back")
                return False
            else:
                if line.startswith("error ") and line not in PROBLEMS:
                    line = "Nucleo said no: " + ERRORS.get(int(line[6:]), "?")
                print("\n" + PROBLEMS.get(line, line))
                return False


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("address", help="for example 192.168.1.50")
    p.add_argument("images", nargs="*", help="files made by pack_image.py")
    a = p.parse_args()
    images = [open(name, "rb").read() for name in a.images]
    try:
        sys.exit(0 if send(a.address, images) else 1)
    except OSError as e:
        sys.exit(f"could not talk to the ESP32 at {a.address}: {e}")
