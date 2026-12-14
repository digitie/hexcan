"""Six independent bench buses. The DUT remains RO; only external SocketCAN nodes transmit."""
import argparse
from contextlib import ExitStack
import json
from pathlib import Path
import secrets
import time

from gateway_capture import PORTS, command, parse_record
from hil import validate


def timing(port, fd):
    if port.endswith(".FT"):
        return "CLASSIC/125000/0"
    return "BRS/500000/2000000" if fd else "CLASSIC/500000/0"


def vector(index, step, token, fd):
    # Every HS input sees classic, FD without BRS and FD with BRS in the mixed run.
    extended = step % 2
    mode = step % 3 if fd and index % 3 != 2 else 0
    ident = (0x18ff0000 if extended else 0x620) + index
    data = bytes.fromhex(token) + bytes([index, mode]) + step.to_bytes(2, "little")
    data += bytes(range((8, 12, 64)[mode] - 8))
    return dict(port=PORTS[index], id=ident, extended=bool(extended), fd=bool(mode),
                brs=mode == 2, rtr=False, esi=False, direction="rx", length=len(data), data=data.hex())


def status(lines, fd):
    generation, losses = validate(lines)
    rows = {}
    for line in lines:
        _, kind, port, *items = line.split()
        if kind in ("PORT", "FILTER", "PERF"):
            fields = dict(x.split("=", 1) for x in items)
            if (kind, port) in rows or len(fields) != len(items):
                raise ValueError("duplicate status")
            rows[kind, port] = fields
    boots = {int(rows["PERF", s]["boot"], 16) for s in "AB"}
    if len(boots) != 1 or not min(boots):
        raise ValueError("boot mismatch")
    counts = {}
    for port in PORTS:
        row = rows["PORT", port]
        counts[port] = int(row["rx"])
        if (row["actual"] != "LOCKED/RO/" + timing(port, fd) or row["route_mask"] != "00"
                or rows["FILTER", port]["active"] != "ALL" or losses[port] != (0, 0)
                or not 0 <= counts[port] <= 0xffffffff):
            raise ValueError("unsafe or unready " + port)
    return generation, boots.pop(), counts, {s: int(rows["PERF", s]["us"]) for s in "AB"}


def verdict(report):
    fd, rounds = report["fd"], report["rounds"]
    gen, boot, start, begin = status(report["before"], fd)
    end_gen, end_boot, end, finish = status(report["after"], fd)
    if (gen, boot) != (end_gen, end_boot):
        raise ValueError("restart or generation change")
    count = dict.fromkeys(PORTS, 0)
    seen = set()
    previous = None
    for line in report["capture"]:
        row = parse_record(line)
        if not row or row["session"] != report["session"] or row["generation"] != gen:
            raise ValueError("unexpected record or stale monitor session")
        port = row["port"]
        if row["type"] == "loss":
            if any(row[k] for k in ("controller_lost", "stm_rx_lost", "stm_tx_lost",
                                    "cross_slot_dropped", "slot_tx_refused")):
                raise ValueError("loss " + port)
            seen.add(port)
            continue
        if not begin[port[0]] < row["controller_us"] < finish[port[0]]:
            raise ValueError("frame outside measurement window")
        if previous is not None and row["sequence"] != (previous + 1) % (1 << 32):
            raise ValueError("USB sequence gap")
        previous = row["sequence"]
        expected = vector(PORTS.index(port), count[port], report["token"], fd)
        if any(row[k] != v for k, v in expected.items()):
            raise ValueError(f"{port} sample {count[port]} mismatch")
        count[port] += 1
    for port in PORTS:
        if port not in seen or count[port] != rounds or end[port] - start[port] != rounds:
            raise ValueError(f"{port} monitor={count[port]} rx_delta={end[port]-start[port]}")
    return count


class Lines:
    """Keep partial USB lines across timeouts, even during command exchange."""
    def __init__(self, usb):
        self.usb = usb
        self.pending = b""

    def write(self, raw):
        self.usb.write(raw)

    def readline(self):
        self.pending += self.usb.readline(513)
        if len(self.pending) > 512:
            raise ValueError("oversized USB record")
        if not self.pending.endswith(b"\n"):
            return b""
        line, self.pending = self.pending, b""
        return line


def read_status(usb):
    usb.write(b"GW STATUS\n")
    lines = []
    deadline = time.monotonic() + 8
    while time.monotonic() < deadline:
        line = usb.readline().decode("ascii").strip()
        if line.startswith("HXGW "):
            lines.append(line)
            if line.startswith("HXGW FILTER B.FT "):
                return lines
    raise TimeoutError("incomplete status")


def snapshot(usb, pause):
    for _ in range(4):
        lines = read_status(usb)
        if not any(line.startswith("HXGW HEALTH ") and line.endswith(" UNAVAILABLE") for line in lines):
            return lines
        pause(1)
    raise TimeoutError("missing slot diagnostics")


def exercise(usb, send, report, pause=time.sleep, clock=time.monotonic):
    usb = Lines(usb)
    previous_session = None

    def monitor(enabled):
        nonlocal previous_session
        mode = "ALL" if enabled else "OFF"
        _, _, session, mask = command(usb, "GW MON " + mode, "HXGW MON").split()
        number = int(session)
        if (int(mask, 16) != (63 if enabled else 0) or not 0 < number <= 0xffffffff
                or previous_session == number):
            raise ValueError("monitor transition failed")
        previous_session = number
        return number

    def edit(text):
        command(usb, "GW " + text, "HXGW " + text.split()[0] + " OK")

    def drain(seconds):
        until = clock() + seconds
        while clock() < until:
            line = usb.readline().decode("ascii").strip()
            if line.startswith(("HXFRAME", "HXLOSS")):
                report["capture"].append(line)

    try:
        edit("STOP")
        monitor(False)
        edit("DEFAULTS")
        for port in PORTS:
            fmt, nominal, data = timing(port, report["fd"]).split("/")
            edit(f"PORT {port} RO {nominal} {data if data != '0' else '-'} {fmt}")
        edit("FILTER ALL ALL")
        edit("APPLY")
        pause(12)
        report["before"] = snapshot(usb, pause)
        status(report["before"], report["fd"])
        report["session"] = monitor(True)
        for step in range(report["rounds"]):
            for index in range(6):
                send(index, vector(index, step, report["token"], report["fd"]))
            drain(.1)
        drain(1.3)
        monitor(False)
        pause(11)
        report["after"] = snapshot(usb, pause)
        report["counts"] = verdict(report)
    finally:
        edit("STOP")
        try:
            monitor(False)
        finally:
            edit("DEFAULTS")
            edit("APPLY")
        report["cleanup"] = "defaults_ro"


def hardware(args, report):
    import can
    import serial
    with ExitStack() as stack:
        usb = serial.Serial(None, 115200, timeout=.03, write_timeout=1)
        usb.port = args.controller
        usb.dtr = usb.rts = False
        stack.enter_context(usb)
        usb.reset_input_buffer()
        buses = [stack.enter_context(can.Bus(interface="socketcan", channel=name,
                                            fd=args.fd and i % 3 != 2, ignore_config=True))
                 for i, name in enumerate(args.channels)]

        def send(i, v):
            buses[i].send(can.Message(arbitration_id=v["id"], is_extended_id=v["extended"],
                                      is_fd=v["fd"], bitrate_switch=v["brs"],
                                      data=bytes.fromhex(v["data"]), check=True), timeout=.1)

        exercise(usb, send, report)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("simulate", "hardware"))
    parser.add_argument("--controller")
    parser.add_argument("--channels", nargs=6)
    parser.add_argument("--isolated-bench", action="store_true",
                        help="confirm isolated test buses, each with an independent ACK node")
    parser.add_argument("--fd", action="store_true")
    parser.add_argument("--rounds", type=int, default=60)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    if not 6 <= args.rounds <= 600:
        parser.error("6..600 rounds")
    if args.mode == "hardware" and not (args.isolated_bench and args.controller and args.channels
                                        and len(set(args.channels)) == 6 and all(args.channels)):
        parser.error("requires --isolated-bench, --controller and six distinct --channels")
    report = dict(mode=args.mode, fd=args.fd, rounds=args.rounds, token=secrets.token_hex(4),
                  channels=args.channels, capture=[], passed=False, hardware="not_run")
    with args.out.open("x", encoding="utf8") as out:
        try:
            if args.mode == "simulate":
                from six_sim import Fixture
                fixture = Fixture()
                exercise(fixture, fixture.send, report, fixture.pause, fixture.clock)
            else:
                report["hardware"] = "failed"
                hardware(args, report)
                report["hardware"] = "passed"
            report["passed"] = True
        except BaseException as error:
            report["error"] = repr(error)
            raise
        finally:
            json.dump(report, out, indent=2)
    print(args.mode, report["counts"])


if __name__ == "__main__":
    main()
