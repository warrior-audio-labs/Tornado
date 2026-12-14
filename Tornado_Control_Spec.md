# Tornado Control Spec (frozen build contract)

Frozen 2026-12-14. Implements `Tornado_Design_Spec.md` using
`Tornado_Manual_Tables.md`. Manifest version must meet the VCV Rack ABI
major requirement (currently major 2; use 2.0.0) — suite AGENTS.md gate.

## Frozen parameter IDs (creation = panel order, bands top-to-bottom)

Topology/input band:
1. TOPOLOGY_PARAM — selector "Filter Routing": Stereo, Parallel, Serial,
   Feedback, Feedback Parallel. Default Stereo.
2. INPUT_ROUTING_PARAM — selector "Input Routing": Filter+FX, FX Solo,
   Filter Only. Default Filter+FX.
3. NOISE_LEVEL_PARAM — "Noise Level" 0–100%, default 0.

Filter 1 band (repeat identically for Filter 2):
4. F1_SHAPE_PARAM — "Filter 1 Shape": Low-pass, High-pass, Band-pass, Notch.
5. F1_CUTOFF_PARAM — "Filter 1 Cutoff": log 20 Hz–20 kHz, default ~200 Hz class.
6. F1_Q_PARAM — "Filter 1 Q": narrowness, default low.
7. F1_RES_PARAM — "Filter 1 Resonance": default 0.
8. F1_LFO_RATE_PARAM — "Filter 1 LFO Rate": 0.02 Hz–1 kHz log, default ~0.2 Hz.
9. F1_LFO_WAVE_PARAM — "Filter 1 LFO Wave": 0–63 spoken shape names.
10. F1_LFO_AMT_PARAM — "Filter 1 LFO Amount": 0–100%, default 0.
11. F1_ENVFOL_AMT_PARAM — "Filter 1 Envelope Follower Amount": bipolar −100…+100%, default 0.
(Filter 2 mirrors: F2_* names with "Filter 2".)

Envelopes/VCA band:
12. FIL_ENV_ATTACK/DECAY/SUSTAIN/RELEASE — "Filter Envelope Attack" etc,
    log times 1 ms–10 s class, sustain %.
13. FIL_ENV_AMT_L / FIL_ENV_AMT_R — "Filter Envelope Amount Left/Right"
    −100…+100%, defaults 0 (manual EAL/EAR).
14. VCA_ENV_ATTACK/DECAY/SUSTAIN/RELEASE — "VCA Envelope …" same ranges.
15. VCA_GAIN_PARAM — "VCA Gain" 0–100%.

FX band:
16. FX_ALGORITHM_PARAM — "FX Algorithm": 16 programs by manual names.
17. FX_PARAM1/2/3 — "FX Parameter 1/2/3" with per-algorithm spoken labels
    via custom quantities (default 0.5).
18. FX_FEEDBACK_PARAM — "FX Feedback" 0–100%, default 0.

Sequencer transport band:
19. SEQ_RUN_PARAM switch "Sequencer Run" Off/On default On.
20. SEQ_RESET_PARAM button "Sequencer Reset".
21. SEQ_BPM_PARAM "Sequencer BPM" 20–330, default 120.
22. SEQ_DIVISION_PARAM "Sequencer Division" (clock divider selector).
23. SEQ_LENGTH_PARAM "Sequencer Length" steps 1–64, default 16.
24. SEQ_RECORD_PARAM button "Sequencer Record".
25. SEQ_UNDO_PARAM button "Sequencer Undo".

Focused step editor:
26. STEP_SELECT_PARAM "Sequencer Step" 1–64, quantity speaks
    step-in-bar + bar (suite StepBarQuantity pattern).
27. STEP_F1_CUTOFF/Q/RES_PARAMs — "Step Filter 1 Cutoff" etc (per-step
    stored values for selected step; defaults = current knob bases).
28. STEP_F2_CUTOFF/Q/RES_PARAMs — same for Filter 2.

CV assignables focused editor:
29. CV_SELECT_PARAM "Assignable CV Selector" 1–6 snapped.
30. CV_DEST_PARAM "Assignable CV Destination" — explicit per-filter +
    global destination list (see Manual Tables; superset of hardware
    column scoping, documented deviation).
31. CV_AMOUNT_PARAM "Assignable CV Amount" −100…+100%, default 0.

Master/output band:
32. MASTER_VOLUME_PARAM "Master Volume" 0–100%, default 100%.

Exact enum identifier spellings are frozen at scaffold time in code
following this order; appends only thereafter.

## Frozen input/output IDs

Inputs (creation order): Left Input, Right Input (mono-capable pair,
Left normalled concept per blueprint hardware Hi-Z — Rack: standard
mono/stereo handling documented in README), Filter 1 CV Input,
Filter 2 CV Input (each 1 V/oct into that filter's cutoff sum),
Gate Input (triggers both ADSRs), VCA CV Input (switching: unplugged =
envelope control; plugged = 0 V closed … +5 V open, Rack-scaled),
Clock Input (sequencer clock), CV Input 1–6 (assignables).
Outputs: Left Output, Right Output, CV Output Left (Filter 1 effective
cutoff CV), CV Output Right (Filter 2 effective cutoff CV).
No lights in v1 (LIGHTS_LEN = 0) except none; status via panel fields.

## Behaviour rules (exact where specified)

- Effective cutoff per filter (Hz domain, log2 sum):
  base(knob or sequencer step value when playing) + Filter CV (1 V/oct)
  + tracking contribution is inherent (cutoff param is absolute Hz;
  Filter CV adds octaves) + FIL envelope × amount(L/R) + LFO × amount
  + envelope follower × amount + assignable CV contributions,
  clamped 10 Hz–20 kHz. Sequencer step values replace the knob base
  while running (knob becomes offset-free base only when sequencer
  stopped — builder detail documented in code; default: sequencer
  values are absolute bases during playback).
- Q and Resonance effective values similarly summed (knob/step + CV
  assignable destinations), clamped to safe ranges; Resonance ceiling
  sustains self-oscillation (bounded, NaN-guarded states).
- Record mode: at each step boundary while running, store for that step
  and each filter the fully effective cutoff/Q/resonance (knob/step +
  all CV + LFO + envelope contributions summed at that instant).
  Undo restores the whole pattern store from before the record pass
  (one level). No touchpad anywhere.
- Envelope followers: one-pole level detectors on each filter's input
  signal (builder time constant ~10 ms class), bipolar amount.
- FX feedback: FX output × amount summed into topology input of both
  filters per topology matrix; clamped for stability.

## Panel coordinates

Frozen at Phase 6 scaffold (wide panel, Collider class or wider,
standard height); bands per Design Spec order above. Creation order
must equal panel order band-by-band; SVG generated from final
coordinates; audit gate (bounds/duplicates/overlaps/labels/dead
controls) blocks packaging on any hit.

## Persistence

- Parameters: Rack patch/preset persistence (all knob/selector state).
- Module JSON: sequencer patterns (per step × per filter cutoff/Q/res
  arrays), CV assignable definitions (6 × destination index + amount),
  topology/input-routing selections if not param-backed (they are
  params — JSON carries patterns + assignables only), record undo
  snapshot (pattern store copy). JSON values are plain numbers/enums —
  cross-machine safe; MIDI device by name like suite modules.

## Manifest

slug `Tornado`, name `Tornado Filter Unit`, version `2.0.0`, brand/author
Warrior Audio Labs, licence GPL-3.0-or-later, one module slug `Tornado`,
tags ["Effect", "Filter", "Sequencer", "Utility"].
