import unittest
from hil import PORTS, validate


class TestVerdict(unittest.TestCase):
    def test_status(self):
        lines = []
        for s in "AB":
            lines.extend([f"HXGW SLOT {s} online=1 supported=1 active=1 generation=8 dropped=0 refused=0",
                          f"HXGW HEALTH {s} stack_free=1234 first=0",
                          f"HXGW TXQ {s} full=0 expired=0 queued=0"])
        for p in PORTS:
            lines.extend([f"HXGW PORT {p} actual=SCANNING/RO/AUTO/0/0 tx=0 rx_lost=0 tx_lost=0",
                          f"HXGW QUEUE {p} full=0 evicted=0 expired=0 tx_full=0 tx_expired=0 bus_lost=0"])
        self.assertEqual(validate(lines)[0], 8)
        for bad in (lines[:-1], lines + lines[:1], *([row.replace(k, v, 1) if i == j else row
                    for i, row in enumerate(lines)] for j, k, v in
                    [(0, "generation=8", "generation=7"), (1, "first=0", "first=2"),
                     (6, "/RO/", "/RW/"), (6, "AUTO/0/0", ""),
                     (6, "actual=", "actual=LOCKED/RW/FD/0/0 actual="), (7, "evicted=0", "evicted=1")])):
            with self.assertRaises((ValueError, KeyError)):
                validate(bad)


if __name__ == "__main__":
    unittest.main()
