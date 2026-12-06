"""Summarize a wheel_capture JSONL session and compare marked turns with all four wheel lanes."""
from argparse import ArgumentParser
from array import array
from bisect import bisect_right
from collections import Counter
import hashlib
from itertools import islice
import json
import math
from pathlib import Path
from statistics import median

from wheel_capture import FORMAT, WHEELS
from donor_bridge import DonorCapture

TARGETS = (0x1F1, 0x386, 0x387)
DONOR_OBSERVATIONS = (0x316, 0x5B0, 0x51B, 0x593, 0x7D6, 0x7DE)


class DonorEvidence:
    """Passive observations, keeping unconfirmed response layouts in raw units."""
    def __init__(self):
        self.capture = DonorCapture()
        self.latest_broadcast = None
        self.requests = 0
        self.response_lengths = Counter()
        self.complete_dm_candidate = 0
        self.last_dm_payload = None

    def observe(self, identifier, data, stamp, dlc):
        if identifier == 0x593 and dlc == 6:
            self.latest_broadcast = dict(bus_ns=stamp, raw=data.hex(),
                                         tpms_lamp_code=data[0] & 3, tread_lamp_code=(data[0] >> 2) & 3,
                                         position_warning_nibble=data[0] >> 4, status=data[1] & 7,
                                         unit_code=(data[1] >> 3) & 3, pressure_bytes=list(data[2:]))
        elif identifier == 0x7D6 and dlc <= 8 and data[:3] == bytes.fromhex("022106"):
            self.requests += 1
        elif identifier == 0x7DE:
            if dlc == 8 and data[0] >> 4 == 1 and data[2:4] == bytes.fromhex("6106"):
                length = ((data[0] & 15) << 8) | data[1]
                if length > 7:
                    self.response_lengths[length] += 1
            frames = self.capture.diagnostic_frames(data, dlc, stamp)
            if frames:
                first, second, third = frames
                self.last_dm_payload = (first[2:] + second[1:] + third[1:6]).hex()
                self.complete_dm_candidate += 1

    def result(self):
        return dict(last_tpms11_candidate=self.latest_broadcast, observed_read_requests=self.requests,
                    positive_first_frame_lengths=dict(self.response_lengths),
                    complete_18_byte_candidates=self.complete_dm_candidate,
                    last_18_byte_payload=self.last_dm_payload)


def rows(lines):
    for number, line in enumerate(lines, 1):
        try:
            yield json.loads(line)
        except ValueError as error:
            raise ValueError(f"invalid JSON at line {number}") from error


class Stream:
    def __init__(self):
        self.dlcs = Counter()
        self.intervals = {}
        self.previous = None
        self.first_host = self.last_host = None
        self.max_host_gap = 0
        self.max_bus_gap = 0
        self.arrival_offsets = None
        self.offset_samples = 0
        self.reversed_clock = 0
        self.equal_clock = 0

    def add(self, stamp, dlc, host, host_epoch):
        self.dlcs[dlc] += 1
        if self.first_host is None:
            self.first_host = host
        else:
            self.max_host_gap = max(self.max_host_gap, host-self.last_host)
        self.last_host = host
        if host_epoch is not None:
            offset = host_epoch - stamp
            low, high = self.arrival_offsets or (offset, offset)
            self.arrival_offsets = (min(low, offset), max(high, offset))
            self.offset_samples += 1
        contiguous = False
        if self.previous is not None:
            last, previous_dlc = self.previous
            delta = stamp - last
            self.max_bus_gap = max(self.max_bus_gap, delta)
            self.reversed_clock += int(delta < 0)
            self.equal_clock += int(delta == 0)
            if dlc == previous_dlc and delta >= 0:
                if dlc not in self.intervals:
                    self.intervals[dlc] = array("q")
                self.intervals[dlc].append(delta)
                contiguous = delta > 0
        self.previous = (stamp, dlc)
        return contiguous

    def result(self, reference=None):
        timings = {}
        for dlc in self.dlcs:
            values = sorted(self.intervals.get(dlc, ()))
            timings[dlc] = None if not values else dict(
                median_ms=median(values)/1e6, p95_ms=values[math.ceil(.95*len(values))-1]/1e6,
                max_ms=values[-1]/1e6, intervals=len(values))
        coverage = None
        if reference and self.first_host is not None:
            coverage = dict(start_margin_ms=(self.first_host-reference["start_ns"])/1e6,
                            end_margin_ms=(reference["end_ns"]-self.last_host)/1e6,
                            max_host_gap_ms=self.max_host_gap/1e6)
        return dict(frames=sum(self.dlcs.values()), dlc=dict(self.dlcs), cadence_by_dlc=timings,
                    host_coverage=coverage,
                    host_minus_bus_ms=([v/1e6 for v in self.arrival_offsets] if self.arrival_offsets else None),
                    clock_backwards=self.reversed_clock, same_timestamp=self.equal_clock)


class Comparison:
    """DBC/REF candidates; preserve the response of the three unmarked wheels too."""
    def __init__(self):
        self.speeds = {}
        self.pulse = {}
        self.pulse_dlcs = set()
        self.previous = None

    def observe(self, identifier, dlc, data, elapsed_s, max_raw_rate):
        if identifier in (0x1F1, 0x386) and dlc == 8:
            raw = int.from_bytes(data, "little")
            for i, wheel in enumerate(WHEELS):
                if identifier == 0x1F1:
                    value = ((raw >> (16+12*i)) & 0xfff) / 10
                else:
                    value = ((raw >> (16*i)) & 0x3fff) / 32
                lanes = self.speeds.setdefault(hex(identifier), {})
                low, high = lanes.get(wheel, (value, value))
                lanes[wheel] = [min(low, value), max(high, value)]
        if identifier != 0x387:
            return
        self.pulse_dlcs.add(dlc)
        if dlc not in (6, 8):
            self.previous = None
            return
        lanes = self.pulse.setdefault(str(len(data)), {})
        for i, wheel in enumerate(WHEELS):
            lane = lanes.setdefault(wheel, dict(first=data[i], last=data[i], steps=0, samples=0,
                                               signed_delta=0, ambiguous_128=0, rate_violations=0,
                                               direction_bits=Counter()))
            lane["samples"] += 1
            lane["last"] = data[i]
            if len(data) == 6:
                lane["direction_bits"][(data[4] >> (2*i)) & 3] += 1
            if elapsed_s is not None and self.previous is not None and len(self.previous) == len(data):
                diff = (data[i] - self.previous[i]) % 256
                if diff == 128:
                    lane["ambiguous_128"] += 1
                else:
                    lane["steps"] += 1
                    signed = diff if diff < 128 else diff - 256
                    lane["signed_delta"] += signed
                    if max_raw_rate is not None and abs(signed) > max_raw_rate * elapsed_s:
                        lane["rate_violations"] += 1
        self.previous = data

    def result(self, reference, stream, complete, live, max_gap_ms, max_raw_rate):
        reasons = []
        if not complete:
            reasons.append("incomplete-session")
        if len(self.pulse_dlcs) != 1 or sum(stream.dlcs.values()) < 2:
            reasons.append("insufficient-single-layout-samples")
        if self.pulse_dlcs - {6, 8}:
            reasons.append("unsupported-pulse-dlc")
        if stream.equal_clock or stream.reversed_clock:
            reasons.append("non-increasing-bus-time")
        if max_gap_ms is None or max_raw_rate is None:
            reasons.append("missing-independent-gap-or-rate-bound")
        elif stream.first_host is not None:
            if live and (stream.offset_samples != sum(stream.dlcs.values()) or
                         max(map(abs, stream.arrival_offsets)) > max_gap_ms * 1e6):
                reasons.append("adapter-host-time-misalignment")
            gaps = (stream.first_host-reference["start_ns"], reference["end_ns"]-stream.last_host,
                    stream.max_host_gap, stream.max_bus_gap)
            if max(gaps) > max_gap_ms * 1e6:
                reasons.append("reference-coverage-or-gap")
            if stream.max_bus_gap / 1e9 * max_raw_rate >= 128:
                reasons.append("wrap-not-unique-at-rate-bound")
        for lanes in self.pulse.values():
            for lane in lanes.values():
                lane["candidate_raw_per_marked_turn"] = (
                    lane["signed_delta"] / reference["turns"]
                    if not reasons and lane["steps"] == lane["samples"]-1 and not lane["rate_violations"]
                    else None)
        return dict(candidate_speed_kmh_min_max=self.speeds, candidate_pulse_by_dlc=self.pulse,
                    pulse_ratio_exclusions=reasons)


def analyze(path, max_gap_ms=None, max_raw_rate=None):
    for value in (max_gap_ms, max_raw_rate):
        if value is not None and (not math.isfinite(value) or value <= 0):
            raise ValueError("gap and rate bounds must be finite and positive")
    windows = []
    session = None
    end = None
    total = 0
    digest = hashlib.sha256()
    with path.open("rb") as file:
        line_count = 0
        for line in file:
            line_count += 1
            digest.update(line)
            row = json.loads(line)
            kind = row["kind"]
            if end is not None:
                raise ValueError("records after session end")
            if session is None and kind != "session":
                raise ValueError("missing session header")
            if kind == "session":
                if session or row.get("format") != FORMAT:
                    raise ValueError("unexpected session format or concatenated log")
                session = row
            elif kind == "turn":
                if (row["wheel"] not in WHEELS or row["direction"] not in ("forward", "reverse")
                        or not math.isfinite(row["turns"]) or row["turns"] <= 0
                        or row["start_ns"] >= row["end_ns"]
                        or (windows and row["start_ns"] < windows[-1]["end_ns"])):
                    raise ValueError("invalid or overlapping turn reference")
                windows.append(row)
            elif kind == "end":
                end = row
            elif kind == "frame":
                total += 1
            else:
                raise ValueError(f"unknown record {kind!r}")
        if not session or (end is not None and total != end["frames"]):
            raise ValueError("missing session or frame count mismatch")
        starts = [w["start_ns"] for w in windows]
        per_turn = [{i: Stream() for i in TARGETS} for _ in windows]
        comparisons = [Comparison() for _ in windows]
        overall = {i: Stream() for i in TARGETS}
        donor_streams = {i: Stream() for i in DONOR_OBSERVATIONS}
        donor = DonorEvidence()
        inventory = Counter()
        file.seek(0)
        previous_host = None
        for row in rows(islice(file, line_count)):
            if row["kind"] != "frame":
                continue
            host, stamp, identifier, dlc = (row[k] for k in ("host_ns", "bus_ns", "id", "dlc"))
            if previous_host is not None and host < previous_host:
                raise ValueError("host clock goes backwards within one session")
            previous_host = host
            flags = tuple(row[k] for k in ("rx", "ext", "fd", "rtr", "error"))
            inventory[(identifier, dlc, *flags)] += 1
            if flags != (True, False, False, False, False) or (
                    identifier not in overall and identifier not in donor_streams):
                continue
            data = bytes.fromhex(row["data"])
            if not 0 <= dlc <= 15 or len(data) != min(dlc, 8):
                raise ValueError("classic data frame length disagrees with DLC")
            epoch = row.get("host_epoch_ns")
            if identifier in donor_streams:
                donor_streams[identifier].add(stamp, dlc, host, epoch)
                donor.observe(identifier, data, stamp, dlc)
                continue
            overall[identifier].add(stamp, dlc, host, epoch)
            index = bisect_right(starts, host) - 1
            if index >= 0 and host < windows[index]["end_ns"]:
                stream = per_turn[index][identifier]
                previous = stream.previous
                contiguous = stream.add(stamp, dlc, host, epoch)
                elapsed_s = (stamp-previous[0])/1e9 if contiguous else None
                comparisons[index].observe(identifier, dlc, data, elapsed_s, max_raw_rate)

    def results(streams, reference=None):
        return {hex(i): stream.result(reference) for i, stream in streams.items()}

    return dict(session=session, end=end, frames=total, sha256=digest.hexdigest(),
                max_gap_ms=max_gap_ms, max_raw_per_second=max_raw_rate,
                inventory=[dict(id=hex(i), dlc=d, rx=rx, ext=ex, fd=fd, rtr=rtr, error=err, count=n)
                           for (i,d,rx,ex,fd,rtr,err), n in sorted(inventory.items())],
                targets=results(overall),
                donor_evidence=dict(streams=results(donor_streams), **donor.result()),
                turns=[dict(reference=w, targets=results(s,w),
                            **c.result(w, s[0x387], end is not None, session["source"]=="donor-can",
                                       max_gap_ms, max_raw_rate))
                       for w,s,c in zip(windows, per_turn, comparisons)])


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("--max-gap-ms", type=float, help="allowed inter-frame and window-edge gap")
    parser.add_argument("--max-raw-per-second", type=float, help="independent per-wheel rate upper bound")
    args = parser.parse_args()
    print(json.dumps(analyze(args.log, args.max_gap_ms, args.max_raw_per_second), indent=2, ensure_ascii=False))


if __name__ == "__main__":
    main()
