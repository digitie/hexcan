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

    def diagnostic_frames(self, data, dlc, stamp_ns):
        if dlc != 8 or len(data) != 8:
            self.parts = []
            return None
        if data[:4] == bytes.fromhex("10126106"):
            self.parts = [data]
            self.start = self.previous = stamp_ns
            return None
        if (not self.parts or not self.previous <= stamp_ns <= self.start + 65_000_000
                or data[0] != 0x20 + len(self.parts)):
            self.parts = []
            return None
        self.parts.append(data)
        self.previous = stamp_ns
        if len(self.parts) == 3:
            frames = tuple(self.parts)
            self.parts = []
            return frames
        return None

    def feed(self, identifier, data, timestamp, dlc=None):
        dlc = len(data) if dlc is None else dlc
        if identifier == 0x593 and dlc == len(data) == 6:
            return "593 " + data.hex()
        if identifier == 0x7de:
            frames = self.diagnostic_frames(data, dlc, round(timestamp * 1e9))
            if frames:
                return "7DE " + b"".join(frames).hex()
        return None


def open_passive(can, args):
    if args.bitrate <= 0:
        raise ValueError("bitrate must be positive")
    if args.interface == "pcan":
        import uptime  # python-can uses boot time to convert PCAN timestamps to epoch
        from can.interfaces.pcan import basic
        if uptime.boottime() is None:
            raise RuntimeError("PCAN boot time unavailable")
        handle = basic.PCAN_CHANNEL_NAMES.get(args.channel)
        if handle is None or args.bitrate not in basic.PCAN_BITRATES:
            raise ValueError("unsupported PCAN channel or bitrate")
        api = basic.PCANBasic()

        def require(parameter, expected):
            status, value = api.GetValue(handle, parameter)
            if status != basic.PCAN_ERROR_OK or value != expected:
                raise RuntimeError(f"PCAN parameter {parameter.value:#x} could not be verified")

        require(basic.PCAN_CHANNEL_CONDITION, basic.PCAN_CHANNEL_AVAILABLE)
        # python-can 4.6.1 does not check SetValue's return in the PASSIVE setter.
        if api.SetValue(handle, basic.PCAN_LISTEN_ONLY, basic.PCAN_PARAMETER_ON) != basic.PCAN_ERROR_OK:
            raise RuntimeError("PCAN refused listen-only preset before initialization")
        require(basic.PCAN_LISTEN_ONLY, basic.PCAN_PARAMETER_ON)
        bus = can.Bus(interface="pcan", channel=args.channel, bitrate=args.bitrate,
                      state=can.BusState.PASSIVE, ignore_config=True)
        try:
            require(basic.PCAN_LISTEN_ONLY, basic.PCAN_PARAMETER_ON)
            require(basic.PCAN_MESSAGE_FILTER, basic.PCAN_FILTER_OPEN)
        except BaseException:
            bus.shutdown()
            raise
        return bus
    reply = subprocess.check_output(["ip", "-details", "-json", "link", "show", "dev", args.channel])
    device, = json.loads(reply)
    info = device["linkinfo"]
    settings = info["info_data"]
    modes = settings.get("ctrlmode", [])
    if (info["info_kind"] != "can" or "UP" not in device["flags"]
            or "LISTEN-ONLY" not in modes or "LOOPBACK" in modes or "FD" in modes
            or device.get("mtu") != 16 or settings.get("state") != "ERROR-ACTIVE"
            or settings.get("bittiming", {}).get("bitrate", settings.get("bittiming_bitrate")) != args.bitrate):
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
            line = capture.feed(msg.arbitration_id, bytes(msg.data), msg.timestamp, msg.dlc)
            if line:
                port.write((line + "\n").encode("ascii"))


if __name__ == "__main__":
    main()
