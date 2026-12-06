"""Windows 11 C6 HIL with a currently idle WLAN interface and the target's USB cable."""
from contextlib import closing
import argparse
import ctypes
import http.client
import uuid
import re
import socket
import struct
import subprocess
import tempfile
import time
from pathlib import Path
from xml.sax.saxutils import escape

import serial
from serial.tools import list_ports
from esptool.reset import HardReset, USBJTAGSerialReset

BOARDS = {"viewer": ("d4:05:92:b6:b4:f0", "ws-c6-tpms-viewer-v2"),
          "mock": ("d4:05:92:b7:54:7c", "ws-c6-tpms-mock-v2")}


def boot(port):
    USBJTAGSerialReset(port)()
    port.reset_input_buffer()
    HardReset(port, uses_usb=True)()


def wait_line(port, pattern, seconds=25):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        match = re.search(pattern, port.readline().decode("ascii", errors="replace"))
        if match:
            return match
    raise RuntimeError(f"USB timeout waiting for {pattern}")


def wlan(*args):
    result = subprocess.run(["netsh", "wlan", *args], capture_output=True, timeout=10)
    if result.returncode:
        # Callers never pass a PSK on the CLI or query profiles with key=clear.
        detail = (result.stdout + result.stderr).decode("mbcs", errors="replace").strip()
        detail = re.sub(r"[0-9a-fA-F]{32,}", "[redacted]", detail)
        raise RuntimeError(f"netsh wlan {args[0]} ({result.returncode}): {detail[:500]}")
    return result.stdout


def scan(interface):
    adapters = wlan("show", "interfaces").decode("mbcs", errors="replace")
    # GUID lines immediately follow the corresponding adapter name and description.
    block = re.search(r"(?m)^ +[^:\r\n]+: " + re.escape(interface) +
                      r" *\r?$[\s\S]*?([0-9a-fA-F-]{36})", adapters)
    if not block:
        raise RuntimeError(f"Could not resolve WLAN interface {interface!r}")
    api = ctypes.windll.wlanapi
    handle = ctypes.c_void_p()
    version = ctypes.c_uint32()
    result = api.WlanOpenHandle(2, None, ctypes.byref(version), ctypes.byref(handle))
    if result:
        raise OSError(result, "WlanOpenHandle")
    try:
        guid = (ctypes.c_ubyte * 16).from_buffer_copy(uuid.UUID(block[1]).bytes_le)
        result = api.WlanScan(handle, ctypes.byref(guid), None, None, None)
        if result == 5:
            # Windows may permit netsh discovery while blocking direct WLAN API location access.
            wlan("show", "networks", "mode=bssid", f"interface={interface}")
        elif result:
            raise OSError(result, "WlanScan")
    finally:
        api.WlanCloseHandle(handle, None)


def wlan_address(interface):
    result = subprocess.run(["netsh", "interface", "ipv4", "show", "addresses", f"name={interface}"],
                            capture_output=True, timeout=5, check=True)
    for address in re.findall(rb"\b192\.168\.4\.([0-9]{1,3})\b", result.stdout):
        if 1 < int(address) < 255:
            return "192.168.4." + address.decode()
    return None


def request(source, method, path, data=None, declared_length=None, timeout=90):
    headers = {"Content-Type": "application/octet-stream", "X-HexCAN-Update": "CVOTA002"} if data else {}
    if declared_length is not None:
        headers["Content-Length"] = str(declared_length)
    with closing(http.client.HTTPConnection("192.168.4.1", timeout=timeout, source_address=(source, 0))) as conn:
        conn.request(method, path, body=data, headers=headers)
        resp = conn.getresponse()
        return resp.status, resp.read()


def test(port, board, interface, package, sequence, reject, rollback, profile_scope, interrupt_write):
    boot(port)
    window = wait_line(port, r"board=(\S+) slot=(\S+) release=(\d+)")
    original_slot = window[2]
    original_sequence = int(window[3])
    if window[1] != board or sequence <= original_sequence:
        raise RuntimeError("Expected original board running an older release")
    wait_line(port, r"USB service window")
    port.write(b"OTA\n")
    ap = wait_line(port, r"OTA_AP ssid=(HexCAN-[0-9A-F]{6}-[0-9a-f]{4}) password=([0-9a-f]{32})")
    name, password = ap[1], ap[2]
    # Windows native WLAN validates the profile/SSID pair. Each service boot gets a fresh
    # SSID; refuse to touch a profile left behind by an earlier run with the same name.
    profile = name
    if profile.encode() in wlan("show", "profiles", f"interface={interface}"):
        raise RuntimeError("Temporary SSID already has a Windows profile; reboot the board to get a fresh SSID")
    xml = f"""<?xml version="1.0"?><WLANProfile xmlns="http://www.microsoft.com/networking/WLAN/profile/v1">
<name>{escape(profile)}</name><SSIDConfig><SSID><name>{escape(name)}</name></SSID></SSIDConfig>
<connectionType>ESS</connectionType><connectionMode>manual</connectionMode><MSM><security>
<authEncryption><authentication>WPA2PSK</authentication><encryption>AES</encryption><useOneX>false</useOneX></authEncryption>
<sharedKey><keyType>passPhrase</keyType><protected>false</protected><keyMaterial>{password}</keyMaterial></sharedKey>
</security></MSM></WLANProfile>"""
    with tempfile.TemporaryDirectory() as temp:
        target = Path(temp) / "ap.xml"
        target.write_text(xml, encoding="utf-8")
        wlan("add", "profile", f"filename={target}", f"user={profile_scope}", f"interface={interface}")
    try:
        deadline = time.monotonic() + 25
        last_error = ""
        while time.monotonic() < deadline:
            scan(interface)
            time.sleep(1.5)
            try:
                wlan("connect", f"name={profile}", f"interface={interface}")
                break
            except RuntimeError as err:
                last_error = str(err)
        else:
            raise RuntimeError("WLAN association failed. " + last_error)
        deadline = time.monotonic() + 30
        while time.monotonic() < deadline:
            try:
                source = wlan_address(interface)
                if source is None:
                    time.sleep(0.5)
                    continue
                status, page = request(source, "GET", "/", timeout=2)
                if status == 200 and board.encode() in page:
                    break
            except OSError:
                pass
            time.sleep(0.5)
        else:
            raise RuntimeError("Failed to reach the selected board's AP")
        data = package.read_bytes()
        if interrupt_write:
            # Limit PC-side buffering so the signed prefix and substantial body data have
            # crossed the link while the remaining file is deliberately held by the host.
            partial = min(len(data) // 2, 65536 + 262144)
            if partial <= 65536 + 8192:
                raise RuntimeError("Image too small for interrupted-write HIL")
            with closing(http.client.HTTPConnection("192.168.4.1", timeout=30, source_address=(source, 0))) as conn:
                conn.connect()
                conn.sock.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 4096)
                conn.putrequest("POST", "/update")
                conn.putheader("Content-Type", "application/octet-stream")
                conn.putheader("X-HexCAN-Update", "CVOTA002")
                conn.putheader("Content-Length", str(len(data)))
                conn.endheaders()
                conn.send(data[:partial])
                boot(port)
            old = wait_line(port, r"board=(\S+) slot=(\S+) release=(\d+)")
            if (old[1], old[2], int(old[3])) != (board, original_slot, original_sequence):
                raise RuntimeError("Interrupted upload changed the running slot")
            print(f"PASS reset during transfer at {partial}/{len(data)} bytes; {original_slot} release={original_sequence}")
            return
        for label, variant in (("truncated", data[:100]), ("corrupt-body", data[:-1] + bytes([data[-1] ^ 1]))):
            status, _ = request(source, "POST", "/update", variant)
            if status != 400:
                raise RuntimeError(f"{label}: got HTTP {status}")
            print(f"PASS reject {label}")
        if reject:
            other = reject.read_bytes()
            prefix_len = 24 + struct.unpack_from("<I", other, 12)[0] + 64
            # The device waits 5 s for a missing body. A response before that deadline
            # proves it rejected the signed prefix, rather than timing out on the body.
            if len(other) < 65536 or not 88 < prefix_len < 65536:
                raise ValueError("--reject must be a complete, signed package for the other board")
            status, _ = request(source, "POST", "/update", other[:prefix_len], len(other), timeout=3)
            if status != 400:
                raise RuntimeError(f"wrong-board got HTTP {status}")
            print("PASS reject other board")
        status, _ = request(source, "POST", "/update", data)
        if status != 200:
            raise RuntimeError(f"signed package got HTTP {status}")
        new = wait_line(port, r"board=(\S+) slot=(ota_[01]) release=(\d+)")
        if new[1] != board or new[2] == original_slot or int(new[3]) != sequence:
            raise RuntimeError("Unexpected trial slot or identity")
        wait_line(port, r"trial pending")
        if rollback:
            boot(port)
            old = wait_line(port, r"board=(\S+) slot=(\S+) release=(\d+)")
            if old[1] != board or old[2] != original_slot or int(old[3]) != original_sequence:
                raise RuntimeError("Did not return to previous boot slot")
            print(f"PASS trial reset rollback {new[2]} -> {original_slot} release={original_sequence}")
        else:
            wait_line(port, r"trial confirmed")
            boot(port)
            confirmed = wait_line(port, r"board=(\S+) slot=(\S+) release=(\d+)")
            if (confirmed[1], confirmed[2], int(confirmed[3])) != (board, new[2], sequence):
                raise RuntimeError("Confirmed image did not survive reset")
            print(f"PASS confirmed {new[2]} release={sequence} survives reset")
    finally:
        wlan("delete", "profile", f"name={profile}", f"interface={interface}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True)
    parser.add_argument("--board", required=True, choices=BOARDS)
    parser.add_argument("--wlan", required=True, help="idle Wi-Fi interface name")
    parser.add_argument("--profile-scope", choices=("current", "all"), default="current",
                        help="use all for a host service that cannot connect with per-user WLAN profiles")
    parser.add_argument("--sequence", required=True, type=int)
    parser.add_argument("--reject", type=Path, help="optional valid package for the other board")
    failure = parser.add_mutually_exclusive_group()
    failure.add_argument("--rollback", action="store_true", help="reset pending trial before confirmation")
    failure.add_argument("--interrupt-write", action="store_true", help="reset during partial signed upload")
    parser.add_argument("package", type=Path)
    args = parser.parse_args()
    mac, board = BOARDS[args.board]
    info = next((p for p in list_ports.comports() if p.device.upper() == args.port.upper()), None)
    if info is None or (info.serial_number or "").lower() != mac:
        parser.error("USB serial does not match bench role")
    with serial.Serial(args.port, 115200, timeout=0.12) as port:
        test(port, board, args.wlan, args.package, args.sequence, args.reject, args.rollback, args.profile_scope, args.interrupt_write)


if __name__ == "__main__":
    main()
