"""Native package, provisioning and deployment checks. MCUboot tests use a pinned clean checkout."""
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

from cryptography.hazmat.primitives import serialization

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import stm_ota
from cbor import CborError
from native import check_native_container


class STMImages(unittest.TestCase):
    def setUp(self):
        self.scratch = tempfile.TemporaryDirectory()
        self.addCleanup(self.scratch.cleanup)
        self.root = Path(self.scratch.name)
        self.keys = self.root / "keys"
        stm_ota.initialize(self.keys)
        self.body = bytearray(600)
        struct.pack_into("<II", self.body, 0, 0x20004000, stm_ota.VECTOR + 545)
        stm_ota.DESCRIPTOR.pack_into(self.body, 512, b"HXG4APP3", 0x474, 3, 11, 0xfffffff4,
                                     stm_ota.VECTOR, 32)

    def test_separate_roots_and_reproducible_public_profile(self):
        with self.assertRaises(FileExistsError):
            stm_ota.initialize(self.keys)
        keys = stm_ota.keys_from(self.keys)
        directory = self.root / "public"
        stm_ota.profile(keys, directory)
        stm_ota.profile(keys, directory)
        self.assertEqual({x.name for x in directory.iterdir()}, {"stm.defaults"})
        for name, key in zip(("manifest", "native"), keys):
            point = key.public_key().public_bytes(serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint)
            self.assertIn(f'CONFIG_HEXCAN_STM_{name.upper()}_ROOT="{point.hex()}"', (directory/"stm.defaults").read_text())
        shutil.copyfile(self.keys/"native.pem", self.keys/"manifest.pem")
        with self.assertRaises(ValueError):
            stm_ota.keys_from(self.keys)

    def test_reject_bad_vectors_and_truncated_or_oversized_images(self):
        stm_ota.check_body(self.body, 11)
        for sp, pc in ((0x20004004, stm_ota.VECTOR+545), (0x20003ff8, stm_ota.VECTOR+545),
                       (0x20004000, stm_ota.VECTOR+512), (0x20004000, stm_ota.VECTOR+9),
                       (0x20004000, stm_ota.VECTOR+601), (0x20004000, 0x08040001)):
            data = struct.pack("<II", sp, pc) + self.body[8:]
            with self.subTest(sp=sp, pc=pc), self.assertRaises(ValueError):
                stm_ota.check_body(data, 11)
        for data in (self.body[:8], self.body + bytearray(stm_ota.MAX_IMAGE)):
            with self.assertRaises(ValueError):
                stm_ota.check_body(data, 11)
        for i in (512, 520, 524, 528, 532, 536, 540):
            data = bytearray(self.body)
            data[i] ^= 1
            with self.subTest(field=i), self.assertRaises(ValueError):
                stm_ota.check_body(data, 11)
        with self.assertRaises(ValueError):
            stm_ota.check_body(self.body, 12)

    def test_reject_previous_mcu(self):
        previous = bytearray(self.body)
        struct.pack_into("<I", previous, 520, 0x473)
        with self.assertRaises(ValueError):
            stm_ota.check_body(previous, 11)

    def test_reject_uart_board_descriptor(self):
        previous = bytearray(self.body)
        stm_ota.DESCRIPTOR.pack_into(previous, 512, b"HXG4APP2", 0x473, 2, 11, 0xfffffff4,
                                     stm_ota.VECTOR, 32)
        with self.assertRaises(ValueError):
            stm_ota.check_body(previous, 11)

    @unittest.skipUnless(os.environ.get("MCUBOOT_ROOT"), "set MCUBOOT_ROOT to the pinned v2.4.0 checkout")
    def test_authenticated_product_and_container(self):
        tool = Path(os.environ["MCUBOOT_ROOT"])
        binary = self.root / "fixture.bin"
        binary.write_bytes(self.body)
        output = self.root / "release"
        stm_ota.package(self.keys, 11, binary, output, tool)
        bundle = (output/"addon.cvota").read_bytes()
        native = (output/"addon.native.bin").read_bytes()
        self.assertEqual(bundle[65536:], native)
        self.assertEqual(native[512:512+len(self.body)], self.body)
        self.assertLessEqual(stm_ota.prefix_length(bundle), 512)
        manifest_key, native_key = [k.public_key() for k in stm_ota.keys_from(self.keys)]
        pem = native_key.public_bytes(serialization.Encoding.PEM, serialization.PublicFormat.SubjectPublicKeyInfo)

        def check(blob):
            return check_native_container(blob, stm_ota.IDENTITY, manifest_key, stm_public=pem, mcuboot_root=tool)

        self.assertEqual(check(bundle)["manifest"][8][0][4], 11)
        public = self.root / "public"
        stm_ota.profile(stm_ota.keys_from(self.keys), public)

        def check_c(artifact, *args):
            if os.environ.get("STM_IMAGE_CHECK"):
                subprocess.run([os.environ["STM_IMAGE_CHECK"], artifact, public/"stm.defaults", *args],
                               check=True, timeout=30)

        check_c(output/"addon.cvota")
        for location in (8, 35, 65535, 65536+512, len(bundle)-1):
            data = bytearray(bundle)
            data[location] ^= 1
            with self.subTest(location=location), self.assertRaises(CborError):
                check(bytes(data))
        with patch.object(stm_ota, "BOARD", "other-g474-product"), \
             patch.object(stm_ota, "IDENTITY", (1, "other-g474-product", stm_ota.LAYOUT, 1, 1)):
            stm_ota.package(self.keys, 11, binary, self.root/"other", tool)
        with self.assertRaises(CborError):
            check((self.root/"other/addon.cvota").read_bytes())
        check_c(self.root/"other/addon.cvota", "reject")
        # The two signatures authenticate this fixture. The signed raw app
        # embeds release 11; the wrapper says 12. The Controller must reject it.
        with patch.object(stm_ota, "check_body"):
            stm_ota.package(self.keys, 12, binary, self.root/"bad-descriptor", tool)
        check_c(self.root/"bad-descriptor/addon.cvota", "reject-body")


if __name__ == "__main__":
    unittest.main()
