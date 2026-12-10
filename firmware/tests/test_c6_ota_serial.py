"""Host-facing update selection and loss handling without modifying a device."""
from contextlib import redirect_stdout
import io
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from c6_ota_serial import deployment_header, transfer


class Link:
    def __init__(self, *lines):
        self.lines = iter(lines)
        self.written = []
        self.in_waiting = 0
        self.now = 0

    def readline(self):
        line = next(self.lines)
        if isinstance(line, tuple):
            self.now, line = line
        return line

    def write(self, data):
        self.written.append(data)
        return len(data)


class UpdateTests(unittest.TestCase):
    def test_uid_envelope_crossing_reads_and_final_confirmation(self):
        uid = "1032547698badcfe01234567"
        envelope = b"HXSTM001B\0\0\0" + bytes.fromhex(uid) + b"test"
        link = Link(b"HXREADY TX", b"HXREAD 0 23", b"HXREAD 20 6", b"HXREAD 26 2",
                    (110, b""), (140, b"HXRESULT APPLIED"))
        with patch("c6_ota_serial.time.monotonic", side_effect=lambda: link.now):
            transfer(link, io.BytesIO(b"test"), 4, target="controller", live=True, slot="B", uid=uid)
        self.assertEqual(link.written, [b"OTATX controller\n", b"28\n",
                         *(b.hex().encode()+b"\n" for b in (envelope[:23], envelope[20:26], envelope[26:]))])

    def test_stm_selection_validates_destination_and_result(self):
        uid = "120000000000000000000001"
        for args in (("A", None, True, None, True), (None, uid, True, None, True),
                     ("B", uid, False, "display", True), ("A", uid, True, None, False),
                     ("A", "00"*12, True, None, True), ("A", " f"*12, True, None, True)):
            with self.subTest(args=args), self.assertRaises(ValueError):
                deployment_header(*args)
        for reply in (b"HXRESULT STAGED", b"HXRESULT APPLIED"):
            with self.subTest(reply=reply), self.assertRaises(RuntimeError):
                transfer(Link(b"HXREADY WIRE", reply), io.BytesIO(b"x"), 1, wired=True, live=True,
                         slot="A", uid=uid)
        with self.assertRaises(RuntimeError):
            transfer(Link(b"HXREADY TX", b"HXREAD 0 1", b"HXRESULT APPLIED"),
                     io.BytesIO(b"x"), 1, target="controller", live=True)

    def test_live_target_and_duplicate_read(self):
        link = Link(b"HXREADY TX", b"HXREAD 0 2", b"HXREAD 0 2", b"HXREAD 2 1", b"HXRESULT STAGED")
        transfer(link, io.BytesIO(b"abc"), 3, target="display", live=True)
        self.assertEqual(link.written, [b"OTATX display\n", b"3\n", b"6162\n", b"6162\n", b"63\n"])

    def test_terminal_byte_and_interior_hole_cannot_claim_a_complete_file(self):
        for reads in ((b"HXREAD 2 1",), (b"HXREAD 0 1", b"HXREAD 2 1")):
            link = Link(b"HXREADY TX", *reads, b"HXRESULT STAGED")
            with self.subTest(reads=reads), self.assertRaisesRegex(ValueError, "skipped"):
                transfer(link, io.BytesIO(b"abc"), 3, target="display", live=True)
            self.assertNotIn(b"63\n", link.written)

    def test_overlap_extends_only_the_contiguous_prefix(self):
        link = Link(b"HXREADY TX", b"HXREAD 0 2", b"HXREAD 1 2", b"HXREAD 0 1", b"HXRESULT STAGED")
        transfer(link, io.BytesIO(b"abc"), 3, target="display", live=True)
        self.assertEqual(link.written[-3:], [b"6162\n", b"6263\n", b"61\n"])

    def test_boot_strings_in_source_logs_are_preserved(self):
        line = b"HXLOG Display seq=21 ms=18 event=7 value=0 USB service window: OTA"
        link = Link(b"HXREADY TX", line, b"HXREAD 0 1", b"HXRESULT STAGED")
        with redirect_stdout(io.StringIO()) as console:
            transfer(link, io.BytesIO(b"X"), 1, target="display", live=True)
        self.assertEqual(console.getvalue().strip(), line.decode())
        self.assertEqual(link.written, [b"OTATX display\n", b"1\n", b"58\n"])

    def test_live_selector_recovered_after_boot_window_or_missing_banner(self):
        boot = b"\x1b[0;32mI (100) ota: USB service window: OTA, OTATX, OTARX or OTAWIRE within 3 seconds"
        for setup in (((1, boot), (4, b"HXLIVE DEBUG"), (4.6, b"")),
                      ((1, boot), (6.5, b"")), ((6, b""),)):
            link = Link(*setup, (8, b"HXREADY TX"), (18, b"HXREAD 0 1"), b"HXRESULT STAGED")
            with self.subTest(setup=setup), patch("c6_ota_serial.time.monotonic", side_effect=lambda: link.now):
                transfer(link, io.BytesIO(b"X"), 1, target="display", live=True)
            self.assertEqual(link.written, [b"OTATX display\n"]*2 + [b"1\n", b"58\n"])

    def test_buffered_readiness_precedes_selector_ack(self):
        link = Link((3.2, b"HXLIVE WIRE"), (3.3, b"HXREADY WIRE"), (15, b"HXREAD 0 1"), b"HXRESULT STAGED")
        with patch("c6_ota_serial.time.monotonic", side_effect=lambda: link.now):
            transfer(link, io.BytesIO(b"X"), 1, wired=True, live=True)
        self.assertEqual(link.written, [b"OTAWIRE\n", b"1\n", b"58\n"])

    def test_short_data_write_cannot_claim_coverage(self):
        link = Link(b"HXREADY WIRE", b"HXREAD 0 1", b"HXRESULT STAGED")
        with patch.object(link, "write", side_effect=[8, 2, 1]), self.assertRaisesRegex(IOError, "incomplete"):
            transfer(link, io.BytesIO(b"X"), 1, wired=True, live=True)

    def test_wired_controller_without_reset(self):
        link = Link(b"HXREADY WIRE", b"HXREAD 0 1", b"HXRESULT STAGED")
        transfer(link, io.BytesIO(b"X"), 1, wired=True, live=True)
        self.assertEqual(link.written, [b"OTAWIRE\n", b"1\n", b"58\n"])

    def test_interrupted_session_cannot_resubmit(self):
        for final in (b"HXRESULT UNKNOWN", b"HXREADY TX", b"USB service window: OTA", b"HXLIVE DEBUG"):
            link = Link(b"HXREADY TX", final)
            with self.assertRaises(RuntimeError):
                transfer(link, io.BytesIO(b"X"), 1, target="controller", live=True)
            self.assertEqual(link.written, [b"OTATX controller\n", b"1\n"])

    def test_refuse_out_of_range_reads_and_unexpected_success(self):
        for item in (b"HXREAD 1 1", b"HXREAD 0 49", b"HXREAD 0 0", b"HXRESULT STAGED"):
            link = Link(b"HXREADY TX", item)
            with self.assertRaises((ValueError, RuntimeError)):
                transfer(link, io.BytesIO(b"X"), 1, target="controller", live=True)
            self.assertEqual(link.written, [b"OTATX controller\n", b"1\n"])


if __name__ == "__main__":
    unittest.main()
