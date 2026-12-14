# Tornado — Implementation Plan

Build plan for `Tornado_Design_Spec.md` (owner co-designed 2026-12-14,
modelled on the JoMoX Moonwind MkII from published manual/specs).
Single-file C++ module (plus vendored-style DSP in the same file), suite
scaffold pattern. Build only on owner go-ahead; compile per phase;
sweeps, packaging, hash-verified install, GitHub publish, Battlestation
refresh, and owner ear tests at the end.

## Phase 0 — Manual extraction (before code)

- Extract from the MkII manual text (already downloaded to the research
  session): full FX program parameter names (done in research: 16
  programs listed in spec), LFO 64-waveform names (manual §4.2.3),
  sequencer limits (steps/bar, clock divider), fixed CV input functions,
  programmable CV destination list, envelope/LFO trigger modes.
- Record extracted tables in this folder (`Tornado_Manual_Tables.md`).
- No schematics exist; filter coefficients are builder approximations
  from manual ranges + demo audio.

## Phase 1 — Scaffold and frozen enums

- Folder `Tornado/` with `src/`, `res/`, `presets/Tornado/`, suite
  Makefile, `plugin.json` (Warrior Audio Labs, slug `Tornado` (display name “Tornado Filter Unit”), version
  2.0.0 per the packaging ABI gate, Effect/Filter/Sequencer/Utility tags).
- Param enums frozen in panel band order:
  Topology; Filter 1 (Shape, Cutoff, Q, Resonance, LFO Rate, LFO Waveform,
  LFO Amount, Env Follower Amount); Filter 2 (same set);
  Envelopes (Env1 A/D/S/R, Env2 A/D/S/R), VCA Level;
  FX (Algorithm selector, Param 1/2/3, FX Feedback amount);
  Sequencer transport (Run, Reset, BPM, Clock Division, Pattern Length,
  Record, Undo) + focused step editor (Step selector, F1 Cutoff/Q/Res,
  F2 Cutoff/Q/Res);
  CV assignables focused editor (CV Selector, Destination, Amount ×6
  stored definitions);
  (CV outputs are fixed cutoff-CV followers per manual — no selectors.)
  Exact final list written into the code header and frozen; appends only.
- Every configured control read in `process()` (dead-control audit gate).

## Phase 2 — Filters and topology

- Per filter: two cascaded ZDF sections with per-pole LP/HP coefficient
  morph (shape selector morphs pole modes continuously where hardware
  crossfades), separate Q (bandwidth) and Resonance (global feedback),
  cutoff base from knob + Filter CV (1 V/oct) + tracking sum.
- Topology matrix (Stereo/Parallel/Serial/Feedback/Feedback-Parallel)
  as gain-connected summing between filter cores, FX feedback tap, and
  output mix; stability clamps verified by harness at extremes.
- Self-oscillation: resonance ceiling sustained sine, pitch-tracked by
  Filter CV / MIDI notes.

## Phase 3 — FX section

- 16 original algorithms (modulated-delay chorus/flanger/tremolo,
  pitch shift, pitch echo, 2 FDN reverbs, dual cross-feedback stereo
  delay, delay+chorus, waveguide pipes ×2, bit crusher, warp tracker,
  warp-2 quad-pipe, formant voxer) with the manual's 3 parameters each
  and per-algorithm spoken parameter labels (custom quantities keyed by
  selected algorithm, suite pattern).
- FX Feedback amount routing FX output into the topology sum (pre-filter
  tap per manual), stable bounded.

## Phase 4 — Envelopes, LFOs, followers, VCA

- Two exponential ADSRs (filter env, VCA env) with shared gate/MIDI
  triggering; per-filter envelope followers (one-pole level detectors).
- Per-filter LFOs from the Phase 0 waveform table (generated shapes),
  delayed/retrigger modes per manual where identified.
- VCA: Env2 + level knob; output soft-clamp, NaN guards throughout.

## Phase 5 — Sequencer and CV system

- Transport: internal BPM or external clock (divider per manual), steps
  per bar dynamic, pattern length 1–64 steps.
- Record mode: per-step snapshot of fully effective cutoff/Q/resonance
  per filter (knob + CV + assignable CV + LFO + envelope sums at the step
  instant); one-level undo of the pattern store.
- Focused step editor writes the same store (no touchpad anywhere).
- Six assignable CVs (destination + bipolar amount) into the Phase 0
  destination list; two fixed CV outputs (cutoff CV followers L/R).
- MIDI in: notes → both filters' pitch (tracking), envelopes trigger;
  velocity/aftertouch available as matrix sources where destinations
  allow (builder detail from manual).

## Phase 6 — Panel, artwork, audit

- Wide panel, bands per spec; SVG generated from final coordinates;
  scripted audit gate (bounds/duplicates/overlaps/labels/monotonic
  creation/dead-control scan). Any hit blocks packaging.

## Phase 7 — Presets, verification, packaging

- Factory presets: Init, Filter Dance, Self-Osc Melody, Feedback Wash
  (generated against frozen IDs).
- DSP harness: filter morph endpoints (LP/HP/BP/notch responses),
  topology matrix sanity (finite/bounded at extremes incl. feedback),
  FX algorithm smoke checks (finite, non-silent where expected),
  sequencer record/playback round-trip, envelope timing tolerances.
- Completion sweeps per suite AGENTS.md (incl. manifest ABI-major gate);
  panel audit green; plain-named test package, clean-install
  SHA-256 verified; GitHub release (4 platforms); Battlestation refresh;
  owner ear tests per acceptance checklist against JoMoX demos.
