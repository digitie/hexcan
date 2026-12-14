"""Record HexCAN Controller monitor output as JSON Lines or candump-compatible records."""
import argparse
import json
import re
import time
from contextlib import nullcontext
from pathlib import Path
import sys


PORTS = ("A.HS1", "A.HS2", "A.FT", "B.HS1", "B.HS2", "B.FT")
FD_LENGTHS = (0, 1, 2, 3, 4, 5, 6, 7, 8, 12, 16, 20, 24, 32, 48, 64)
HEX = re.compile(r"[0-9a-fA-F]+")


def parse_record(line):
    fields = line.split()
    if not fields:
        return None
    if fields[0] == "HXFRAME" and len(fields) == 12:
        session, seq, generation, host_us, stm_us = map(int, fields[1:6])
        port = fields[6]
        flags, origin, can_id = (int(v, 16) for v in fields[7:10])
        size = int(fields[10])
        payload = fields[11]
        extended, remote, fd, brs, esi = (bool(flags & (1 << n)) for n in range(5))
        if (port not in PORTS or origin not in (0, 1) or
                min(session, seq, generation, host_us, stm_us, flags, can_id, size) < 0 or
                flags > 31 or can_id > (0x1fffffff if extended else 0x7ff) or
                (fd and (remote or size not in FD_LENGTHS or port.endswith(".FT"))) or
                (not fd and (size > 8 or brs or esi))):
            raise ValueError("invalid CAN frame")
        if remote or not size:
            if payload != "-":
                raise ValueError("unexpected data")
            payload = ""
        elif len(payload) != 2 * size or not HEX.fullmatch(payload):
            raise ValueError("truncated or invalid data")
        return {"type": "frame", "session": session, "sequence": seq, "generation": generation,
                "controller_us": host_us, "stm_us": stm_us, "port": port, "id": can_id,
                "direction": "tx" if origin else "rx", "extended": extended, "rtr": remote,
                "fd": fd, "brs": brs, "esi": esi, "length": size, "data": payload.lower()}
    if fields[0] == "HXLOSS" and len(fields) == 9 and fields[3] in PORTS:
        session, generation = map(int, fields[1:3])
        host, rx, tx, dropped, refused = map(int, fields[4:])
        if min(session, generation, host, rx, tx, dropped, refused) < 0:
            raise ValueError("invalid loss counter")
        return {"type": "loss", "session": session, "generation": generation, "port": fields[3],
                "controller_lost": host, "stm_rx_lost": rx, "stm_tx_lost": tx,
                "cross_slot_dropped": dropped, "slot_tx_refused": refused}
    if fields[0] in ("HXFRAME", "HXLOSS"):
        raise ValueError("invalid monitor record")
    return None


def format_candump(record):
    us = record["controller_us"]
    frame_id = f'{record["id"]:08X}' if record["extended"] else f'{record["id"]:03X}'
    if record["rtr"]:
        body = f'#R{record["length"]}'
    elif record["fd"]:
        fd_flags = int(record["brs"]) + 2 * int(record["esi"])
        body = f'##{fd_flags:X}{record["data"].upper()}'
    else:
        body = f'#{record["data"].upper()}'
    interface = record["port"].lower().replace(".", "_")
    return f"({us // 1_000_000}.{us % 1_000_000:06}) {interface} {frame_id}{body}"


def command(serial_port, text, expected, timeout=8):
    serial_port.write((text + "\n").encode("ascii"))
    until = time.monotonic() + timeout
    while time.monotonic() < until:
        row = serial_port.readline().decode("ascii", errors="replace").strip()
        if row == expected or row.startswith(expected + " "):
            return row
        if row == "HXGW NOT_READY" or row.endswith(" REFUSED") or row == "HXGW INVALID":
            raise RuntimeError(row)
    raise TimeoutError(f"No response to {text}")


def capture(serial_port, output, seconds, port, fmt, activate_ro):
    if activate_ro:
        command(serial_port, "GW APPLY", "HXGW APPLY OK")
    reply = command(serial_port, f"GW MON {port}", "HXGW MON")
    fields = reply.split()
    if len(fields) != 4 or not int(fields[3], 16):
        raise RuntimeError(reply)
    session = int(fields[2])
    next_flush=time.monotonic()+1
    last_sequence = None
    deadline = time.monotonic() + seconds if seconds else float("inf")
    try:
        while time.monotonic() < deadline:
            if time.monotonic()>=next_flush:
                output.flush()
                next_flush=time.monotonic()+1
            raw = serial_port.readline()
            if not raw:
                continue
            try:
                record = parse_record(raw.decode("ascii", errors="strict").strip())
            except (ValueError, UnicodeError) as exc:
                print(f"Monitor output skipped: {exc}", file=sys.stderr)
                continue
            if record is None or record["session"] != session:
                continue
            if record["type"] == "frame":
                seq = record["sequence"]
                if last_sequence is not None:
                    gap = (seq - last_sequence - 1) & 0xffffffff
                    if gap:
                        print(f"Monitor sequence gap: {gap}", file=sys.stderr)
                        if fmt == "jsonl":
                            print(json.dumps({"type": "gap", "session": session,
                                              "previous": last_sequence, "next": seq, "lost": gap}), file=output)
                last_sequence = seq
            if fmt == "jsonl":
                print(json.dumps(record, separators=(",", ":")), file=output)
            elif record["type"] == "frame":
                print(format_candump(record), file=output)
            elif any(v for k, v in record.items() if k.endswith(("lost", "dropped", "refused"))):
                print(json.dumps(record), file=sys.stderr)
    finally:
        serial_port.write(b"GW MON OFF\n")
        output.flush()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True, help="Controller console port")
    parser.add_argument("--channel", action="append", help="physical port or alias; repeat to select multiple")
    parser.add_argument("--seconds", type=float, default=0, help="0 records until interrupted")
    parser.add_argument("--format", choices=("jsonl", "candump"), default="jsonl")
    parser.add_argument("--output", type=Path, help="new output file, defaults to stdout")
    parser.add_argument("--activate-ro", action="store_true",
                        help="apply receive-only timing before capture and disarm active routes")
    args = parser.parse_args()
    channels = args.channel or ["ALL"]
    if (args.seconds < 0 or len(channels) > len(PORTS) or
            any(not re.fullmatch(r"[a-zA-Z0-9_.-]{1,12}", part) or part == "OFF" for part in channels) or
            ("ALL" in channels and len(channels) > 1)):
        parser.error("invalid duration or monitor channel")
    import serial
    with (args.output.open("x", encoding="utf-8", newline="\n") if args.output else nullcontext(sys.stdout)) as out:
        with serial.Serial(args.port, 115200, timeout=0.25, write_timeout=2) as connection:
            try:
                capture(connection, out, args.seconds, " ".join(channels), args.format, args.activate_ro)
            except KeyboardInterrupt:
                pass


if __name__ == "__main__":
    main()
