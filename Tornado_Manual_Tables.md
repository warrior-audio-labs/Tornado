# Tornado — Moonwind MkII manual tables (Phase 0 extraction)

Extracted 2026-12-14 from the public JoMoX Moonwind MkII manual
(MoonwindMk2_E.pdf, text layer, 3,313 lines) and JoMoX product pages.
Facts only; implementation choices live in the Design/Control specs.
No JoMoX text is reproduced beyond short factual parameter names.

## FX programs (16), each with 3 parameters + shared FX Feedback 0-127

Spin Semiconductor built-ins (manual §4.1):
1. Chorus+Reverb — Reverb Level, Chorus Rate, Chorus Mix
2. Flanger+Reverb — Reverb Level, Flanger Rate, Flanger Mix
3. Tremolo+Reverb — Reverb Level, Tremolo Rate, Tremolo Mix
4. Pitch Shift — Pitch Shift
5. Pitch Echo — Pitch Shift, Delay Time, Repetition
6. Test (no FX)
7. Reverb 1 (Open) — Reverb Time, Reverb Highpass, Reverb Lowpass
8. Reverb 2 (Dense) — Reverb Time, Reverb Highpass, Reverb Lowpass

JoMoX algorithms 8-16 in manual numbering (shown as Algorithms 8-16):
9. Stereo Delay — Delay Time L, Delay Time R, Pingpong
10. Delay+Chorus — Delay Time, Delay Mix, Chorus Mix
11. Wave Guide 1 — Pipe Pitch, Reflection Coefficient, Lowpass Filter
12. Wave Guide 2 — Pipe A Pitch, Pipe B Pitch, Reflection Coefficient
13. Bit Crusher — Bit Depth (min 24 max 5), Quantization Mix, Crushed+Chorus Mix
14. Warp Tracker — Tracking VCO, VCO Mix, VCO+Chorus Mix
15. Warp 2 — Pipes Pitch, LFO Rate, Warp Modulation
16. Formant Voxer — Formant 1 Pitch, Formant 2 Pitch, Reverb Mix

FX Feedback (0-127): analog feedback of FX output into the filter
network; manual warns strong feedbacks can result at high settings
with some programs. Delay programs create tape/ping-pong echoes.

## Filters and routing (§4.5)

- Two OTA multimode filters; per filter Q and Resonance separately
  adjustable; shapes LP/HP/BP/Notch assignable per filter; filters
  connectable: Stereo (default), Parallel, Serial, Feedback,
  Feedback-Parallel.
- Input routing: FilFx (Filter+FX, default), Fx Solo (FX input only),
  Fil Only (no FX).
- Noise generator: Off / level 000-999 / On (001 = white noise);
  separate Metallic Noise assignable destination exists.
- Volume section (§4.5.4/4.6): Gain, VCA amount (VCAm), FIL envelope
  amount Left and Right separately (EAL/EAR), XENV toggle page.

## Envelopes (§4.4)

- Filter envelope works on both filters, amount per filter (EAL/EAR).
- VCA envelope separate; both MIDI-triggered (first note opens, last
  released note releases); exponential curves (display linear).
- Per-filter envelope followers exist (§4.5 hardware summary:
  "envelope amount, created from the audio with an analog envelope
  follower" per filter).

## LFOs (§4.2/4.3, identical per filter)

- Rate 0-127 or MIDI-clock sync; Intensity 0-127 (0 = off); Wave 0-63
  (64 generated shapes shown graphically in manual — builder defines
  the named families); Slide 1-32 (sequencer cutoff ramp between steps,
  does not affect LFO modulation); delay start 0.015 s class; trigger
  modes (free / envelope resets LFO / LFO retriggers envelope families).
- Manual LFO waveform names beyond the classic shapes are graphical;
  clone uses generated shape families with spoken names (builder detail).

## Sequencer (§5)

- Parameter tracks: Cutoff, Q, Resonance recorded/played separately
  per filter. BPM direct input 20.0-330.0. Preset selection 00-31.
  Max 64 steps/pattern; max 32 steps/bar (then max 2 bars), bars
  dynamic by steps-per-bar; clock divider to 32nds/bar.
- Record (hardware): while running, activated parameter track records
  knob movements at step changes; undo via Undo/Exit repeatedly
  (max 500 edit steps). Touch-mode recording exists on hardware —
  **excluded from this clone by owner decision** (no touchpad).
- Clone record behaviour differs by owner decision (see Design Spec):
  per-step snapshot of fully effective values incl. CV/LFO/envelope.

## CV system (§6)

- 11 CV jacks, 0-5 V hardware range (Rack port: standard Rack levels
  with documented scaling).
- CV Outputs L/R: the internal cutoff CV of each filter (follows
  sequencer + FIL envelope + LFOs) — fixed function, no selector.
- Fixed CV inputs: CUT L (adds to left cutoff, negative CV accepted),
  CUT R (same, right), VCA CV (switching jack: unplugged = VCA open/OS
  control; plugged = VCA follows CV, 0 V closed, 5 V open).
- Programmable CV inputs ×6 in two columns: CV1-CV3 → left-side
  destinations, CV4-CV6 → right-side; globals work from either side.
  Destination table (manual §6.3): Cutoff (L/R), Q (L/R), Resonance
  (L/R), Filter Mode (L/R), LFO Rate (L/R), LFO Intensity (L/R),
  LFO Waveform (L/R), FX Parameter 1/2/3 (global), FX Feedback
  (global), FX Algorithm (global), Noise Volume (global), Metallic
  Noise (global), Cutoff Slide (L/R class). Clone deviation (noted in
  Control Spec): destinations offered per-filter explicitly, any
  assignable CV may target any destination (superset of hardware
  column scoping).
