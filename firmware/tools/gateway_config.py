"""Export and restore an editable HexCAN draft over the Controller USB console."""
import argparse
import json
import time
import zlib
from pathlib import Path


def validate(data):
    if data[:2] not in (b"G\x01",b"G\x02",b"G\x03") or len(data)!=(146,147,423)[data[1]-1]:
        raise ValueError("invalid profile version or length")


def envelope(data):
    validate(data)
    return dict(format="HexCAN-GW",version=data[1],crc=f"{zlib.crc32(data):08x}",payload=data.hex())


def decode(obj):
    raw = bytes.fromhex(obj["payload"])
    if envelope(raw)!=obj:
        raise ValueError("profile CRC or metadata mismatch")
    return raw


def command(port, line):
    payload = ("GW PROFILE "+line+"\n").encode()
    if port.write(payload)!=len(payload):
        raise IOError("short write")
    end = time.monotonic()+4
    result=[]
    while time.monotonic()<end:
        msg=port.readline(256).decode("ascii",errors="replace").strip()
        if msg.startswith("HXPROFILE "):
            if msg=="HXPROFILE OK":
                return result
            if msg=="HXPROFILE REFUSED":
                raise ValueError(msg)
            result.append(msg.split()[1:])
    raise TimeoutError(line.split()[0])


def export(port):
    header,*rows=command(port,"EXPORT")
    data=bytearray()
    for kind,offset,block in rows:
        if kind!="DATA" or int(offset)!=len(data):
            raise ValueError("out of order")
        data.extend(bytes.fromhex(block))
    if header!=["BEGIN",str(len(data)),f"{zlib.crc32(data):08x}"]:
        raise ValueError("incomplete export")
    return envelope(bytes(data))


def restore(port,obj):
    raw=decode(obj)
    command(port,f"BEGIN {len(raw)} {obj['crc']}")
    for i in range(0,len(raw),32):
        command(port,f"DATA {i} {raw[i:i+32].hex()}")
    command(port,"FINISH")
    active=decode(export(port))
    if active[2:len(raw)]!=raw[2:]:
        raise ValueError("draft readback mismatch")


if __name__=="__main__":
    import serial
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("operation",choices=("export","import"))
    parser.add_argument("--port",required=True)
    parser.add_argument("file",type=Path)
    args=parser.parse_args()
    port=serial.Serial(None,115200,timeout=.2,write_timeout=2)
    port.port=args.port
    port.dtr=port.rts=False
    with port:
        port.reset_input_buffer()
        if args.operation=="export":
            result=export(port)
            with args.file.open("x",encoding="utf-8") as dest:
                json.dump(result,dest,indent=2)
        else:
            restore(port,json.loads(args.file.read_text(encoding="utf-8")))
            print("Draft imported. Review GW STATUS before GW APPLY or GW SAVE.")
