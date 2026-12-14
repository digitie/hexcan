"""Stream a gateway_capture JSONL file into a host-only monitor. No bus output."""
import argparse
import json
import time
from collections import Counter
from pathlib import Path
from gateway_capture import parse_record


def validated(r):
    if r["type"]=="loss":
        return parse_record("HXLOSS {session} {generation} {port} {controller_lost} {stm_rx_lost} "
                            "{stm_tx_lost} {cross_slot_dropped} {slot_tx_refused}".format(**r))
    if r["type"]!="frame" or r["direction"] not in ("rx","tx"):
        raise ValueError("unknown record")
    flags=0
    for i,key in enumerate(("extended","rtr","fd","brs","esi")):
        if type(r[key]) is not bool:
            raise ValueError("invalid flag")
        flags|=int(r[key])<<i
    row=parse_record("HXFRAME {session} {sequence} {generation} {controller_us} {stm_us} {port} "
                     "{flags:x} {origin} {id:x} {length} {payload}".format(**r,flags=flags,
                     origin=int(r["direction"]=="tx"),payload=r["data"] or "-"))
    if row!=r:
        raise ValueError("record mismatch")
    return row


def replay(lines, speed, emit):
    start = time.monotonic()
    first = prev = None
    counts=Counter()
    loss={}
    gaps=0
    marker=None
    session=None
    for line in lines:
        r=json.loads(line)
        if r["type"]=="gap":
            if marker or not prev or prev["sequence"]!=r["previous"] or prev["session"]!=r["session"] or \
                    not 0<r["lost"]<2**31 or (r["next"]-r["previous"]-1)%2**32!=r["lost"]:
                raise ValueError("invalid gap")
            marker=r
            continue
        r=validated(r)
        if session is None:
            session=(r["session"],r["generation"])
        elif (r["session"],r["generation"])!=session:
            raise ValueError("mixed recording sessions")
        if r["type"]=="loss":
            loss[r["port"]]=r
            continue
        if marker and marker["next"]!=r["sequence"]:
            raise ValueError("missing frame after gap")
        marker=None
        if first is None:
            first=r
        if prev:
            delta=(r["sequence"]-prev["sequence"])%2**32
            if not 0<delta<2**31 or r["controller_us"]<prev["controller_us"]:
                raise ValueError("reordered capture")
            gaps+=delta-1
        elapsed=(r["controller_us"]-first["controller_us"])/1e6
        if speed:
            time.sleep(max(0,start+elapsed/speed-time.monotonic()))
        emit(r)
        key=f"{r['port']} {r['direction']} {'X' if r['extended'] else 'S'}{r['id']:x}"
        if len(counts)>=4096 and key not in counts:
            key="overflow"
        counts[key]+=1
        prev=r
    if marker:
        raise ValueError("incomplete gap")
    if first is None:
        raise ValueError("empty capture")
    return dict(seconds=elapsed,counts=dict(counts),gaps=gaps,last_loss=loss)


if __name__=="__main__":
    import math
    import sys
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("file",type=Path)
    parser.add_argument("--speed",type=float,default=0,help="0 = maximum, 1 = original")
    parser.add_argument("--summary",action="store_true")
    args=parser.parse_args()
    if not math.isfinite(args.speed) or args.speed<0:
        parser.error("invalid speed")
    with args.file.open(encoding="utf-8") as stream:
        report=replay(stream,args.speed,lambda r: None if args.summary else print(json.dumps(r),flush=True))
        print(json.dumps(report),file=sys.stderr)
