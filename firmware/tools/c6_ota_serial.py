"""Serve a signed .cvota file to a HexCAN ESP-NOW relay or a wired target."""
import argparse
from pathlib import Path
import re
import time

import serial


BOOT_WINDOW = re.compile(rb"^(?:\x1b\[[0-9;]*m)*(?:[A-Z] \([^)]+\) ota: )?(?:USB|OTA) service window:")


def send_line(port, data):
    line = data + b"\n"
    if port.write(line) != len(line):
        raise IOError("incomplete serial write")


def deployment_header(slot, uid, wired, target, live):
    if slot is None and uid is None:
        return b""
    if slot not in ("A", "B") or not uid or not re.fullmatch(r"[0-9a-fA-F]{24}", uid):
        raise ValueError("STM deployment requires --slot A|B and the 24-hex-digit UID from STM INFO")
    if not live or not ((wired and target is None) or (not wired and target == "controller")):
        raise ValueError("STM deployment requires --wired --live or --target controller")
    device = bytes.fromhex(uid)
    if device in (bytes(12), b"\xff" * 12):
        raise ValueError("invalid STM device UID")
    return b"HXSTM001" + slot.encode("ascii") + bytes(3) + device


def transfer(port, package, length, wired=False, target=None, live=False, slot=None, uid=None):
    if length <= 0:
        raise ValueError("empty update package")
    if live and not wired and target not in ("controller", "display"):
        raise ValueError("select the live controller or display target")
    header = deployment_header(slot, uid, wired, target, live)
    length += len(header)
    mode = b"WIRE" if wired else b"TX"
    command = b"OTA" + mode
    if live and not wired:
        command += b" " + target.encode("ascii")
    live_banner = b"HXLIVE WIRE" if wired else b"HXLIVE DEBUG"
    now = time.monotonic()
    deadline = now + 90
    started = False
    supplied = 0
    # A reset-on-open UART may consume a runtime selector in its 3 s boot window.
    # Permit one timed fallback. A fresh readiness banner also arms one retry.
    retry_at = now + 5 if live else None
    if live:
        send_line(port, command)
    while time.monotonic() < deadline:
        line = port.readline().strip()
        now = time.monotonic()
        if line.startswith(b"HXLOG "):
            print(line.decode("ascii", errors="replace"), flush=True)
        elif BOOT_WINDOW.match(line):
            if started:
                raise RuntimeError("Endpoint restarted. Check the target release before retrying.")
            if live:
                retry_at = now + 5
            else:
                send_line(port, command)
        elif live and line == live_banner:
            if started:
                raise RuntimeError("Live console restarted. Check the target release before retrying.")
            # An already-running console may have buffered this banner just before
            # HXREADY. Let the acknowledgment drain before repeating the selector.
            retry_at = now + 0.5
        elif line == b"HXREADY " + mode:
            if started:
                raise RuntimeError("Unexpected second session. Check the target release before retrying.")
            started = True
            retry_at = None
            send_line(port, str(length).encode("ascii"))
        elif line.startswith(b"HXREAD ") and started:
            match = re.fullmatch(rb"HXREAD (\d{1,10}) (\d{1,3})", line)
            if not match:
                raise ValueError("malformed source read request")
            offset, count = map(int, match.groups())
            if count < 1 or count > 48 or offset + count > length:
                raise ValueError("out-of-bounds source read request")
            if offset > supplied:
                raise ValueError("source read skipped unsupplied package bytes")
            block = header[offset:offset + count]
            if len(block) < count:
                package.seek(offset + len(block) - len(header))
                block += package.read(count - len(block))
            if len(block) != count:
                raise IOError("package changed during transfer")
            send_line(port, block.hex().encode("ascii"))
            end = offset + count
            if end // 65536 > supplied // 65536:
                print(f"{end}/{length} bytes served", flush=True)
            supplied = max(supplied, end)
            deadline = now + (180 if header and supplied == length else 90)
        elif line == (b"HXRESULT APPLIED" if header else b"HXRESULT STAGED"):
            if not started or supplied != length:
                raise RuntimeError("result before the complete package was supplied")
            return
        elif line.startswith(b"HXRESULT "):
            if not started:
                raise RuntimeError("result before ready")
            raise RuntimeError(line.decode("ascii", errors="replace"))
        if retry_at is not None and now >= retry_at and not port.in_waiting:
            retry_at = None
            send_line(port, command)
    raise TimeoutError("No update result. Check both service modes and the peer binding.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("package", type=Path)
    parser.add_argument("--port", required=True)
    parser.add_argument("--wired", action="store_true", help="install on the serial endpoint itself")
    parser.add_argument("--target", choices=("controller", "display"),
                        help="select a commissioned target from a running HexCAN Debug")
    parser.add_argument("--live", action="store_true", help="use the running Controller's configured service port")
    parser.add_argument("--usb-reset", action="store_true", help="reset a native C6 USB/JTAG relay or target")
    parser.add_argument("--slot", choices=("A", "B"), help="physical Controller slot reported by STM INFO")
    parser.add_argument("--uid", help="12-byte STM hardware UID in the exact hex order reported by STM INFO")
    args = parser.parse_args()
    live = args.live or args.target is not None
    if (args.target and args.wired) or (args.live and not args.wired) or (args.usb_reset and live):
        parser.error("choose a running Debug --target, a Controller --wired --live, or a boot service")
    try:
        deployment_header(args.slot, args.uid, args.wired, args.target, live)
    except ValueError as error:
        parser.error(str(error))
    with args.package.open("rb") as package, serial.Serial(args.port, 115200, timeout=0.4,
                                                           write_timeout=3) as port:
        if args.usb_reset:
            from esptool.reset import HardReset, USBJTAGSerialReset
            USBJTAGSerialReset(port)()
            port.reset_input_buffer()
            HardReset(port, uses_usb=True)()
        elif not live:
            print("Reset the serial endpoint to open its service window.", flush=True)
        transfer(port, package, package.seek(0, 2), args.wired, args.target, live, args.slot, args.uid)
    if args.slot:
        print(f"Controller reported APPLIED after ROM readback and application identification "
              f"on slot {args.slot}, UID {args.uid.lower()}.")
    else:
        print("Target verified and selected the image. Check the target's trial boot result.")


if __name__ == "__main__":
    main()
