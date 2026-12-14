import unittest
from unittest.mock import patch

from radio_bench import observe


class RadioVerdict(unittest.TestCase):
    def sample(self, fault=None):
        tick = 0

        class Port:
            def __init__(self, debug):
                self.debug = debug

            def readline(self, limit):
                nonlocal tick
                i = tick
                if self.debug:
                    tick += 1
                if i < 2:
                    name = ("Controller", "Display")[i]
                    return f"HXLOG {name} mem=40000 err=0\n".encode()
                if fault == "tail" and i >= 90:
                    return b""
                if fault == "loss" and self.debug and i == 42:
                    return b""
                seq = (65530 + i + (10 if fault == "offset" and self.debug else 0)) % 65536
                lost = int(fault == "counter" and i >= 50)
                raw = "a00fff834196" + seq.to_bytes(2, "little").hex()
                return f"HXCAN 1 {i} {lost} 0 {3*self.debug} 00 {0x5a0+self.debug:x} 8 {raw} 0\n".encode()

        with patch("radio_bench.time.monotonic", side_effect=lambda: tick / 10):
            return observe(Port(False), Port(True), 10, [(0, 0x5a0), (3, 0x5a1)])

    def test_wrap(self):
        self.assertEqual(self.sample()["overlap"], 98)

    def test_false_pass(self):
        for fault in ("tail", "loss", "offset", "counter"):
            with self.subTest(fault=fault), self.assertRaises(RuntimeError):
                self.sample(fault)


if __name__ == "__main__":
    unittest.main()
