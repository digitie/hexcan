"""Prepare HCP2 images and check commissioned boards without enabling CAN transmit."""
import argparse
from contextlib import ExitStack
from pathlib import Path
import hashlib
import json
import subprocess
import sys
import time
from commission_pair import ROLES, station_mac

MODELS = {
    "controller": ("hexcan-base-c6-h4-spi-irq", "hexcan-base-c6-h4-park"),
    "display": ("ws-c6-tpms-viewer-v2",),
    "debug": ("hexcan-debug-m5stack-nanoc6","hexcan-debug-xiao-esp32c6")
}


def identities(ports):
    from serial.tools.list_ports import comports
    devices={p.device: p for p in comports()}
    macs={}
    for role, port in ports.items():
        p=devices.get(port)
        if not p or (p.vid,p.pid)!=(0x303a,0x1001) or not p.serial_number:
            raise ValueError(f"check native USB Serial/JTAG on {port}")
        macs[role]=station_mac(p.serial_number).hex()
    if len(set(macs.values()))!=3:
        raise ValueError("three distinct boards required")
    return macs


def prepare(directory, macs):
    cmd=[sys.executable,str(Path(__file__).with_name("commission_pair.py")),str(directory)]
    for role,mac in macs.items():
        cmd.extend(["--"+role+"-mac",mac])
    subprocess.run(cmd,check=True)
    manifest={r:dict(mac=macs[r],sha256=hashlib.sha256((directory/(r+".bin")).read_bytes()).hexdigest())
              for r in ROLES}
    (directory/"station.json").write_text(json.dumps(manifest,indent=2),encoding="utf-8")


def verify(role, macs, line, fixture):
    parts=line.split()
    if not parts or parts[0]!="HXINFO":
        raise ValueError("incomplete INFO")
    fields=dict(x.split("=",1) for x in parts[1:])
    allowed=MODELS[role]
    if fixture and role=="controller":
        allowed=("ws-c6-tpms-mock-v2",)
    expected="c6-16m-ab4m-v1" if role=="display" or (role=="controller" and fixture) else "c6-4m-service-v1"
    if (len(fields)!=len(parts)-1 or fields["board"] not in allowed or fields["layout"]!=expected
            or fields["role"]!=str(ROLES.index(role)+1) or station_mac(fields["mac"]).hex()!=macs[role]
            or fields["confirmed"]!="1" or fields["nodes"]!=",".join(macs[r] for r in ROLES)
            or int(fields["release"])<1 or fields["trust"]!="1" or fields["err"]!="0"
            or fields["slot"] not in ("factory","ota_0","ota_1") or int(fields["stk"])<512):
        raise ValueError(f"{role} identity or health mismatch: {line}")
    return fields


def inspect(ports, macs, fixture):
    import serial
    result={}
    with ExitStack() as stack:
        devices={}
        for role,name in ports.items():
            p=serial.Serial(None,115200,timeout=.15,write_timeout=1)
            p.dtr=p.rts=False
            p.port=name
            devices[role]=stack.enter_context(p)
            p.reset_input_buffer()
        for role,p in devices.items():
            for attempt in range(4):
                p.write(b"INFO\n")
                end=time.monotonic()+2
                while time.monotonic()<end:
                    line=p.readline(384).decode("ascii",errors="replace").strip()
                    if line.startswith("HXINFO "):
                        result[role]=verify(role,macs,line,fixture)
                        break
                if role in result:
                    break
            else:
                raise TimeoutError(role)
        debug=devices["debug"]
        debug.reset_input_buffer()
        live=set()
        end=time.monotonic()+18
        while time.monotonic()<end:
            parts=debug.readline(384).decode("ascii",errors="replace").split()
            if len(parts)<6 or parts[0]!="HXLOG" or parts[4]!="event=6":
                continue
            name=parts[1].lower()
            if name in ("display","controller") and parts[5]=="value="+result[name]["release"]:
                live.add(name)
            if len(live)==2:
                return dict(fixture=fixture,devices=result,heartbeats=sorted(live))
        raise TimeoutError("peer heartbeat mismatch")


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action",choices=["prepare","inspect"])
    for role in ROLES:
        parser.add_argument("--"+role,required=True)
    parser.add_argument("--fixture",action="store_true",help="expect a mock Controller")
    parser.add_argument("--directory",type=Path,help="new private directory for prepare")
    args=parser.parse_args()
    ports={r:getattr(args,r) for r in ROLES}
    macs=identities(ports)
    if args.action=="prepare":
        if not args.directory:
            parser.error("--directory required")
        prepare(args.directory,macs)
    else:
        print(json.dumps(inspect(ports,macs,args.fixture),indent=2))
