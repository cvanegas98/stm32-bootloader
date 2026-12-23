"""Makes your signing key and puts the public half in the bootloader.

python tools/make_key.py
The private key goes in your home folder, not in the project, so git never sees it.
If you already have a key, that one is used.
"""
import argparse
import os

from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from cryptography.hazmat.primitives.serialization import (Encoding, NoEncryption,
                                                          PrivateFormat)

from pack_image import KEY_FILE, load_key

PUBLIC = os.path.join(os.path.dirname(__file__), "..", "bootloader", "public_key.c")


def make_key(path):
    pem = Ed25519PrivateKey.generate().private_bytes(
        Encoding.PEM, PrivateFormat.PKCS8, NoEncryption())
    # "x" refuses to replace a file, because a lost key can't be made again.
    with open(path, "xb") as f:
        f.write(pem)
    os.chmod(path, 0o600)


def write_public(key):
    raw = key.public_key().public_bytes_raw()
    rows = ["    " + ", ".join(f"0x{b:02x}" for b in raw[i:i + 8]) + ",\n"
            for i in range(0, 32, 8)]
    with open(PUBLIC, "w", newline="\n") as f:
        f.write("// Made by tools/make_key.py. This half is safe to share.\n"
                '#include "image.h"\n\n'
                "const uint8_t public_key[32] = {\n" + "".join(rows) + "};\n")


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("--key", default=KEY_FILE, help="where the private key is kept")
    a = p.parse_args()
    if os.path.exists(a.key):
        print("using the private key in", a.key)
    else:
        make_key(a.key)
        print("new private key in", a.key)
        print("keep a backup, and never share it or put it in git")
    write_public(load_key(a.key))
    print("public key written to bootloader/public_key.c")
