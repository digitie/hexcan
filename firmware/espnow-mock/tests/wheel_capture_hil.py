"""Generate a USB mock session from actual COM3 replies and run the donor report on it."""
import argparse
from pathlib import Path
import sys

from bench import boot, open_board, wait
from wheel_matrix import check, observation

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from wheel_capture import FORMAT, WHEELS, write_record
from wheel_report import analyze


def capture_mock(port, file):
    write_record(file, "session", format=FORMAT, source="COM3-USB-mock", interface="usb",
                 channel=port.port, specimen="synthetic one-wheel movements; no donor CAN",
                 bus_clock="host stimulus virtual ms converted to ns",
                 marker_clock="same virtual clock; scripted turns")
    count = 0
    tick = 0
    for index, wheel in enumerate(WHEELS):
        for direction, sign in (("forward", 1), ("reverse", -1)):
            start = tick * 1_000_000
            for step in range(3):
                pulse = bytearray(6)
                pulse[index] = (252 + sign * step * 5) % 256
                pulse[4] = (1 if sign == 1 else 2) << (2*index)
                speed = (64*step << (16*index)).to_bytes(8, "little")
                for identifier, data in ((0x386, speed), (0x387, pulse)):
                    cmd = f"WFRAME {identifier:03X} {tick:08X} {data.hex().upper()}"
                    port.write((cmd+"\n").encode())
                    line = observation(port, 3)
                    if line != f"WHEEL OUT {identifier:03X} {len(data)} {data.hex().upper()}":
                        raise RuntimeError(f"{cmd} returned {line!r}")
                    _, _, can_id, dlc, payload = line.split()
                    write_record(file, "frame", host_ns=tick*1_000_000, bus_ns=tick*1_000_000,
                                 id=int(can_id,16), dlc=int(dlc), data=payload, rx=True,
                                 ext=False, fd=False, rtr=False, error=False, usb_reply=line)
                    count += 1
                tick += 20
            write_record(file, "turn", wheel=wheel, direction=direction, turns=1,
                         start_ns=start, end_ns=tick*1_000_000)
    write_record(file, "end", frames=count, reason="mock-complete", unfinished_turn=None)


def verify(report):
    assert report["frames"] == 48 and len(report["turns"]) == 8
    assert report["targets"]["0x1f1"]["frames"] == 0
    for window in report["turns"]:
        ref = window["reference"]
        forward = ref["direction"] == "forward"
        for target, dlc in (("0x387", 6), ("0x386", 8)):
            stats = window["targets"][target]
            assert stats["dlc"] == {dlc: 3} and stats["cadence_by_dlc"][dlc]["median_ms"] == 20
        for wheel in WHEELS:
            active = ref["wheel"] == wheel
            lane = window["candidate_pulse_by_dlc"]["6"][wheel]
            assert lane["candidate_raw_per_marked_turn"] == ((10 if forward else -10) if active else 0)
            assert lane["direction_bits"] == {((1 if forward else 2) if active else 0): 3}
            assert window["candidate_speed_kmh_min_max"]["0x386"][wheel] == [0, 4 if active else 0]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    with args.log.open("x", encoding="utf-8") as file, open_board("COM3","d4:05:92:b7:54:7c") as port:
        boot(port)
        wait(port, "USB ready")
        try:
            check(port, b"WHEEL BOTH", "WHEEL MODE BOTH")
            capture_mock(port, file)
        finally:
            check(port, b"DONOR", "Source DONOR")
    report = analyze(args.log, max_gap_ms=25, max_raw_rate=600)
    verify(report)
    print("PASS 48 actual USB replies, 8 scripted turn windows, 0x1F1 absent, SHA256", report["sha256"])


if __name__ == "__main__":
    main()
