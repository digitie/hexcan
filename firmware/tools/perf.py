"""Compare two GW STATUS snapshots. Times are Controller uptime."""
import json
from pathlib import Path
import argparse
from gateway_capture import PORTS


def rows(lines):
    result = {}
    for line in lines:
        fields = line.split()
        if len(fields) >= 4 and fields[0] == "HXGW" and fields[1] in ("PERF", "PORT", "SLOT", "FILTER"):
            key = tuple(fields[1:3])
            record = dict(item.split("=", 1) for item in fields[3:])
            if key in result or len(record) != len(fields)-3:
                raise ValueError("duplicate row or field")
            result[key] = record
    return result


def delta(old, new):
    if not 0 <= int(old) <= 0xffffffff or not 0 <= int(new) <= 0xffffffff:
        raise ValueError("invalid counter")
    return (int(new)-int(old)) % (1 << 32)


def percentile(bins, percent):
    if len(bins) != 8:
        raise ValueError("wrong histogram length")
    if not sum(bins):
        return None
    count = 0
    for i, value in enumerate(bins):
        count += value
        if count * 100 >= sum(bins) * percent:
            return 500 << i if i < 7 else ">32000"


def compare(before, after):
    a, b = rows(before), rows(after)
    out = {}
    for slot in "AB":
        first, last = a["SLOT", slot], b["SLOT", slot]
        if first["active"] != "1" or last["active"] != "1" or \
                first["generation"] != last["generation"] or not int(last["generation"]):
            raise ValueError("inactive or changed generation")
        x, y = a["PERF", slot], b["PERF", slot]
        if x["boot"] != y["boot"]:
            raise ValueError("controller restarted")
        seconds = (int(y["us"])-int(x["us"]))/1e6
        if not 0 < seconds < 86400 or x["size"] != y["size"]:
            raise ValueError("invalid time window or SPI size")
        rate = delta(x["blocks"],y["blocks"])*int(y["size"])*8/seconds
        bins = [delta(u,v) for u,v in zip(x["bins"].split(","), y["bins"].split(","), strict=True)]
        out[slot] = dict(spi_bps=rate, spi_24MHz_pct=rate/240000,
                         route_us_upper={k:percentile(bins,k) for k in (50,95,99)})
        for port in sorted(p for p in PORTS if p.startswith(slot)):
            p, q = a["PORT",port], b["PORT",port]
            diff = {k:delta(p[k],q[k]) for k in ("rx","tx","rx_lost","tx_lost")}
            excluded = delta(a["FILTER",port]["filtered"], b["FILTER",port]["filtered"])
            out[port] = dict(rx_fps=diff["rx"]/seconds, tx_fps=diff["tx"]/seconds,
                             rx_lost=diff["rx_lost"], tx_lost=diff["tx_lost"],
                             filtered=excluded, filtered_per_rx=excluded/diff["rx"] if diff["rx"] else None)
    return out


def estimated_us(frame, nominal, data):
    """Approximate captured bus time without dynamic stuff bits or error frames."""
    payload = 0 if frame["rtr"] else 8*frame["length"]
    extra = 20 if frame["extended"] else 0
    if not frame["fd"]:
        return (47 + extra + payload)*1e6/nominal
    fast = data if frame["brs"] else nominal
    return (30+extra)*1e6/nominal + (payload + (32 if payload<=128 else 37))*1e6/fast


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("first",type=Path)
    parser.add_argument("last",type=Path)
    parser.add_argument("--capture",type=Path)
    args=parser.parse_args()
    start,end=[p.read_text(encoding="utf-8").splitlines() for p in (args.first,args.last)]
    result=compare(start,end)
    if args.capture:
        a,b=rows(start),rows(end)
        with args.capture.open(encoding="utf-8") as stream:
            for line in stream:
                f=json.loads(line)
                if f["type"]!="frame":
                    continue
                name=f["port"]
                slot=name[0]
                t0,t1=int(a["PERF",slot]["us"]),int(b["PERF",slot]["us"])
                if t0<=f["controller_us"]<t1 and f["generation"]==int(b["SLOT",slot]["generation"]):
                    mode=b["PORT",name]["actual"]
                    if mode!=a["PORT",name]["actual"] or not mode.startswith("LOCKED/"):
                        raise ValueError("unstable timing")
                    row=result[name]
                    row["captured_load_pct"]=row.get("captured_load_pct",0)+100*estimated_us(
                        f,*map(int,mode.split("/")[-2:]))/(t1-t0)
    print(json.dumps(result, indent=2))
