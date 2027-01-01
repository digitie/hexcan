"""Test the steady-state U502/U503/U504 interlock and loss of permission.

Run check_pins.py separately to validate the actual signal connections.
No propagation, asynchronous hazards, analog thresholds or motor model.
"""
from itertools import product


def step(q, nrst, fault_n, watchdog, arm, coil, axis, rise, pwm, direction):
    # HC238 outputs Y0..7. WD_OK is held low by U501 during reset.
    outputs = [False] * 8
    if nrst and watchdog:
        outputs[arm + 2 * coil + 4 * axis] = True
    wake = outputs[1] or outputs[5]
    clear_n = nrst and fault_n and wake
    permit = clear_n and (q or rise)
    return permit, wake, outputs[2], outputs[6], permit and pwm, permit and direction


def check():
    cases = 0
    for inputs in product((False, True), repeat=10):
        q, nrst, fault_n, wd, arm, coil, x, rise, pwm, direction = inputs
        permit, wake, reset, set_x, in1, in2 = step(*inputs)
        mismatch = (
            sum((wake, reset, set_x)) > 1
            or wake != (nrst and wd and arm and not coil)
            or reset != (nrst and wd and not arm and coil and not x)
            or set_x != (nrst and wd and not arm and coil and x)
            or permit != (wake and fault_n and (rise or q))
            or (in1, in2) != ((pwm, direction) if permit else (False, False))
        )
        if mismatch:
            raise ValueError(inputs)
        cases += 1

    # Both requests remain asserted through a fault. Recovery alone cannot
    # produce torque in either PH/EN or PWM mode.
    run = dict(nrst=True, fault_n=True, watchdog=True, arm=True, coil=False,
               axis=True, rise=False, pwm=True, direction=True)
    for signal in ("nrst", "fault_n", "watchdog", "arm", "coil"):
        lost = {**run, signal: not run[signal]}
        q, _, _, _, a, b = step(True, **lost)
        if q or a or b:
            raise ValueError("no inhibition on " + signal)
        q, _, _, _, a, b = step(q, **run)
        if q or a or b:
            raise ValueError("spontaneous restart after " + signal)
        if not step(q, **{**run, "rise": True, "pwm": False, "direction": False})[0]:
            raise ValueError("cannot rearm after " + signal)
    print(f"PASS {cases} logic combinations and 5 inhibit/restore sequences")


if __name__ == "__main__":
    check()
