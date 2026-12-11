"""Commission an HCP2 three-node installation, or an existing HCP1 bench pair."""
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
ROLES = ("controller", "display", "debug")


def derive(prk, info, length):
    return hmac.digest(prk, info + b"\x01", "sha256")[:length]


def station_mac(value):
    mac = bytes.fromhex(value.replace(":", ""))
    if len(mac) != 6 or mac[0] & 1 or not any(mac):
        raise ValueError("expected a nonzero unicast station MAC")
    return mac


def topology_blobs(macs):
    if len(macs) != 3 or len(set(macs)) != 3:
        raise ValueError("expected three distinct station MACs")
    for addr in macs:
        station_mac(addr.hex())
    # Each installation gets one hardware PMK. LMK + HMAC secrets are independent per edge.
    pmk = os.urandom(16)
    edges = {(i, j): os.urandom(48) for i in range(3) for j in range(i + 1, 3)}
    blobs = {}
    for i, name in enumerate(ROLES):
        header = b"HCP2" + bytes([i + 1]) + macs[i] + pmk
        peers = [bytes([j + 1]) + macs[j] + edges[tuple(sorted((i, j)))]
                 for j in range(3) if j != i]
        blobs[name] = header + b"".join(peers)
    return blobs


def bench_blobs(sender, viewer):
    if sender == viewer:
        raise ValueError("expected two distinct station MACs")
    root, installation, salt = os.urandom(32), os.urandom(16), os.urandom(32)
    endpoints = sorted(mac.rjust(8, b"\0") + mac for mac in (sender, viewer))
    binding = installation + b"".join(endpoints) + bytes([1, 3, 1, 2]) + struct.pack("<HII", 0, 3, 1)
    prk = hmac.digest(salt, root, "sha256")
    lmk = derive(prk, b"canview/esp-now/lmk/v1" + binding, 16)
    pmk = derive(prk, b"hexcan/bench/pair-pmk/v1" + binding, 16)
    auth = derive(prk, b"hexcan/bench/data-auth/v1" + binding, 32)
    return {name: b"HCP1" + local + remote + pmk + lmk + auth
            for name, local, remote in (("sender", sender, viewer), ("viewer", viewer, sender))}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    for name in (*ROLES, "sender", "viewer"):
        parser.add_argument(f"--{name}-mac", type=station_mac)
    args = parser.parse_args()
    macs = [getattr(args, f"{role}_mac") for role in ROLES]
    try:
        if any(macs):
            if not all(macs) or args.sender_mac or args.viewer_mac:
                parser.error("supply all three HCP2 roles separately from HCP1 bench options")
            blobs = topology_blobs(macs)
        else:
            blobs = bench_blobs(args.sender_mac or SENDER, args.viewer_mac or VIEWER)
    except ValueError as error:
        parser.error(str(error))
    directory = args.directory.resolve()
    if Path(__file__).resolve().parents[2] in (directory, *directory.parents):
        parser.error("choose a private directory outside the checkout")
    directory.mkdir(mode=0o700, parents=False, exist_ok=False)
    for name, blob in blobs.items():
        with tempfile.TemporaryDirectory(dir=directory) as tmp:
            csv = Path(tmp) / "input.csv"
            csv.write_text("key,type,encoding,value\npair,namespace,,\nbinding,data,hex2bin,"
                           + blob.hex() + "\n", encoding="ascii")
            out = directory / (name + ".bin")
            subprocess.run([sys.executable, "-m", "esp_idf_nvs_partition_gen", "generate",
                            str(csv), str(out), "0x6000"], check=True)
            out.chmod(0o600)
            local = blob[5:11] if blob.startswith(b"HCP2") else blob[4:10]
            print(name, local.hex(":"), hashlib.sha256(out.read_bytes()).hexdigest())


if __name__ == "__main__":
    main()
