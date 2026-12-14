import unittest
from copy import deepcopy
from six_hil import PORTS, exercise, verdict
from six_sim import Fixture


class SixTest(unittest.TestCase):
    def run_case(self, fd=True):
        fixture = Fixture()
        report = dict(fd=fd, token="1234abcd", rounds=12, capture=[])
        exercise(fixture, fixture.send, report, fixture.pause, fixture.clock)
        self.assertFalse(fixture.monitor)
        self.assertEqual(fixture.filters, "OFF")
        self.assertEqual(report["counts"], dict.fromkeys(PORTS, 12))
        return report

    def test_classic_and_mixed(self):
        self.run_case(False)
        report = self.run_case()
        self.assertIn("A.HS1 0c 00 00000620 64", report["capture"][18])
        self.assertIn("A.FT 01 00 18ff0002 8", report["capture"][14])

    def test_faults(self):
        valid = self.run_case()
        for group, old, new in [
            ("before", "/RO/", "/RW/"), ("after", "LOCKED", "SCANNING"),
            ("after", "rx=12 ", "rx=11 "), ("after", "generation=7", "generation=6"),
            ("after", "boot=abcd", "boot=1234"), ("before", "active=ALL", "active=OFF"),
            ("after", "tx=0 ", "tx=1 "), ("after", "bus_lost=0", "bus_lost=1"),
            ("capture", "HXLOSS 2 7 A.FT 0", "HXLOSS 2 7 A.FT 1"),
            ("capture", "HXFRAME 2 3 ", "HXFRAME 2 2 "),
            ("capture", "HXFRAME 2 1 ", "HXFRAME 3 1 "),
            ("capture", "1234abcd", "1234abce"), ("capture", "A.HS1 00", "B.HS1 00"),
            ("capture", "0c 00 00000620", "04 00 00000620")]:
            with self.subTest(old=old):
                report = deepcopy(valid)
                lines = report[group]
                i = next(i for i, line in enumerate(lines) if old in line)
                lines[i] = lines[i].replace(old, new)
                with self.assertRaises(ValueError):
                    verdict(report)
        for i in (0, 6, -1):
            report = deepcopy(valid)
            report["capture"].pop(i)
            with self.assertRaises(ValueError):
                verdict(report)

    def test_split_usb(self):
        class Split(Fixture):
            pending = b""

            def readline(self, limit):
                line = self.pending or super().readline(limit)
                self.pending = line[7:]
                return line[:7]

        fixture = Split()
        report = dict(fd=True, token="1234abcd", rounds=6, capture=[])
        exercise(fixture, fixture.send, report, fixture.pause, fixture.clock)
        self.assertEqual(report["counts"], dict.fromkeys(PORTS, 6))

    def test_abort(self):
        fixture = Fixture()
        def fail(*args):
            raise TimeoutError
        with self.assertRaises(TimeoutError):
            exercise(fixture, fail, dict(fd=False, token="1234abcd", rounds=6, capture=[]),
                     fixture.pause, fixture.clock)
        self.assertFalse(fixture.monitor)
        self.assertEqual(fixture.filters, "OFF")


if __name__ == "__main__":
    unittest.main()
