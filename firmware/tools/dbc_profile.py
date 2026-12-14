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
    choices = {}
    for source in ([dbc] if isinstance(dbc,str) else dbc):
        current = None
        for line in source.removeprefix("\ufeff").splitlines():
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
            elif re.match(r"VAL_\s+\d+",line):
                m=re.fullmatch(r"VAL_\s+(\d+)\s+(\w+)\s+(.+);",line)
                if not m or (int(m[1]),m[2]) in choices:
                    raise ValueError("invalid VAL_")
                choices[int(m[1]),m[2]]=m[3].strip()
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
        multiplexers = [line for line in fields.values() if re.match(r"SG_\s+\w+\s+M\s*:",line)]
        field=fields.get(name,"")
        marker=re.match(r"SG_\s+\w+\s+m(\d+)\s*:",field)
        match=SIGNAL.fullmatch(re.sub(r"\s+(M|m\d+)\s*:", " :",field,count=1))
        if not match or len(multiplexers)>1:
            raise ValueError("unsupported signal: "+name)
        mux_bit=mux_width=mux_value=0
        if marker:
            mux=SIGNAL.fullmatch(re.sub(r"\s+M\s*:", " :",multiplexers[0])) if multiplexers else None
            if not mux or mux[4]!="1" or mux[5]!="+": raise ValueError("missing or unsupported M")
            mux_bit,mux_width,mux_value=int(mux[2]),int(mux[3]),int(marker[1])
            if not 1<=mux_width<=16 or mux_bit+mux_width>length*8 or mux_value>=1<<mux_width:
                raise ValueError("invalid multiplexor")
        start, width = int(match[2]), int(match[3])
        le, signed = match[4] == "1", match[5] == "-"
        scale, offset, low, high = map(float, match.groups()[5:9])
        if not 1 <= width <= 32 or not scale or low > high or not all(map(math.isfinite, (scale, offset, low, high))):
            raise ValueError("invalid width or physical conversion")
        bit = start
        for _ in range(width):
            if bit >= 8 * length:
                raise ValueError("outside frame")
            if mux_bit<=bit<mux_bit+mux_width:
                raise ValueError("selector overlaps signal")
            bit += 1 if le else (-1 if bit % 8 else 15)
        names={}
        values=choices.get((msg,name),"")
        while values:
            pair=re.match(r'(-?\d+)\s+"([A-Za-z0-9 _./-]{1,10})"(?:\s+|$)',values)
            if not pair or len(names)>=32:
                raise ValueError("unsupported enumeration")
            code=int(pair[1])
            if code in names or not -(1 << (width-1))*signed<=code<(1 << (width-int(signed))):
                raise ValueError("invalid enumeration code")
            names[code]=pair[2]
            values=values[pair.end():]
        enum="NULL"
        if names:
            enum="(const hexcan_choice_t[]){"+",".join(f'{{{k}LL,"{v}"}}' for k,v in names.items())+"}"
        rows.append(f'    {{"{label}", "{match[10]}", {ident}u, {ttl}u, {start}, {port}, {length}, {width}, '
                    f'{int(ide)}, {int(le)}, {int(signed)}, {scale}, {offset}, {low}, {high}, '
                    f'{mux_bit}, {mux_width}, {mux_value}, {len(names)}, {enum}}},')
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
    parser.add_argument("--extra",nargs="*",type=Path,default=[])
    args = parser.parse_args()
    output = generate([p.read_text(encoding="utf-8-sig") for p in [args.dbc,*args.extra]], json.loads(args.selection.read_text(encoding="utf-8")))
    args.output.write_text(output, encoding="utf-8")
