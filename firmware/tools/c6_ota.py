"""Prepare a local C6 signing profile or assemble a signed CANView v2 package."""
import argparse
import hashlib
import io
import os
from pathlib import Path
import struct
import sys
import uuid

from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec, rsa, utils

FW = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(FW / "third_party/canview/tools/ota"))
from container import check_container
from envelope import assemble
from esptool.bin_image import ESP32C6FirmwareImage

LAYOUT = "c6-16m-ab4m-v1"
BASE = "hexcan-base-c6-h4-spi-irq"
PARK_BASE = "hexcan-base-c6-h4-park"
DEBUG = "hexcan-debug-xiao-esp32c6"
NANOC6 = "hexcan-debug-m5stack-nanoc6"
BOARDS = {"viewer": "ws-c6-tpms-viewer-v2", "mock": "ws-c6-tpms-mock-v2", "base": BASE,
          "controller": BASE, "controller-park": PARK_BASE, "display": "ws-c6-tpms-viewer-v2",
          "debug": DEBUG, "debug-nanoc6": NANOC6}


def create_secret(path, key):
    pem = key.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8,
                            serialization.NoEncryption())
    fd = os.open(path, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
    with os.fdopen(fd, "wb") as output:
        output.write(pem)


def init(directory):
    directory.mkdir(mode=0o700, parents=True, exist_ok=False)
    create_secret(directory / "manifest.pem", ec.generate_private_key(ec.SECP256R1()))
    create_secret(directory / "app.pem", rsa.generate_private_key(public_exponent=65537, key_size=3072))


def release_profile(directory, key, sequence):
    if not 1 <= sequence <= 2147483647:
        raise ValueError("sequence must fit the HexCAN Kconfig range 1..2147483647")
    root = key.public_key().public_bytes(serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint)
    config = directory / f"release-{sequence}.defaults"
    content = f"""CONFIG_SECURE_SIGNED_APPS_NO_SECURE_BOOT=y
CONFIG_SECURE_SIGNED_APPS_RSA_SCHEME=y
CONFIG_SECURE_BOOT_BUILD_SIGNED_BINARIES=y
CONFIG_SECURE_BOOT_SIGNING_KEY="{(directory / 'app.pem').as_posix()}"
CONFIG_HEXCAN_OTA_ROOT="{root.hex()}"
CONFIG_HEXCAN_OTA_SEQUENCE={sequence}
CONFIG_APP_PROJECT_VER_FROM_CONFIG=y
CONFIG_APP_PROJECT_VER="hex-{sequence}"
"""
    if config.exists() and config.read_text(encoding="utf-8") != content:
        raise ValueError(f"existing profile differs: {config}")
    config.write_text(content, encoding="utf-8")
    print(config)


def package(directory, key, board, binary, output):
    from espsecure import verify_signature_v2
    data = binary.read_bytes()
    slot_size = 0x120000 if board in (BASE, PARK_BASE, DEBUG, NANOC6) else 4 * 1024 * 1024
    expected_layout = "c6-4m-service-v1" if board in (BASE, PARK_BASE, DEBUG, NANOC6) else LAYOUT
    if not 8192 <= len(data) <= slot_size or len(data) % 4096:
        raise ValueError("expected a signed C6 image under 4 MiB")
    native_key = serialization.load_pem_private_key((directory / "app.pem").read_bytes(), password=None)
    public = native_key.public_key().public_bytes(serialization.Encoding.PEM,
                                                  serialization.PublicFormat.SubjectPublicKeyInfo)
    verify_signature_v2(hsm=False, hsm_config=None, keyfile=io.BytesIO(public), datafile=io.BytesIO(data))
    if struct.unpack_from("<H", data, 12)[0] != ESP32C6FirmwareImage.ROM_LOADER.IMAGE_CHIP_ID:
        raise ValueError("image chip differs")
    image = ESP32C6FirmwareImage(io.BytesIO(data))
    if image.checksum != image.calculate_checksum() or not image.append_digest or image.stored_digest != image.calc_digest:
        raise ValueError("invalid ESP image digest")
    first = image.segments[0].data
    if len(first) < 424 or struct.unpack_from("<I", first)[0] != 0xabcd5432:
        raise ValueError("missing ESP app descriptor")
    magic, fmt, size, role, target, epoch, abi, reserved, seq, dev, layout = struct.unpack_from(
        "<8sHHIIIIIQ64s64s", first, 256)
    if ((magic, fmt, size, role, target, epoch, abi, reserved) != (b"CVIMG001", 1, 168, 2, 3, 1, 1, 0)
            or dev != board.encode().ljust(64, b"\0") or layout != expected_layout.encode().ljust(64, b"\0")
            or not 1 <= seq <= 2147483647):
        raise ValueError("signed image metadata differs from selected board profile")
    version = f"hex-{seq}"
    if first[16:48] != version.encode().ljust(32, b"\0"):
        raise ValueError("app version differs from profile")
    entry = {0: target, 1: len(data), 2: hashlib.sha256(data).digest(), 3: version, 4: seq, 5: 1, 6: abi}
    manifest = {0: 2, 1: uuid.uuid4().bytes, 2: role, 3: board, 4: expected_layout, 5: version, 6: epoch,
                7: 1, 8: [entry], 9: {0: [1, 1], 1: [0, 0], 2: [1, 1], 3: []},
                10: [1, 1, 1], 11: [1, 0, 0]}

    def sign(message):
        der = key.sign(message, ec.ECDSA(hashes.SHA256()))
        r, s = utils.decode_dss_signature(der)
        return r.to_bytes(32, "big") + s.to_bytes(32, "big")

    packed = assemble(manifest, [data], sign)
    check_container(packed, (role, board, expected_layout, epoch, 1), key.public_key())
    with output.open("xb") as stream:
        stream.write(packed)
    print(f"{board} sequence={seq} bytes={len(packed)} sha256={hashlib.sha256(packed).hexdigest()}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--keys", type=Path, required=True, help="external, operator-private directory")
    parser.add_argument("--board", choices=BOARDS, required=True)
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("init")
    profile = commands.add_parser("profile")
    profile.add_argument("sequence", type=int)
    pack = commands.add_parser("package")
    pack.add_argument("binary", type=Path)
    pack.add_argument("output", type=Path)
    args = parser.parse_args()
    directory = (args.keys / {"controller": "base", "display": "viewer"}.get(args.board, args.board)).resolve()
    if directory.is_relative_to(FW.parent):
        parser.error("store release keys outside the source checkout")
    if args.command == "init":
        init(directory)
        return
    key = serialization.load_pem_private_key((directory / "manifest.pem").read_bytes(), password=None)
    if not isinstance(key, ec.EllipticCurvePrivateKey) or not isinstance(key.curve, ec.SECP256R1):
        parser.error("expected ECDSA P256 manifest key")
    if args.command == "profile":
        release_profile(directory, key, args.sequence)
    else:
        package(directory, key, BOARDS[args.board], args.binary, args.output)


if __name__ == "__main__":
    main()
