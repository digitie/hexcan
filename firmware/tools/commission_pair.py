"""Generate an offline, USB-provisioned read-only bench pair in a new private directory."""
import argparse
import hashlib
import hmac
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

SENDER = bytes.fromhex("d40592b7547c")
VIEWER = bytes.fromhex("d40592b6b4f0")


def derive(prk, info, length):
    return hmac.digest(prk, info + b"\x01", "sha256")[:length]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()
    directory = args.directory.resolve()
    if Path(__file__).resolve().parents[2] in (directory, *directory.parents):
        parser.error("choose a private directory outside the checkout")
    directory.mkdir(mode=0o700, parents=False, exist_ok=False)
    root = os.urandom(32)
    installation = os.urandom(16)
    salt = os.urandom(32)
    endpoints = sorted(mac.rjust(8, b"\0") + mac for mac in (SENDER, VIEWER))
    binding = installation + b"".join(endpoints) + bytes([1, 3, 1, 2]) + struct.pack("<HII", 0, 3, 1)
    prk = hmac.digest(salt, root, "sha256")
    lmk = derive(prk, b"canview/esp-now/lmk/v1" + binding, 16)
    pmk = derive(prk, b"hexcan/bench/pair-pmk/v1" + binding, 16)
    auth = derive(prk, b"hexcan/bench/data-auth/v1" + binding, 32)
    for name, local, peer in (("sender", SENDER, VIEWER), ("viewer", VIEWER, SENDER)):
        # Only these two bound endpoints get the derived keys. The root is discarded.
        blob = b"HCP1" + local + peer + pmk + lmk + auth
        with tempfile.TemporaryDirectory(dir=directory) as temp:
            csv = Path(temp) / "input.csv"
            csv.write_text("key,type,encoding,value\npair,namespace,,\nbinding,data,hex2bin,"
                           + blob.hex() + "\n", encoding="ascii")
            out = directory / (name + ".bin")
            subprocess.run([sys.executable, "-m", "esp_idf_nvs_partition_gen", "generate",
                            str(csv), str(out), "0x6000"], check=True)
            out.chmod(0o600)
            print(name, local.hex(":"), hashlib.sha256(out.read_bytes()).hexdigest())


if __name__ == "__main__":
    main()
