"""Run the four donor-input cases on COM3. Observations come from its USB sink."""
import re
import time

from bench import boot, open_board, wait


# Identical synthetic source trace for each case. The last two bits of speed
# words and the pulse checksum byte are opaque test patterns, not ECU vectors.
TRACE = (
    ("387", "FFFFFFF6", "0000000000A5"),
    ("386", "FFFFFFF6", "0000000000000000"),
    ("387", "00000000", "FE017EA4E41B"),
    ("386", "00000000", "23C15682458312C4"),
    ("387", "0000000A", "020681A8E45E"),
    ("386", "0000000A", "2441570246031384"),
)
EXPECTED_IDS = {"NONE": set(), "PULSE": {"387"}, "SPEED": {"386"}, "BOTH": {"386", "387"}}


def observation(port, timeout):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        line = port.readline().decode(errors="replace")
        match = re.search(r"ingress: (WHEEL .*?|Source [A-Z]+)(?:\x1b\[0m)?\s*$", line)
        if match:
            return match[1]
    return None


def check(port, command, expected):
    port.write(command + b"\n")
    actual = observation(port, 3)
    if actual != expected:
        raise RuntimeError(f"{command!r}: expected {expected!r}, got {actual!r}")


def frame(port, item, enabled):
    can_id, timestamp, payload = item
    expected = (f"WHEEL OUT {can_id} {len(payload)//2} {payload}" if enabled
                else f"WHEEL DROP {can_id}")
    check(port, f"WFRAME {can_id} {timestamp} {payload}".encode(), expected)


def main():
    with open_board("COM3", "d4:05:92:b7:54:7c") as port:
        boot(port)
        wait(port, "USB ready")
        try:
            frame(port, TRACE[0], False)
            frame(port, TRACE[1], False)
            for mode, enabled in EXPECTED_IDS.items():
                check(port, f"WHEEL {mode}".encode(), f"WHEEL MODE {mode}")
                for item in TRACE:
                    frame(port, item, item[0] in enabled)
                print(f"PASS {mode}: {3*len(enabled)}/6 byte-exact virtual donor outputs")

            for item in TRACE[-2:]:
                frame(port, item, False)  # duplicate timestamp, each ID
            frame(port, TRACE[2], False)  # backwards
            check(port, b"WFRAME 387 00000014 FE017EA4E41B0000", "WHEEL ERROR payload")
            # Published Casper bus 0 samples. Its eight-byte pulse frame conflicts
            # with the six-byte donor candidate. Dropping bytes 6/7 is forbidden.
            check(port, b"WFRAME 387 00000014 0426F77B00A00400", "WHEEL ERROR payload")
            frame(port, ("386", "00000014", "238A234A108A1B8A"), True)
            check(port, b"WFRAME 386 00000014 FE017EA4E41B", "WHEEL ERROR payload")
            check(port, b"WFRAME 387 00000014 FE017EA4E41X", "WHEEL ERROR payload")
            check(port, b"WFRAME 387 0000001X FE017EA4E41B", "WHEEL ERROR time")
            check(port, b"WFRAME 388 00000014 FE017EA4E41B", "WHEEL ERROR id")
            check(port, b"WHEEL BOTH\0extra", "WHEEL ERROR invalid line; selected NONE")
            for can_id, _, payload in TRACE[-2:]:
                frame(port, (can_id, "0000001E", payload), False)
            check(port, b"WHEEL BOTH", "WHEEL MODE BOTH")
            check(port, b"WHEEL " + b"X"*70, "WHEEL ERROR invalid line; selected NONE")
            frame(port, TRACE[0], False)
            check(port, b"WHEEL BOTH", "WHEEL MODE BOTH")
            check(port, b"WHEEL UNKNOWN", "WHEEL ERROR mode; selected NONE")
            frame(port, TRACE[1], False)
            for source in ("MOCK", "DONOR"):
                check(port, b"WHEEL BOTH", "WHEEL MODE BOTH")
                frame(port, TRACE[0], True)
                check(port, source.encode(), f"Source {source}")
                frame(port, TRACE[1], False)
            check(port, b"WHEEL BOTH", "WHEEL MODE BOTH")
            frame(port, TRACE[0], True)
            if observation(port, 0.4) is not None:
                raise RuntimeError("Unsolicited wheel event during idle")
            boot(port)
            wait(port, "USB ready")
            frame(port, TRACE[1], False)
            print("PASS independent schedules, wrap, invalid inputs, idle, source change and reset")
        finally:
            check(port, b"DONOR", "Source DONOR")


if __name__ == "__main__":
    main()
