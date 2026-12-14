"""Three-board HCP2 integration. Only use with a dedicated Waveshare fixture."""
import argparse
import io
import json
import time
from contextlib import ExitStack
import serial
from c6_ota_serial import transfer, send_line


def connect(name):
    s = serial.Serial(None, 115200, timeout=.025, write_timeout=2)
    s.dtr = s.rts = False
    s.port = name
    s.open()
    s.reset_input_buffer()
    return s


def observe(display, debug, seconds, expected):
    counts = [0, 0]
    sources = set()
    gaps = [0, 0]
    previous = [None, None]
    end = time.monotonic()+seconds
    while time.monotonic() < end:
        for i, port in enumerate((display, debug)):
            row = port.readline().strip().split()
            if not row:
                continue
            if i and row[0] == b"HXLOG" and b"mem=" in b" ".join(row):
                if b"err=0" not in row:
                    raise ValueError(row)
                sources.add(row[1].decode())
            if row[0] != b"HXCAN":
                continue
            if len(row) != 11 or row[1] != b"1" or row[6] != b"00" or row[8] != b"8" or (int(row[5]), int(row[7], 16)) != expected[i]:
                raise ValueError("unexpected subscription " + str(row))
            raw = bytes.fromhex(row[9].decode())
            if len(raw) != 8 or raw[:6] != bytes.fromhex("a00fff834196"):
                raise ValueError("payload")
            seq = int.from_bytes(raw[6:], "little")
            if previous[i] is not None:
                delta = (seq - previous[i]) % 65536
                if not 0 < delta < 32768:
                    raise ValueError("duplicate or reordered sample")
                gaps[i] += delta-1
            previous[i] = seq
            counts[i] += 1
    result = dict(frames=counts, gaps=gaps, health=sorted(sources))
    if min(counts) < seconds*5 or sources != {"Controller", "Display"}:
        raise RuntimeError(result)
    return result


def run(args):
    with ExitStack() as stack:
        mock, display, debug = [stack.enter_context(connect(n)) for n in
                                (args.fixture, args.display, args.debug)]
        report = {}
        try:
            for i in range(args.rounds):
                a, b = [(0, 0x5a0), (3, 0x5a1)][::1 if i%2==0 else -1]
                for p, (port, ident) in zip((display, debug), (a,b)):
                    send_line(p, f"CAN SUB {1 << port:02x} STD {ident:x} 7ff".encode())
                send_line(mock, b"BENCH ON")
                time.sleep(2.5)
                display.reset_input_buffer()
                debug.reset_input_buffer()
                report[str(i)] = observe(display, debug, args.seconds, [a,b])
                print(report[str(i)], flush=True)
                if i == 0 and args.reject:
                    for role in ("display", "controller"):
                        bad = io.BytesIO(bytes(65537))
                        try:
                            transfer(debug, bad, 65537, target=role, live=True)
                        except RuntimeError as exc:
                            if str(exc) != "HXRESULT REJECTED" or not bad.tell():
                                raise
                            report[role] = "rejected"
                        else:
                            raise RuntimeError("invalid image accepted")
                        time.sleep(1)
            return report
        finally:
            for p, cmd in ((mock,b"BENCH OFF"), (display,b"CAN OFF"), (debug,b"CAN OFF")):
                if p.is_open:
                    send_line(p,cmd)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("fixture", "display", "debug"):
        parser.add_argument("--"+name, required=True)
    parser.add_argument("--rounds",type=int,default=2)
    parser.add_argument("--seconds",type=int,default=15)
    parser.add_argument("--reject",action="store_true")
    args = parser.parse_args()
    if args.rounds < 2 or args.seconds < 10:
        parser.error("at least two rounds of ten seconds")
    print(json.dumps(run(args)))
