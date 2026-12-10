import io
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from gateway_capture import capture, format_candump, parse_record


class MonitorPort:
    def __init__(self, lines):
        self.lines = iter(lines)
        self.writes = []

    def write(self, data):
        self.writes.append(data)
        return len(data)

    def readline(self):
        return (next(self.lines) + "\n").encode("ascii")


class GatewayCaptureTests(unittest.TestCase):
    def test_fd_and_rtr(self):
        rec = parse_record("HXFRAME 1 2 3 4999 4100 B.HS2 1d 00 00000456 64 " + "ed" * 64)
        self.assertEqual(format_candump(rec), "(0.004999) b_hs2 00000456##3" + "ED" * 64)
        rtr = parse_record("HXFRAME 1 3 3 5000 4300 A.FT 02 00 000007ff 8 -")
        self.assertEqual(format_candump(rtr), "(0.005000) a_ft 7FF#R8")
        for row in (
            "HXFRAME 1 2 3 5 4 B.FT 04 00 00000456 0 -",
            "HXFRAME 1 2 3 5 4 B.HS2 04 00 00000456 9 " + "ab" * 9,
            "HXFRAME 1 2 3 5 4 B.HS2 04 00 00000456 1 f",
        ):
            with self.assertRaises(ValueError):
                parse_record(row)

    def test_loss(self):
        rec = parse_record("HXLOSS 1 2 A.HS1 5 4 3 2 1")
        self.assertEqual(rec["cross_slot_dropped"], 2)
        self.assertEqual(rec["stm_rx_lost"], 4)

    def test_capture_session_and_stop_on_stream_error(self):
        port = MonitorPort([
            "HXGW APPLY OK", "HXGW MON 2 3f", "HXFRAME 1 2 3 5 4 B.HS2 00 00 00000456 0 -",
            "HXFRAME 2 1 3 5 4 B.HS2 00 00 00000456 1 ab", "HXLOSS 2 3 A.FT 1 2 3 4 5",
        ])
        dest = io.StringIO()
        with self.assertRaises(StopIteration):
            capture(port, dest, 1, "ALL", "jsonl", True)
        self.assertEqual(len(dest.getvalue().splitlines()), 2)
        self.assertEqual(port.writes, [b"GW APPLY\n", b"GW MON ALL\n", b"GW MON OFF\n"])


if __name__ == "__main__":
    unittest.main()
