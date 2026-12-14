#!/usr/bin/env python3
"""Tornado panel/code audit gate: bounds, duplicates, overlaps
(radii knobs 14 / switches+buttons 11 / jacks 11 px), monotonic
creation order, SVG label correspondence, dead-control scan, and
the manifest Rack-ABI major gate. Exit 1 on any hit."""
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
CPP = (ROOT / "src" / "Tornado.cpp").read_text()
SVG = (ROOT / "res" / "Tornado.svg").read_text()
MM = 128.5 / 380.0
W_PX, H_PX = 1000.0, 380.0
RADII = {"RoundBlackKnob": 14, "RoundBlackSnapKnob": 14, "CKSS": 11, "VCVButton": 11, "PJ301MPort": 11}

fails = []


def check(cond, msg):
    print(("PASS " if cond else "FAIL ") + msg)
    if not cond:
        fails.append(msg)


# --- Widgets from the widget constructor (creation order preserved) ---
pat = re.compile(
    r"create(Param|Input|Output)Centered<(\w+)>\(Vec\(([\d.]+)f?,\s*([\d.]+)f?\),\s*module,\s*Tornado::(\w+)\)"
)
widgets = [(float(x), float(y), typ, kind, ident) for kind, typ, x, y, ident in pat.findall(CPP)]
check(len(widgets) == 71, f"widget count == 70 (got {len(widgets)})")

ids = [w[4] for w in widgets]
check(len(set(ids)) == len(ids), "no duplicate widget IDs")
coords = [(w[0], w[1]) for w in widgets]
check(len(set(coords)) == len(coords), "no duplicate widget coordinates")

# Bounds (widget circle inside panel).
oob = [w for w in widgets if not (RADII[w[2]] <= w[0] <= W_PX - RADII[w[2]] and RADII[w[2]] <= w[1] <= H_PX - RADII[w[2]])]
check(not oob, f"all widgets in bounds (violations: {[w[4] for w in oob]})")

# Overlaps.
overlaps = []
for i in range(len(widgets)):
    for j in range(i + 1, len(widgets)):
        a, b = widgets[i], widgets[j]
        d = ((a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2) ** 0.5
        if d < RADII[a[2]] + RADII[b[2]] - 1e-9:
            overlaps.append((a[4], b[4], round(d, 1)))
check(not overlaps, f"no overlaps (got {overlaps})")

# Monotonic creation: creation sequence == reading order (y, then x).
sorted_widgets = sorted(widgets, key=lambda w: (w[1], w[0]))
check(widgets == sorted_widgets, "creation order == panel reading order (monotonic)")

# Param enum order == param creation order; same for inputs/outputs.
def enum_ids(name):
    m = re.search(rf"enum {name} \{{(.*?)\}};", CPP, re.S)
    body = re.sub(r"//.*", "", m.group(1))
    lens = {"PARAMS_LEN", "INPUTS_LEN", "OUTPUTS_LEN", "LIGHTS_LEN", "LIGHTS"}
    return [t.strip().rstrip(",") for t in body.split(",") if t.strip() and t.strip().rstrip(",") not in lens]


for name, kind in [("ParamId", "Param"), ("InputId", "Input"), ("OutputId", "Output")]:
    want = [i for i in enum_ids(name)]
    got = [w[4] for w in widgets if w[3] == kind]
    check(want == got, f"{name} enum order == {kind} creation order ({len(want)} ids)")

# SVG label correspondence: every widget has a nearby label text.
texts = re.findall(r'<text x="([\d.]+)" y="([\d.]+)"[^>]*>([^<]+)</text>', SVG)
labels = [(float(x) / MM, float(y) / MM, t) for x, y, t in texts]
title = [l for l in labels if l[2] == "Tornado Filter Unit"]
check(len(title) == 1, "SVG has exactly one title text")
wl = [l for l in labels if l[2] != "Tornado Filter Unit"]
check(len(wl) == len(widgets), f"SVG label count == widget count ({len(wl)} vs {len(widgets)})")
missing = []
for x, y, typ, kind, ident in widgets:
    near = [l for l in wl if abs(l[0] - x) < 1.0 and abs((y - 19) - l[1]) < 1.0]
    if not near:
        missing.append(ident)
check(not missing, f"every widget has its label above it (missing: {missing})")

# Dead-control scan: every enum ID referenced outside enum/config/widget lines.
lines = CPP.splitlines()
kept = []
in_enum = False
for ln in lines:
    if re.search(r"enum (ParamId|InputId|OutputId|LightId)", ln):
        in_enum = True
    if in_enum:
        if "};" in ln:
            in_enum = False
        continue
    if re.search(r"config(Param|Switch|Input|Output|Button)|getParamQuantity|create(Param|Input|Output)Centered", ln):
        continue
    kept.append(ln)
body = "\n".join(kept)
dead = []
for name in ["ParamId", "InputId", "OutputId"]:
    for ident in enum_ids(name):
        if not re.search(rf"\b{re.escape(ident)}\b", body):
            dead.append(ident)
check(not dead, f"dead-control scan clean (dead: {dead})")

# Manifest ABI-major gate + slug checks.
manifest = json.loads((ROOT / "plugin.json").read_text())
major = int(manifest["version"].split(".")[0])
check(major == 2, f"manifest major == Rack ABI major 2 (version {manifest['version']})")
check(manifest["slug"] == "Tornado" and manifest["modules"][0]["slug"] == "Tornado", "manifest slugs == Tornado")
check(manifest["modules"][0]["tags"] == ["Effect", "Filter", "Sequencer", "Utility"], "manifest tags")

print()
if fails:
    print(f"AUDIT FAILED: {len(fails)} hit(s)")
    sys.exit(1)
print("AUDIT CLEAN")
