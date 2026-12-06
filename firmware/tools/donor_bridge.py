"""Passively forward donor CAN from a dedicated python-can adapter to COM3.
The serial link accepts complete 0x593 payloads and observed 0x7de response frames.
The adapter must be physically connected only to the donor CAN and configured
for its measured bitrate and silent operation before opening this program.
"""
import argparse
import json
import subprocess
import time


class DonorCapture:
    def __init__(self):
        self.parts = []
        self.start = 0
        self.previous = 0

    def feed(self, identifier, data, timestamp):
        if identifier == 0x593 and len(data) == 6:
            return "593 " + data.hex()
        if identifier != 0x7de:
            return None
        if len(data) != 8:
            self.parts = []
            return None
        if data[:4] == bytes.fromhex("10126106"):
            self.parts = [data]
            self.start = self.previous = timestamp
            return None
        if not self.parts or not self.previous <= timestamp <= self.start + 0.065 or data[0] != 0x20 + len(self.parts):
            self.parts = []
            return None
        self.parts.append(data)
        self.previous = timestamp
        if len(self.parts) == 3:
            line = "7DE " + b"".join(self.parts).hex()
            self.parts = []
            return line
        return None


def open_passive(can, args):
    if args.interface == "pcan":
        import uptime  # python-can uses boot time to convert PCAN timestamps to epoch
        if uptime.boottime() is None:
            raise RuntimeError("PCAN boot time unavailable")
        return can.Bus(interface="pcan", channel=args.channel, bitrate=args.bitrate,
                       state=can.BusState.PASSIVE, ignore_config=True)
    reply = subprocess.check_output(["ip", "-details", "-json", "link", "show", "dev", args.channel])
    device, = json.loads(reply)
    info = device["linkinfo"]
    settings = info["info_data"]
    if (info["info_kind"] != "can" or "UP" not in device["flags"]
            or "LISTEN-ONLY" not in settings.get("ctrlmode", [])
            or settings.get("bittiming", {}).get("bitrate") != args.bitrate):
        raise RuntimeError("donor SocketCAN must be UP with verified bitrate and LISTEN-ONLY")
    return can.Bus(interface="socketcan", channel=args.channel, ignore_config=True)


def main():
    import can
    import serial
    from serial.tools import list_ports

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--interface", choices=["pcan","socketcan"], required=True)
    parser.add_argument("--channel", required=True)
    parser.add_argument("--port", default="COM3")
    parser.add_argument("--bitrate", type=int, required=True)
    parser.add_argument("--log", required=True, help="new raw .asc capture, including unknown donor IDs")
    args = parser.parse_args()
    device = next((p for p in list_ports.comports() if p.device == args.port), None)
    if device is None or (device.serial_number or "").lower() != "d4:05:92:b7:54:7c":
        parser.error("USB port is not the commissioned donor gateway")
    capture = DonorCapture()
    with open(args.log, "x", encoding="ascii") as log, can.ASCWriter(log) as writer, \
            open_passive(can, args) as bus, serial.Serial(args.port,115200,timeout=0.2) as port:
        port.write(b"DONOR\n")
        for msg in bus:
            writer.on_message_received(msg)
            age = time.time() - msg.timestamp
            if abs(age) > 86400:
                raise RuntimeError("CAN timestamp is not epoch time; check adapter clock and uptime dependency")
            if (not msg.is_rx or msg.is_extended_id or msg.is_fd or msg.is_remote_frame
                    or msg.is_error_frame or not -0.05 <= age <= 0.25):
                continue
            line = capture.feed(msg.arbitration_id, bytes(msg.data), msg.timestamp)
            if line:
                port.write((line + "\n").encode("ascii"))


if __name__ == "__main__":
    main()
