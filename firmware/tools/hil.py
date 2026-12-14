"""HexCAN host regression or a passive dual-slot bench smoke test."""
import argparse
import json
from pathlib import Path
import re
import subprocess
import time
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
PORTS = {s + "." + p for s in "AB" for p in ("HS1", "HS2", "FT")}


def validate(lines):
    rows = {}
    losses = {}
    for line in lines:
        if not line.startswith("HXGW "):
            continue
        _, kind, key, *items = line.split()
        if kind not in ("SLOT", "PORT", "HEALTH", "QUEUE", "TXQ"):
            continue
        if (kind, key) in rows:
            raise ValueError("duplicate " + key)
        rows[kind, key] = dict(item.split("=", 1) for item in items)
        if len(rows[kind, key]) != len(items):
            raise ValueError("duplicate field")
    generations = set()
    for s in "AB":
        slot, health, tx = (rows[k, s] for k in ("SLOT", "HEALTH", "TXQ"))
        generations.add(int(slot["generation"]))
        if any(slot[k] != "1" for k in ("online", "supported", "active")) or \
                int(health["stack_free"]) < 512 or health["first"] != "0" or \
                any(slot[k] != "0" for k in ("dropped", "refused")) or \
                any(tx[k] != "0" for k in ("full", "expired", "queued")):
            raise ValueError("slot " + s)
    if len(generations) != 1 or min(generations) <= 0:
        raise ValueError("generation mismatch")
    for name in PORTS:
        port, queue = rows["PORT", name], rows["QUEUE", name]
        if not re.fullmatch(r"(LOCKED|SCANNING)/RO/(CLASSIC|FD|BRS|AUTO)/[0-9]+/[0-9]+", port["actual"]) or \
                any(port[k] != "0" for k in ("tx_lost", "tx")) or \
                any(queue[k] != "0" for k in ("full", "evicted", "expired", "tx_full", "tx_expired")):
            raise ValueError(name)
        losses[name] = (int(port["rx_lost"]), int(queue["bus_lost"]))
    return generations.pop(), losses


def bench(args, report):
    if not args.controller or not args.debug or args.controller == args.debug:
        raise ValueError("distinct --controller and --debug ports required")
    import serial

    def connect(name):
        port = serial.Serial(baudrate=115200, timeout=0.2, write_timeout=1)
        port.port = name
        port.dtr = port.rts = False
        port.open()
        port.reset_input_buffer()
        return port

    with connect(args.controller) as base, connect(args.debug) as debug:
        report["hardware"] = "failed"
        def snapshot():
            base.write(b"GW STATUS\n")
            lines = []
            end = time.monotonic() + 8
            while time.monotonic() < end:
                line = base.readline(512).decode("ascii", errors="replace").strip()
                if line.startswith("HXGW FILTER B.FT "):
                    break
                if line.startswith("HXGW "):
                    lines.append(line)
            else:
                raise TimeoutError("incomplete status")
            return lines

        lines = snapshot()
        start = time.monotonic()
        report["status"] = lines
        report["generation"], baseline = validate(lines)
        debug.reset_input_buffer()
        debug.write(b"HEALTH\n")
        sources = set()
        end = time.monotonic() + 16
        while time.monotonic() < end:
            line = debug.readline(512).decode("ascii", errors="replace").strip()
            if line.startswith("HXHEALTH "):
                if not re.search(r" err=0 rst=\d+$", line):
                    raise ValueError("Debug health")
                sources.add("Debug")
            match = re.match(r"HXLOG (Controller|Display) seq=\d+ ms=\d+ event=\d+ value=\d+ mem=", line)
            if match:
                if not re.search(r" err=0 rst=\d+$", line):
                    raise ValueError(match[1] + " health")
                sources.add(match[1])
            if len(sources) == 3:
                time.sleep(max(0, start + 11 - time.monotonic()))
                report["final"] = snapshot()
                if validate(report["final"]) != (report["generation"], baseline):
                    raise ValueError("generation or loss counters changed")
                report["sources"] = sorted(sources)
                report["hardware"] = "passed"
                return
        raise TimeoutError("health sources seen: " + str(sorted(sources)))


def host(out, report):
    cases = report["tests"] = []
    for name in ("tests/canview", "stm32-addon/tests"):
        build = out / name
        xml = build / "results.xml"
        subprocess.run(["cmake", "-S", ROOT / name, "-B", build, "-DCMAKE_BUILD_TYPE=Debug"], check=True)
        subprocess.run(["cmake", "--build", build, "--parallel", "4"], check=True)
        xml.unlink(missing_ok=True)
        result = subprocess.run(["ctest", "--test-dir", build, "--output-on-failure",
                                 "--timeout", "150", "--no-tests=error", "--output-junit", xml])
        cases.extend(dict(test.attrib) for test in ET.parse(xml).iter("testcase"))
        result.check_returncode()
    required = {"espnow-security", "stm32_six_channel_load", "stm32_gateway_fault_recovery",
                "controller_slot_inventory", "controller_can_filter_capture", "espnow_stream", "hil_verdict", "six_hil", "stream_mac",
                "signal_decode", "dbc_profile"}
    missing = required - {t["name"] for t in cases if t["status"] == "run"}
    if missing:
        raise ValueError("missing tests: " + str(missing))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("host", "hardware"))
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--controller")
    parser.add_argument("--debug")
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(exist_ok=True, parents=True)
    report = {"mode": args.mode, "hardware": "not_run", "passed": False}
    try:
        if args.mode == "host":
            host(out, report)
        else:
            bench(args, report)
        report["passed"] = True
    except Exception as error:
        report["error"] = str(error)
        raise
    finally:
        (out / (args.mode + ".json")).write_text(json.dumps(report, indent=2), encoding="utf-8")


if __name__ == "__main__":
    main()
