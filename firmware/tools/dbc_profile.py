"""Generate a bounded, fixed-layout integer signal table for HexCAN Display."""
import argparse
import json
import math
from pathlib import Path
import re

PORTS = ("A.HS1", "A.HS2", "A.FT", "B.HS1", "B.HS2", "B.FT")
NUMBER = r"([-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?)"
SIGNAL = re.compile(r'SG_\s+(\w+)\s*:\s*(\d+)\|(\d+)@([01])([+-])\s*'
                    rf'\(\s*{NUMBER}\s*,\s*{NUMBER}\s*\)\s*\[\s*{NUMBER}\s*\|\s*{NUMBER}\s*\]'
                    r'\s*"([A-Za-z0-9%./ _-]{0,8})"\s+[\w, ]+', re.ASCII)


def generate(dbc, selection):
    if not isinstance(selection, list) or not 1 <= len(selection) <= 8:
        raise ValueError("select 1..8 signals")
    messages = {}
    current = None
    for line in dbc.splitlines():
        line = line.strip()
        if re.match(r"BO_(?:\s|$)", line):
            match = re.fullmatch(r"BO_\s+(\d+)\s+(\w+)\s*:\s*(\d+)\s+\w+", line)
            if not match:
                raise ValueError(line)
            current, length = int(match[1]), int(match[3])
            if current in messages:
                raise ValueError("duplicate message")
            messages[current] = length, {}
        elif re.match(r"SG_(?:\s|$)", line):
            if current is None:
                raise ValueError("orphan signal")
            fields = messages[current][1]
            signal = re.match(r"SG_\s+(\w+)\b", line, re.ASCII)
            if not signal:
                raise ValueError(line)
            name = signal[1]
            if name in fields:
                raise ValueError("duplicate signal")
            fields[name] = line
        elif re.match(r"(SIG_VALTYPE_|SG_MUL_VAL_)\s+\d+", line):
            raise ValueError("float and multiplexing extensions are unsupported")

    rows, seen, ids, ports, formats = [], set(), [], 0, set()
    for entry in selection:
        if set(entry) != {"message", "signal", "port", "timeout_ms", "label"}:
            raise ValueError("unexpected selector keys")
        msg, name, ttl = entry["message"], entry["signal"], entry["timeout_ms"]
        label, port = entry["label"], PORTS.index(entry["port"])
        if type(msg) is not int or msg not in messages or type(ttl) is not int or not 1 <= ttl <= 60000:
            raise ValueError("invalid message or timeout")
        if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9 _-]{0,11}", label) or (msg, name, port) in seen:
            raise ValueError("bad label or duplicate selection")
        seen.add((msg, name, port))
        length, fields = messages[msg]
        ide = msg >= 0x80000000
        ident = msg - (0x80000000 if ide else 0)
        if not 0 <= ident <= (0x1fffffff if ide else 0x7ff) or length not in (*range(1, 9), 12, 16, 20, 24, 32, 48, 64):
            raise ValueError("invalid CAN ID or payload length")
        if length > 8 and port % 3 == 2:
            raise ValueError("FD on FT")
        match = SIGNAL.fullmatch(fields.get(name, ""))
        if not match or any(re.match(r"SG_\s+\w+\s+[mM]", field) for field in fields.values()):
            raise ValueError("missing or unsupported signal: " + name)
        start, width = int(match[2]), int(match[3])
        le, signed = match[4] == "1", match[5] == "-"
        scale, offset, low, high = map(float, match.groups()[5:9])
        if not 1 <= width <= 32 or not scale or low > high or not all(map(math.isfinite, (scale, offset, low, high))):
            raise ValueError("invalid width or physical conversion")
        bit = start
        for _ in range(width):
            if bit >= 8 * length:
                raise ValueError("outside frame")
            bit += 1 if le else (-1 if bit % 8 else 15)
        rows.append(f'    {{"{label}", "{match[10]}", {ident}u, {ttl}u, {start}, {port}, {length}, {width}, '
                    f'{int(ide)}, {int(le)}, {int(signed)}, {scale}, {offset}, {low}, {high}}},')
        ids.append(ident)
        ports |= 1 << port
        formats.add(2 if ide else 1)
    fmt = next(iter(formats)) if len(formats) == 1 else 0
    mask = 0x7ff if fmt == 1 else 0x1fffffff
    for ident in ids:
        mask &= ~(ident ^ ids[0])
    return ('#pragma once\n#include "hexcan_signals.h"\n'
            'static const hexcan_signal_t profile[] = {\n' + '\n'.join(rows) + '\n};\n'
            f'#define PROFILE_FILTER {{.ports={ports}, .format={fmt}, .id={ids[0] & mask}u, .mask={mask}u}}\n')


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("dbc", "selection", "output"):
        parser.add_argument(arg, type=Path)
    args = parser.parse_args()
    output = generate(args.dbc.read_text(encoding="utf-8"), json.loads(args.selection.read_text(encoding="utf-8")))
    args.output.write_text(output, encoding="utf-8")
