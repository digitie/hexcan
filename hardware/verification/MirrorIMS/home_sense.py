"""Sweep J402 DC corners. Values are engineering assumptions, not device guarantees."""
from itertools import product

# VDD, pull-up, series, EOL, switch resistor, diode drop, remote GND shift,
# pin leakage, harness leakage, full-scale ADC error, wire/contact resistance.
CORNERS = (
    (3.135, 3.465), (21560, 22440), (4606, 4794), (66640, 69360),
    (23520, 24480), (0.15, 0.90), (-0.025, 0.025), (-1e-6, 1e-6),
    (-1e-6, 1e-6), (-0.01, 0.01), (0, 100),
)
NOMINAL = (3.315, 22000, 4700, 68000, 24000, 0.55, 0, 0, 0, 0, 0)
STATES = ("ground", "closed", "released", "open_wire")
# Only these two windows authorize a stable position reading.
WINDOWS = {"closed": (0.48, 0.69), "released": (0.73, 0.88)}


def sample(state, vdd, pull, series, eol, contact, vf, gnd, pin, cable, error, wire):
    source = vdd - pin * pull
    if state == "open_wire":
        current = max(cable, 0)
    else:
        load = {"ground": 0, "closed": eol * contact / (eol + contact),
                "released": eol}[state] + wire
        current = max(0, (source - gnd - vf + cable * load) / (pull + series + load))
    return min(1, max(0, (source - current * pull) / vdd + error))


def check():
    bounds = {}
    for state in STATES:
        values = [sample(state, *corner) for corner in product(*CORNERS)]
        lo, hi = min(values), max(values)
        bounds[state] = (lo, hi)
        print(f"{state:10s} nominal={sample(state, *NOMINAL):.5f} "
              f"range={lo:.5f}..{hi:.5f} ({len(values)} corners)")
        if state in WINDOWS:
            low, high = WINDOWS[state]
            if not low <= lo <= hi <= high:
                raise ValueError(state + " outside normal window")
        elif any(lo <= high and hi >= low for low, high in WINDOWS.values()):
            raise ValueError(state + " aliases a valid reading")
    for lower, higher in zip(STATES, STATES[1:]):
        gap = bounds[higher][0] - bounds[lower][1]
        print(f"{lower} to {higher} gap={gap:.5f}")
        if gap <= 0:
            raise ValueError("overlap")


if __name__ == "__main__":
    check()
