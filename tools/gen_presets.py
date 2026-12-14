#!/usr/bin/env python3
"""Generate the four factory presets against the frozen param IDs."""
import json
import math
import pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "presets" / "Tornado"

CUT200 = math.log(200 / 20) / math.log(20000 / 20)
LFO02 = math.log(0.2 / 0.02) / math.log(1000 / 0.02)
ENV_A = math.log(0.01 / 0.001) / math.log(10 / 0.001)
ENV_D = math.log(0.2 / 0.001) / math.log(10 / 0.001)
ENV_R = math.log(0.3 / 0.001) / math.log(10 / 0.001)

# Param IDs in frozen enum order (see Tornado.cpp).
DEFAULTS = {
    0: 0.0, 1: 0.0, 2: 0.0,                       # topology, routing, noise
    3: 0.0, 4: CUT200, 5: 0.2, 6: 0.0,             # F1 shape/cutoff/q/res
    7: LFO02, 8: 0.0, 9: 0.0, 10: 0.0,             # F1 lfo rate/wave/amt/fol
    11: 0.0, 12: CUT200, 13: 0.2, 14: 0.0,         # F2
    15: LFO02, 16: 0.0, 17: 0.0, 18: 0.0,
    19: ENV_A, 20: ENV_D, 21: 0.0, 22: ENV_R,      # filter env ADSR
    23: 0.0, 24: 0.0,                             # filter env amounts L/R
    25: ENV_A, 26: ENV_D, 27: 1.0, 28: ENV_R,      # VCA env ADSR
    29: 1.0,                                      # VCA gain
    30: 5.0, 31: 0.5, 32: 0.5, 33: 0.5, 34: 0.0,    # FX test, params, feedback
    35: 1.0, 36: 0.0, 37: 120.0, 38: 2.0, 39: 16.0,  # seq run/reset/bpm/div/len
    40: 0.0, 41: 0.0,                             # record/undo
    42: 1.0, 43: CUT200, 44: 0.2, 45: 0.0,         # step editor F1
    46: CUT200, 47: 0.2, 48: 0.0,                 # step editor F2
    49: 1.0, 50: 0.0, 51: 0.0,                     # CV selector/dest/amount
    52: 1.0,                                      # master
    53: 0.0,                                      # status (read-only)
}


def frac_hz(hz):
    return math.log(hz / 20) / math.log(20000 / 20)


def pattern(f1cut, f1q=0.2, f1r=0.0, f2cut=None, f2q=0.2, f2r=0.0):
    steps = []
    for i in range(64):
        c1 = f1cut[i % len(f1cut)] if isinstance(f1cut, list) else f1cut
        if f2cut is None:
            c2 = c1
        elif isinstance(f2cut, list):
            c2 = f2cut[i % len(f2cut)]
        else:
            c2 = f2cut
        if isinstance(f1q, list):
            q1 = f1q[i % len(f1q)]
        else:
            q1 = f1q
        if isinstance(f2q, list):
            q2 = f2q[i % len(f2q)]
        else:
            q2 = f2q
        steps.append({"f1c": float(c1), "f1q": float(q1), "f1r": float(f1r),
                      "f2c": float(c2), "f2q": float(q2), "f2r": float(f2r)})
    return steps


def write_preset(name, overrides, steps, cv_assign):
    params = dict(DEFAULTS)
    params.update(overrides)
    # Keep editor params in sync with step 1 for a coherent first view.
    s0 = steps[0]
    params[43] = frac_hz(s0["f1c"]); params[44] = s0["f1q"]; params[45] = s0["f1r"]
    params[46] = frac_hz(s0["f2c"]); params[47] = s0["f2q"]; params[48] = s0["f2r"]
    sel = int(params[49]) - 1
    params[50] = float(cv_assign[sel]["dest"]); params[51] = float(cv_assign[sel]["amount"])
    data = {"patternSteps": steps, "undoSteps": steps, "cvAssign": cv_assign}
    doc = {
        "plugin": "Tornado",
        "model": "Tornado",
        "version": "2.0.0",
        "params": [{"id": i, "value": float(params[i])} for i in range(54)],
        "data": data,
    }
    path = OUT / f"{name}.vcvpreset"
    path.write_text(json.dumps(doc, indent=2) + "\n")
    print(f"wrote {path}")


def cv_all_off():
    return [{"dest": 0, "amount": 0.0} for _ in range(6)]


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    # Init: frozen defaults, flat pattern, FX Test.
    write_preset("Init", {}, pattern(200.0), cv_all_off())
    # Filter Dance: parallel filters, chorus+reverb, sweeping 32-step pattern.
    sweep = [200, 300, 450, 700, 1100, 1700, 2600, 3900, 5400, 3900, 2600, 1700,
             1100, 700, 450, 300] * 2
    write_preset("Filter Dance", {
        0: 1.0,          # Parallel
        5: 0.45, 6: 0.35, 13: 0.45, 14: 0.35,
        9: 0.25, 17: 0.25,
        30: 0.0, 31: 0.4, 32: 0.35, 33: 0.5, 34: 0.15,  # Chorus+Reverb
        37: 128.0, 39: 32.0,
    }, pattern(sweep, f1q=[0.3, 0.45, 0.6, 0.45] * 16, f1r=0.3,
               f2q=[0.6, 0.45, 0.3, 0.45] * 16, f2r=0.3), cv_all_off())
    # Self-Osc Melody: stereo self-oscillating filters, melodic 8-step pattern.
    notes = [261.63, 329.63, 392.0, 523.25, 659.25, 523.25, 392.0, 329.63]
    write_preset("Self-Osc Melody", {
        0: 0.0,          # Stereo
        5: 0.8, 6: 0.95, 13: 0.8, 14: 0.95,
        30: 5.0,         # Test (no FX)
        38: 1.0, 39: 8.0, 37: 100.0,  # half-note steps, 8 steps
    }, pattern(notes, f1q=0.8, f1r=0.95, f2q=0.8, f2r=0.95), cv_all_off())
    # Feedback Wash: feedback-parallel topology, stereo delay with FX feedback.
    wash = [180, 240, 320, 450, 650, 950, 1400, 2000]
    cv = cv_all_off()
    cv[0] = {"dest": 18, "amount": 0.5}   # CV In 1 -> FX Feedback
    cv[1] = {"dest": 22, "amount": 0.4}   # CV In 2 -> Cutoff Slide Filter 1
    write_preset("Feedback Wash", {
        0: 4.0,          # Feedback Parallel
        2: 0.08,         # noise
        5: 0.5, 6: 0.55, 13: 0.5, 14: 0.55,
        23: 0.4, 24: 0.4,
        30: 8.0, 31: 0.42, 32: 0.58, 33: 0.7, 34: 0.6,  # Stereo Delay + feedback
        39: 16.0, 37: 90.0,
    }, pattern(wash, f1q=0.5, f1r=0.45, f2q=0.5, f2r=0.45), cv)


if __name__ == "__main__":
    main()
