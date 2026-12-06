"""Cross-check the imported verifier with CANView's signed synthetic package."""
from pathlib import Path
import sys
import unittest

from cryptography.hazmat.primitives import serialization

SOURCE = Path(__file__).resolve().parents[2] / "third_party" / "canview"
sys.path.insert(0, str(SOURCE / "tools" / "ota"))
from cbor import CborError
from container import check_container
from envelope import prefix_length

FIXTURE = SOURCE / "tests" / "fixtures" / "ota-signed-golden"
IDENTITY = (1, "synthetic-board", "synthetic-layout", 7, 11)


class PackageTest(unittest.TestCase):
    def setUp(self):
        self.package = (FIXTURE / "communicator.cvota").read_bytes()
        self.key = serialization.load_pem_public_key((FIXTURE / "manifest-public.pem").read_bytes())

    def test_signed_package(self):
        checked = check_container(self.package, IDENTITY, self.key)
        self.assertEqual(checked["total_size"], len(self.package))

    def test_wrong_recipient(self):
        with self.assertRaises(CborError):
            check_container(self.package, (1, "hexcan", *IDENTITY[2:]), self.key)

    def test_corrupt_signature_or_image(self):
        for offset in (prefix_length(self.package) - 1, len(self.package) - 1):
            with self.subTest(offset=offset), self.assertRaises(CborError):
                changed = bytearray(self.package)
                changed[offset] ^= 1
                check_container(bytes(changed), IDENTITY, self.key)


if __name__ == "__main__":
    unittest.main()
