"""Two-board ESP-NOW, pressure/temperature and passive donor-ingress acceptance."""
import re
import time
import serial
from serial.tools import list_ports
from esptool.reset import HardReset, USBJTAGSerialReset


def open_board(name, mac):
    port = next((p for p in list_ports.comports() if p.device == name), None)
    if port is None or (port.serial_number or "").lower() != mac:
        raise RuntimeError(f"{name} does not match {mac}")
    return serial.Serial(name,115200,timeout=0.10)


def boot(port):
    USBJTAGSerialReset(port)()
    port.reset_input_buffer()
    HardReset(port,uses_usb=True)()


def wait(port, pattern, seconds=15, stable=False):
    regex = re.compile(pattern)
    deadline = time.monotonic()+seconds
    tail = []
    while time.monotonic()<deadline:
        line=port.readline().decode(errors="replace").strip()
        if stable and ("renew session" in line or "CANView online session=" in line):
            raise RuntimeError("Unexpected session restart during sustained telemetry: " + line)
        if line:
            tail=(tail+[line])[-6:]
        match=regex.search(line)
        if match:
            print(port.port, match.group(), flush=True)
            return match
    raise RuntimeError(f"{port.port} timeout {pattern}: {tail}")


def main():
    with open_board("COM4","d4:05:92:b6:b4:f0") as ui, open_board("COM3","d4:05:92:b7:54:7c") as tx:
        boot(ui)
        wait(ui,"Viewer ready")
        boot(tx)
        wait(tx,"USB ready")
        tx.write(b"MOCK\n")
        first=wait(ui,r"CANView online session=([0-9a-f]+)").group(1)
        wait(ui,r"quality=3 .*psi10=350,360,330,340 warn=0 missing=0 temp=22,23,24,25",stable=True)
        wait(ui,r"quality=3 .*psi10=350,360,280,340 warn=4 missing=0",stable=True)
        wait(ui,r"quality=3 .*psi10=350,360,330,0 warn=0 missing=8 temp=22,23,24,-128",stable=True)
        stale=wait(ui,r"quality=4 age_ms=(\d+)",stable=True).group(1)
        unavailable=wait(ui,r"quality=0 age_ms=(\d+)",stable=True).group(1)
        assert 2000<=int(stale)<3000 and 10000<=int(unavailable)<11000
        wait(ui,r"quality=3 .*psi10=350,360,330,340",stable=True)
        # One-sided reboots use the same commissioned binding and fresh sessions.
        boot(ui)
        wait(ui,"Viewer ready")
        second=wait(ui,r"CANView online session=([0-9a-f]+)").group(1)
        wait(ui,r"quality=3 ")
        boot(tx)
        wait(tx,"USB ready")
        third=wait(ui,r"CANView online session=([0-9a-f]+)").group(1)
        assert len({first,second,third})==3
        tx.write(b"593 000023242122\n")
        wait(ui,r"quality=1 .*raw=1 diag=0")
        tx.write(b"7DE 10126106B65F000021C6630000B354002200B05000003535\n")
        wait(ui,r"quality=1 .*psi10=364,396,358,352 .*temp=45,49,34,30 raw=0 diag=1")
        tx.write(b"593 000023242122\n")
        # Raw broadcast cannot immediately replace a fresh diagnostic reading.
        deadline=time.monotonic()+1
        while time.monotonic()<deadline:
            assert b"raw=1 diag=0" not in ui.readline()
        print("PASS encrypted pair, single-board restarts, fixture, stale/recovery, donor pressure and temperature",flush=True)


if __name__=="__main__":
    main()
