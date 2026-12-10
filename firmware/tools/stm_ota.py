"""Generate the Controller trust profile and sign a ROM-loadable G473 Add-on application."""
import argparse
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import uuid

from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec, utils

FW = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(FW / "third_party/canview/tools/ota"))
from envelope import assemble, prefix_length
from native import _mcuboot_checkout, check_native_container

BOARD = "hexcan-addon-stm32g473ce"
LAYOUT = "g473-512k-rom-v1"
IDENTITY = (1, BOARD, LAYOUT, 1, 1)
VECTOR = 0x08000000
DESCRIPTOR_OFFSET = 0x200
DESCRIPTOR = struct.Struct("<8s6I")
CODE_MIN = DESCRIPTOR_OFFSET + DESCRIPTOR.size
MAX_IMAGE = 122880


def write_new(path, data, mode=0o644):
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL | getattr(os, "O_BINARY", 0), mode)
    with os.fdopen(fd, "wb") as stream:
        stream.write(data)


def initialize(directory):
    directory.mkdir(mode=0o700, parents=True, exist_ok=False)
    for name in ("manifest", "native"):
        key = ec.generate_private_key(ec.SECP256R1())
        write_new(directory / f"{name}.pem", key.private_bytes(serialization.Encoding.PEM,
                  serialization.PrivateFormat.PKCS8, serialization.NoEncryption()), 0o600)


def keys_from(directory):
    keys = []
    for name in ("manifest", "native"):
        key = serialization.load_pem_private_key((directory / f"{name}.pem").read_bytes(), password=None)
        if not isinstance(key, ec.EllipticCurvePrivateKey) or not isinstance(key.curve, ec.SECP256R1):
            raise ValueError(f"{name} must be an ECDSA P-256 key")
        keys.append(key)
    if keys[0].public_key().public_numbers() == keys[1].public_key().public_numbers():
        raise ValueError("the manifest and native image must use independent signing keys")
    return keys


def profile(keys, output):
    output.mkdir(parents=True, exist_ok=True)
    defaults = ""
    for name, key in zip(("manifest", "native"), keys):
        point = key.public_key().public_bytes(serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint)
        defaults += f'CONFIG_HEXCAN_STM_{name.upper()}_ROOT="{point.hex()}"\n'
    path = output / "stm.defaults"
    if path.exists():
        if path.read_bytes() != defaults.encode("ascii"):
            raise ValueError(f"existing public profile differs: {path}")
    else:
        write_new(path, defaults.encode("ascii"))


def check_body(body, sequence):
    if not CODE_MIN + 2 <= len(body) <= MAX_IMAGE - 512 - 176 - 88:
        raise ValueError("application length outside the ROM update image profile")
    sp, reset = struct.unpack_from("<II", body)
    if sp != 0x20004000 or not reset & 1 or not VECTOR + CODE_MIN <= reset - 1 <= VECTOR + len(body) - 2:
        raise ValueError("expected G473 application vectors at 0x08000000 and the 16 KiB SRAM layout")
    expected = (b"HXG4APP2", 0x473, 2, sequence, sequence ^ 0xffffffff, VECTOR, DESCRIPTOR.size)
    if DESCRIPTOR.unpack_from(body, DESCRIPTOR_OFFSET) != expected:
        raise ValueError("embedded ROM application identity or release does not match the package")


def package(keys_dir, sequence, binary, output, mcuboot):
    if not 1 <= sequence <= 0x7fffffff:
        raise ValueError("release must be in 1..2147483647")
    if binary.stat().st_size > MAX_IMAGE:
        raise ValueError("input exceeds STM native image limit")
    body = binary.read_bytes()
    check_body(body, sequence)
    manifest_key, native_key = keys_from(keys_dir)
    tool = _mcuboot_checkout(mcuboot)
    version = f"1.0.0+{sequence}"
    metadata = struct.pack("<8sHH5IQ64s64s", b"CVIMG001", 1, 168, 1, 2, 1, 1, 0, sequence,
                           BOARD.encode("ascii"), LAYOUT.encode("ascii"))
    with tempfile.TemporaryDirectory() as scratch:
        raw = Path(scratch) / "app.bin"
        raw.write_bytes(body)
        image = Path(scratch) / "signed.bin"
        subprocess.run([sys.executable, "-B", str(tool), "sign", "-k", str(keys_dir / "native.pem"),
                        "--align", "8", "--header-size", "512", "--pad-header", "--erased-val", "0",
                        "--slot-size", "0x20000", "--version", version, "--custom-tlv", "0xA0",
                        "0x" + metadata.hex(), str(raw), str(image)], check=True, timeout=60)
        native = image.read_bytes()
    if len(native) > MAX_IMAGE:
        raise ValueError("signed native image exceeds the 120 KiB ROM update limit")
    entry = {0: 2, 1: len(native), 2: hashlib.sha256(native).digest(), 3: version, 4: sequence, 5: 2, 6: 1}
    manifest = {0: 2, 1: uuid.uuid4().bytes, 2: 1, 3: BOARD, 4: LAYOUT, 5: version, 6: 1, 7: 1,
                8: [entry], 9: {0: [1, 1], 1: [1, 1], 2: [1, 1], 3: [[1, 1]]},
                10: [1, 1, 1], 11: [1, 1, 0]}

    def sign(data):
        r, s = utils.decode_dss_signature(manifest_key.sign(data, ec.ECDSA(hashes.SHA256())))
        return r.to_bytes(32, "big") + s.to_bytes(32, "big")

    bundle = assemble(manifest, [native], sign)
    if prefix_length(bundle) > 512:
        raise ValueError("signed prefix exceeds the STM OPEN exchange")
    pem = serialization.Encoding.PEM
    form = serialization.PublicFormat.SubjectPublicKeyInfo
    check_native_container(bundle, IDENTITY, manifest_key.public_key(),
                           stm_public=native_key.public_key().public_bytes(pem, form), mcuboot_root=mcuboot)
    output.mkdir(parents=True, exist_ok=False)
    write_new(output / "addon.native.bin", native)
    write_new(output / "addon.cvota", bundle)
    print(f"{version} native={len(native)} sha256={entry[2].hex()} prefix={prefix_length(bundle)} "
          f"rom_body={len(body)} body_sha256={hashlib.sha256(body).hexdigest()}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--keys", required=True, type=Path, help="private external directory with two STM signing keys")
    methods = parser.add_subparsers(dest="command", required=True)
    methods.add_parser("init", help="create two independent signing keys in a new directory")
    cfg = methods.add_parser("profile", help="write the Controller's public verification profile")
    cfg.add_argument("output", type=Path)
    pack = methods.add_parser("package", help="wrap and sign a ROM-linked application for Controller deployment")
    pack.add_argument("--mcuboot", required=True, type=Path)
    pack.add_argument("--release", required=True, type=int)
    pack.add_argument("binary", type=Path)
    pack.add_argument("output", type=Path)
    args = parser.parse_args()
    directory = args.keys.resolve()
    if directory.is_relative_to(FW.parent):
        parser.error("keep private keys outside the checkout")
    if args.command == "init":
        initialize(directory)
    elif args.command == "profile":
        profile(keys_from(directory), args.output)
    else:
        package(directory, args.release, args.binary, args.output, args.mcuboot)


if __name__ == "__main__":
    main()
