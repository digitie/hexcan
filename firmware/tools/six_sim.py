"""In-memory USB transcript producer for the same six-port exercise as SocketCAN."""
from collections import deque
from gateway_capture import PORTS


class Fixture:
    def __init__(self):
        self.lines = deque()
        self.t = self.serial = self.session = 0
        self.monitor = False
        self.count = dict.fromkeys(PORTS, 0)
        self.config = {}
        self.filters = "OFF"

    def clock(self):
        return self.t

    def pause(self, seconds):
        self.t += seconds

    def readline(self, limit=513):
        if not self.lines:
            self.pause(.01)
            return b""
        return (self.lines.popleft() + "\n").encode()

    def write(self, raw):
        gw, cmd, *args = raw.decode().split()
        assert gw == "GW"
        if cmd == "STATUS":
            for slot in "AB":
                self.lines.extend([
                    f"HXGW SLOT {slot} online=1 supported=1 active=1 generation=7 dropped=0 refused=0",
                    f"HXGW PERF {slot} boot=abcd us={int(self.t*1e6)}",
                    f"HXGW HEALTH {slot} stack_free=2048 first=0",
                    f"HXGW TXQ {slot} full=0 expired=0 queued=0"])
                for p in PORTS:
                    if p.startswith(slot):
                        self.lines.extend([
                            f"HXGW QUEUE {p} full=0 evicted=0 expired=0 tx_full=0 tx_expired=0 bus_lost=0",
                            f"HXGW PORT {p} route_mask=00 actual=LOCKED/RO/{self.config[p]} "
                            f"rx={self.count[p]} tx=0 rx_lost=0 tx_lost=0",
                            f"HXGW FILTER {p} active={self.filters}"])
            return
        if cmd == "MON":
            self.session += 1
            self.monitor = args == ["ALL"]
            self.lines.append(f"HXGW MON {self.session} " + ("3f" if self.monitor else "00"))
            if self.monitor:
                for p in PORTS:
                    self.lines.append(f"HXLOSS {self.session} 7 {p} 0 0 0 0 0")
            return
        if cmd == "PORT":
            p, mode, rate, data, fmt = args
            assert mode == "RO"
            self.config[p] = f"{fmt}/{rate}/" + ("0" if data == "-" else data)
        elif cmd == "DEFAULTS":
            self.config.clear()
            self.filters = "OFF"
        elif cmd == "FILTER":
            assert args == ["ALL", "ALL"]
            self.filters = "ALL"
        else:
            assert cmd in ("STOP", "APPLY")
        self.lines.append(f"HXGW {cmd} OK")

    def send(self, index, v):
        p = PORTS[index]
        assert self.monitor and self.filters == "ALL"
        assert not (p.endswith(".FT") and v["fd"])
        self.serial += 1
        self.count[p] += 1
        flags = v["extended"] + 4*v["fd"] + 8*v["brs"]
        self.lines.append(f"HXFRAME {self.session} {self.serial} 7 {int(self.t*1e6)+1} 90 {p} {flags:02x} 00 "
                          f"{v['id']:08x} {v['length']} {v['data']}")
