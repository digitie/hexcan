"""Host checks for provisioning, key isolation, compatibility and HXU1 direction."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

FW = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(FW / "tools"))
from commission_pair import ROLES, SENDER, VIEWER, bench_blobs, station_mac, topology_blobs

MACS = [bytes.fromhex(s) for s in ("020000000001", "020000000002", "020000000003")]


class TopologyTests(unittest.TestCase):
    def test_three_distinct_links_and_local_identities(self):
        blobs = topology_blobs(MACS)
        self.assertEqual(tuple(blobs), ROLES)
        edges, pmks = {}, set()
        for i, name in enumerate(ROLES):
            raw = blobs[name]
            self.assertEqual(len(raw), 137)
            self.assertEqual(raw[:11], b"HCP2" + bytes([i + 1]) + MACS[i])
            pmks.add(raw[11:27])
            for offset in (27, 82):
                record = raw[offset:offset+55]
                j = record[0] - 1
                self.assertEqual(record[1:7], MACS[j])
                edges[i,j] = record[7:]
        self.assertEqual(len(pmks), 1)
        self.assertEqual(set(edges), {(i,j) for i in range(3) for j in range(3) if i != j})
        for (i,j), key in edges.items():
            self.assertEqual(key, edges[j,i])
            third = blobs[ROLES[3-i-j]]
            self.assertNotIn(key[:16], third)
            self.assertNotIn(key[16:], third)
        other = topology_blobs(MACS)
        self.assertNotEqual(blobs["controller"][11:27], other["controller"][11:27])
        self.assertNotEqual(blobs["debug"][34:82], other["debug"][34:82])

    def test_bad_and_duplicate_macs(self):
        for bad in ("00:00:00:00:00:00","01:02:03:04:05:06","1234","ffaa00"):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                station_mac(bad)
        with self.assertRaises(ValueError):
            topology_blobs([MACS[0], MACS[1], MACS[0]])

    def test_legacy_lengths_and_reciprocal_keys(self):
        blobs = bench_blobs(SENDER, VIEWER)
        first, second = blobs["sender"], blobs["viewer"]
        self.assertEqual((len(first), len(second)), (80,80))
        self.assertEqual(first[:16], b"HCP1"+SENDER+VIEWER)
        self.assertEqual(second[:16], b"HCP1"+VIEWER+SENDER)
        self.assertEqual(first[16:],second[16:])

    @unittest.skipUnless(shutil.which("cc"), "native C compiler needed for firmware binding parser")
    def test_firmware_binding_accepts_only_correct_local_and_topology(self):
        with tempfile.TemporaryDirectory() as tmp:
            directory = Path(tmp)
            cfile = directory / "read_binding.c"
            cfile.write_text(r'''
#include "binding.h"
#include <stdio.h>
int main(void) {
    uint8_t local[6], blob[256];
    pair_binding_t binding = {0};
    if (fread(local, 1, 6, stdin) != 6) return 2;
    size_t len = fread(blob, 1, sizeof(blob), stdin);
    if (!pair_binding_decode(blob, len, local, &binding)) return 1;
    printf("%u %u", binding.role, binding.count);
    return 0;
}
''', encoding="ascii")
            radio = FW / "components/hexcan_pair"
            exe = directory / "read_binding"
            subprocess.run(["cc", "-std=c11", "-Wall", "-Werror", "-I", str(radio),
                            "-I", str(radio/"include"), str(cfile), str(radio/"binding.c"),
                            "-o", str(exe)], check=True)

            def decode(local, blob):
                return subprocess.run([str(exe)], input=local + blob, capture_output=True)

            for i, raw in enumerate(topology_blobs(MACS).values()):
                self.assertEqual(decode(MACS[i], raw).stdout, f"{i + 1} 2".encode())
                peer = bytearray(raw)
                peer[82] = peer[27]  # repeated role
                repeated_mac = bytearray(raw)
                repeated_mac[83:89] = repeated_mac[28:34]
                for bad in (raw[:-1], raw + bytes(1), peer, repeated_mac):
                    self.assertEqual(decode(MACS[i], bad).returncode, 1)
                self.assertEqual(decode(MACS[(i + 1) % 3], raw).returncode, 1)
            legacy = bench_blobs(SENDER, VIEWER)["sender"]
            self.assertEqual(decode(SENDER, legacy).stdout, b"0 1")
            self.assertEqual(decode(VIEWER, legacy).returncode, 1)

    @unittest.skipUnless(shutil.which("cc"), "native C compiler needed for firmware role policy")
    def test_firmware_hxu1_direction(self):
        with tempfile.TemporaryDirectory() as tmp:
            directory = Path(tmp)
            cfile = directory / "policy_test.c"
            cfile.write_text(r"""
#include "policy.h"
#include <assert.h>
int main(void) {
    uint8_t frame[32] = {0};
    for (unsigned kind=0; kind<=6; ++kind) {
        frame[4] = kind;
        bool valid = kind >= 1 && kind <= 5;
        bool from_debug = kind == 1 || kind == 3 || kind == 5;
        for (int tx=0; tx<=1; ++tx) {
            assert(pair_update_direction(PAIR_ROLE_LEGACY,frame,32,tx) == valid);
            for (int role=PAIR_ROLE_CONTROLLER; role<=PAIR_ROLE_DEBUG; ++role) {
                bool expected = valid && (from_debug == (tx ? role == PAIR_ROLE_DEBUG : role != PAIR_ROLE_DEBUG));
                assert(pair_update_direction(role,frame,32,tx) == expected);
                assert(!pair_update_direction(role,frame,31,tx));
            }
        }
    }
}
""", encoding="ascii")
            radio = FW / "components/hexcan_pair"
            exe = directory / "policy_test"
            subprocess.run(["cc", "-std=c11", "-Wall", "-Werror", "-I", str(radio),
                            "-I", str(radio/"include"), str(cfile), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    unittest.main()
