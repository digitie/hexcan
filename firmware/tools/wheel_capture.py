"""Record all frames from a dedicated listen-only Classic CAN channel and mark wheel turns."""
import argparse
import json
import math
from pathlib import Path
import queue
import signal
import sys
import threading
import time

from donor_bridge import open_passive

WHEELS = ("FL", "FR", "RL", "RR")
FORMAT = "hexcan-wheel-v1"


def write_record(file, kind, **fields):
    file.write(json.dumps({"kind": kind, **fields}, separators=(",", ":"), allow_nan=False) + "\n")


def read_commands(commands):
    for line in sys.stdin:
        command = line.strip()
        commands.put((time.monotonic_ns(), command))
        if command == "quit":
            return


class Markers:
    def __init__(self):
        self.active = None

    def command(self, text, stamp, file):
        words = text.split()
        if len(words) == 3 and words[0] == "begin":
            wheel, direction = words[1:]
            if wheel in WHEELS and direction in ("forward", "reverse") and self.active is None:
                self.active = (wheel, direction, stamp)
                return
        if len(words) == 2 and words[0] == "end" and self.active:
            turns = float(words[1])
            if math.isfinite(turns) and turns > 0 and stamp > self.active[2]:
                wheel, direction, start = self.active
                write_record(file, "turn", wheel=wheel, direction=direction, turns=turns,
                             start_ns=start, end_ns=stamp)
                self.active = None
                return
        raise ValueError("use begin FL|FR|RL|RR forward|reverse, then end <positive turns>")


def record(bus, file, commands):
    markers = Markers()
    count = 0
    last_flush = time.monotonic()
    last_status = last_flush
    reason = "quit"
    try:
        while True:
            try:
                stamp, text = commands.get_nowait()
            except queue.Empty:
                pass
            else:
                if text in ("quit", "interrupt"):
                    reason = text
                    break
                try:
                    markers.command(text, stamp, file)
                    print("OK", text, flush=True)
                except ValueError as error:
                    print(error, file=sys.stderr, flush=True)
            msg = bus.recv(0.05)
            if msg is not None:
                observed = time.monotonic_ns()
                write_record(file, "frame", host_ns=observed, host_epoch_ns=time.time_ns(),
                             bus_ns=round(msg.timestamp * 1e9),
                             id=msg.arbitration_id, dlc=msg.dlc, data=msg.data.hex(),
                             rx=msg.is_rx, ext=msg.is_extended_id, fd=msg.is_fd,
                             rtr=msg.is_remote_frame, error=msg.is_error_frame)
                count += 1
            if time.monotonic() - last_flush >= 1:
                file.flush()
                last_flush = time.monotonic()
                if last_flush - last_status >= 5:
                    print(f"Recorded {count} frames", file=sys.stderr, flush=True)
                    last_status = last_flush
    except KeyboardInterrupt:
        reason = "interrupt"
    if markers.active:
        print("Open turn was not scored:", markers.active[:2], file=sys.stderr)
    write_record(file, "end", frames=count, reason=reason, unfinished_turn=markers.active)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path, help="new JSONL file")
    parser.add_argument("--interface", choices=("pcan", "socketcan"), required=True)
    parser.add_argument("--channel", required=True)
    parser.add_argument("--bitrate", type=int, required=True)
    parser.add_argument("--specimen", required=True, help="donor, receiver ID/label reference and tap")
    args = parser.parse_args()
    import can
    with open_passive(can, args) as bus, args.log.open("x", encoding="utf-8") as file:
        write_record(file, "session", format=FORMAT, source="donor-can", interface=args.interface,
                     channel=args.channel, bitrate=args.bitrate, specimen=args.specimen,
                     bus_clock="python-can backend timestamp, epoch ns",
                     marker_clock="host monotonic ns; frame arrival after recv",
                     opened_epoch_ns=time.time_ns())
        file.flush()
        print("Recording all IDs. Commands: begin FL forward | end 3 | quit", flush=True)
        commands = queue.SimpleQueue()
        threading.Thread(target=read_commands, args=(commands,), daemon=True).start()
        # Finish the current record before closing the session on console Ctrl+C.
        previous = signal.signal(signal.SIGINT, lambda *_: commands.put((time.monotonic_ns(), "interrupt")))
        try:
            record(bus, file, commands)
        finally:
            signal.signal(signal.SIGINT, previous)


if __name__ == "__main__":
    main()
