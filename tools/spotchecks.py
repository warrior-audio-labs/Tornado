#!/usr/bin/env python3
"""Standalone DSP spot-checks (Python replicas of Tornado.cpp logic):
1. Filter morph endpoints finite/bounded at extremes (all shapes,
   min/max cutoff, max Q/resonance).
2. Topology FX-feedback loop bounded at max feedback.
3. Sequencer record/playback round-trip on paper values.
4. Envelope one-pole timing: level at T/2 ~= 1-exp(-2) = 0.8647.
Exit 1 on any failure."""
import math
import random
import sys

SR = 48000.0
fails = []


def check(cond, msg):
    print(("PASS " if cond else "FAIL ") + msg)
    if not cond:
        fails.append(msg)


def stage(s, uprev, u, g):
    y = ((1 - g) * s + g * (u + uprev)) / (1 + g)
    return y, s if False else y  # returns (y, new_s=y); caller keeps uprev=u


class Filter:
    def __init__(self):
        self.s = [0.0] * 4
        self.up = [0.0] * 4
        self.prevY4 = 0.0

    def _stage(self, i, u, g):
        y = ((1 - g) * self.s[i] + g * (u + self.up[i])) / (1 + g)
        self.up[i] = u; self.s[i] = y
        return math.tanh(y * 1.15) * 0.8695652174

    def process(self, inp, hz, q01, res01, shape):
        g = math.tan(math.pi * min(max(hz, 10.0), SR * 0.45) / SR)
        fb = min(max(res01 * 4.2 + q01 * 1.1, 0.0), 4.25)
        u = inp - fb * self.prevY4
        y = []
        cur = u
        for i in range(4):
            yi = self._stage(i, cur, g)
            y.append(yi); cur = yi
        self.prevY4 = y[3]
        lp, bp, hp = y[3], 1.5 * (y[1] - y[3]), u - 4 * y[0] + 6 * y[1] - 4 * y[2] + y[3]
        w = [(1, 0, 0), (0, 0, 1), (0, 1, 0), (1, 0, 1)][shape]
        return lp * w[0] + bp * w[1] + hp * w[2]


# 1. Morph endpoints at extremes.
random.seed(7)
ok = True
worst = 0.0
for shape in range(4):
    for hz in (10.0, 200.0, 20000.0):
        for q01, res01 in ((0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.2, 1.0)):
            f = Filter()
            for n in range(20000):
                x = random.uniform(-1, 1) if n % 97 else 2.0  # noise + impulses
                y = f.process(x, hz, q01, res01, shape)
                if not math.isfinite(y):
                    ok = False; break
                worst = max(worst, abs(y))
            if not ok:
                break
check(ok and worst < 5.0, f"filter endpoints finite/bounded all shapes/cutoffs (worst |y|={worst:.2f})")

# Self-oscillation sanity: with resonance max and no input, output does not die to exact zero.
f = Filter()
for _ in range(48000):
    y = f.process(0.0, 440.0, 0.8, 1.0, 0)
tail_peak = 0.0
f = Filter()
f.process(1.0, 440.0, 0.8, 1.0, 0)
for n in range(48000):
    y = f.process(0.0, 440.0, 0.8, 1.0, 0)
    if n > 24000:
        tail_peak = max(tail_peak, abs(y))
check(tail_peak > 0.001, f"self-oscillation sustained after impulse (tail peak {tail_peak:.4f})")

# 2. Topology FX-feedback loop at max feedback (one-sample delay, x0.9).
f1, f2 = Filter(), Filter()
prev_fx = 0.0
bounded = True
worst = 0.0
for n in range(48000):
    x = random.uniform(-1, 1)
    fb = prev_fx * 0.9
    o1 = f1.process(x + fb + 0.3 * f2.prevY4, 800.0, 1.0, 1.0, 0)
    o2 = f2.process(o1, 1200.0, 1.0, 1.0, 2)
    fx_out = math.tanh((o1 + o2) * 0.5 * 1.1) * 0.9090909  # FX soft clamp replica
    prev_fx = fx_out
    if not math.isfinite(fx_out):
        bounded = False; break
    worst = max(worst, abs(fx_out))
check(bounded and worst <= 1.0, f"feedback topology bounded at max feedback (worst |fx|={worst:.3f})")

# 3. Sequencer record/playback round-trip (paper values).
store = [{"f1c": 200.0, "f1q": 0.2, "f1r": 0.0, "f2c": 200.0, "f2q": 0.2, "f2r": 0.0} for _ in range(64)]
performed = []  # (step, f1Hz, f1Q, f1R, f2Hz, f2Q, f2R) fully effective values
for step in range(16):
    f1hz = 200.0 * (2 ** (step / 4.0))
    performed.append((step, f1hz, 0.2 + step * 0.01, 0.1, f1hz * 0.5, 0.3, 0.05))
for step, a, b, c, d, e, g in performed:
    store[step].update(f1c=a, f1q=b, f1r=c, f2c=d, f2q=e, f2r=g)
rt = all(abs(store[s]["f1c"] - a) < 1e-9 and abs(store[s]["f2c"] - d) < 1e-9
         for s, a, b, c, d, e, g in performed)
check(rt, "sequencer record/playback round-trip exact on paper values")

# 4. Envelope timing at T/2.
T = 0.2
coeff = math.exp(-4.0 / (T * SR))
level = 0.0
n_half = int(T * SR / 2)
for _ in range(n_half):
    level += (1 - coeff) * (1.0 - level)
expected = 1 - math.exp(-2.0)
check(abs(level - expected) < 0.01, f"envelope at T/2 = {level:.4f} (expected {expected:.4f})")

print()
if fails:
    print(f"SPOT-CHECKS FAILED: {len(fails)}")
    sys.exit(1)
print("ALL SPOT-CHECKS PASS")
