# Tornado — Design Spec

Version 1 design, co-designed with the owner on 2026-12-14 (prose
recommendations first). Build contract. Builder details marked as such.

## Identity

- Module name (spoken): **Tornado Filter Unit** (owner choice, 2026-12-14)
- Plugin slug: `Tornado` (no spaces)
- Brand: **Warrior Audio Labs**
- Modelled on: the **JoMoX Moonwind MkII** analog stereo filter tracker
  (2024) — architecture from JoMoX's published manual/specifications.
  Original Warrior Audio Labs implementation; no JoMoX code, text,
  artwork, algorithms' code, or branding (including the name "Moonwind")
  is used. Spin Semiconductor FV-1 programs are re-implemented
  equivalently in original C++, never copied.
- Tags: Effect, Filter, Sequencer, Utility

## Purpose in one paragraph

Tornado is a playable stereo filter instrument: two morphing OTA-style
multimode filters (per-filter LP/HP/BP/notch shapes, separate Q and
resonance) connectable Stereo / Parallel / Serial / Feedback /
Feedback-Parallel, a 16-program digital FX section woven into the analog
feedback paths, per-filter LFOs and envelope followers, two ADSRs
(filter and VCA), a 64-step filter sequencer recording cutoff/Q/resonance
trails per step per filter, dedicated pitch CV inputs letting both filters
also be played melodically in self-resonance, and six programmable CV
assignables. Touchpad emulation is explicitly out of scope (owner
decision): all editing is via knobs, focused step/value editors, and CV.

## Sources and measurement basis

- JoMoX Moonwind MkII manual (public PDF, extracted 2026-12-14 — full
  parameter ranges, FX program list with parameter names, sequencer and
  CV assignment tables) and JoMoX product/OS pages.
- Audio demos (JoMoX site, reviews, YouTube overviews) for character
  sign-off; no schematics exist publicly, so filter coefficients and FX
  voicing are builder approximations tuned by ear against the demos.
- Suite DSP assets reused as technique: BlueStar600 ZDF ladder (adapted
  to morphing multimode sections), Collider Synth poly/LFO/matrix
  patterns, DSQ/Tropic focused step editors and sequencer recording.

## Filters and topology (owner decisions)

- Two independent filters, each with dedicated live knobs (no filter
  selector editor): **Shape** (Low-pass / High-pass / Band-pass / Notch),
  **Cutoff** (log Hz), **Q** (narrowness), **Resonance**, **LFO Rate**,
  **LFO Amount**, **Envelope Follower Amount**.
- Morphing implementation (builder detail): cascaded ZDF one/two-pole
  sections whose coefficients crossfade LP↔HP per pole (Moog 4-pole →
  18 dB → Oberheim-like 2-pole continuum), separate Q and Resonance per
  hardware (Q=max with Resonance=0 is narrow-band without self-osc;
  Resonance>0 self-oscillates).
- **Topology selector**: Stereo, Parallel, Serial, Feedback,
  Feedback-Parallel — implemented as a gain/connection matrix between
  the two filter cores and the FX feedback input.
- **Filter 1 CV Input** and **Filter 2 CV Input** (owner addition,
  confirmed 2026-12-14): dedicated 1 V/oct pitch inputs summed into each
  filter's cutoff, so both filters can be played melodically and
  independently (hardware fixed-CV/MIDI-note behaviour).
- Inputs: Left/Mono and Right audio inputs (builder gain staging; the
  hardware Hi-Z guitar preamp becomes a fixed input gain trim in the
  manual, builder detail).

## FX section (owner decision: full set)

Sixteen programs, each with three parameters (spoken labels per program
from the manual's parameter names) plus shared **FX Feedback** amount:

1. Chorus+Reverb (Reverb Level, Chorus Rate, Chorus Mix)
2. Flanger+Reverb (Reverb Level, Flanger Rate, Flanger Mix)
3. Tremolo+Reverb (Reverb Level, Tremolo Rate, Tremolo Mix)
4. Pitch Shift (Pitch Shift)
5. Pitch Echo (Pitch Shift, Delay Time, Repetition)
6. Test (no FX)
7. Reverb 1 Open (Time, Highpass, Lowpass)
8. Reverb 2 Dense (Time, Highpass, Lowpass)
9. Stereo Delay (Delay Time L, Delay Time R, Pingpong)
10. Delay+Chorus (Delay Time, Delay Mix, Chorus Mix)
11. Wave Guide 1 (Pipe Pitch, Reflection Coefficient, Lowpass Filter)
12. Wave Guide 2 (Pipe A Pitch, Pipe B Pitch, Reflection Coefficient)
13. Bit Crusher (Bit Depth, Quantization Mix, Crushed+Chorus Mix)
14. Warp Tracker (Tracking VCO, VCO Mix, VCO+Chorus Mix)
15. Warp 2 (Pipes Pitch, LFO Rate, Warp Modulation)
16. Formant Voxer (Formant 1 Pitch, Formant 2 Pitch, Reverb Mix)

All algorithms are original C++ equivalents (modulated delays, pitch
shift/echo, FDN-style reverbs, waveguide pipes, bit-crush, formant
filters). **FX Feedback** routes the FX output back into the filter
network (analog-feedback behaviour), amount knob shared.

## Envelopes, LFOs, VCA

- **Envelope 1 (filter)** and **Envelope 2 (VCA)**: ADSRs (one invertable
  per hardware family behaviour — builder detail from manual), triggered
  by the shared Gate input and/or MIDI notes.
- **Envelope followers** (one per filter, from that filter's input
  signal, amount knobs above) — distinct from the ADSRs.
- **LFOs:** one per filter, 0.02 Hz–~1 kHz class, waveforms from the
  manual's 64-wave table (generated shapes incl. random/slew variants —
  builder detail: implement the named families, Phase 0 extracts the
  full 64-name list from the manual).
- **VCA level** knob; shared Gate input triggers both ADSRs (hardware
  behaviour); MIDI notes likewise.

## Sequencer (owner decisions)

- 64 steps max, pattern length in steps/bars (builder detail from manual:
  max 32 steps per bar, bars dynamic by steps-per-bar; clock divider to
  32nds), internal BPM or external clock, Run/Reset.
- Per step, per filter: **Cutoff, Q, Resonance** values. Playback sets
  those as the filters' base values per step (knob/LFO/CV/envelope still
  sum on top live).
- **Record mode (owner decision, corrected 2026-12-14): NO knob-trail
  recording.** Record snapshots the **fully effective** per-step values
  (knob + dedicated CV + assignable CV + LFO + envelope contributions at
  that step instant) for both filters into the pattern — performed by
  patching CV sources, pressing Record, and letting the pattern advance.
  One-level undo restores pre-record pattern values.
- Editing is by focused step editor only (no touchpad): step selector
  (step-in-bar + bar speech), per-filter value fields for the selected
  step, pattern length, transport. (Hardware touchpad editing is
  explicitly out of scope.)

## CV system

- **Fixed CV inputs:** Filter 1 CV, Filter 2 CV (1 V/oct pitch, above),
  plus hardware's fixed CV ins mapped to documented defaults where the
  manual identifies them (builder detail from manual extraction).
- **Six programmable CV assignables** (focused editor, SessionMod
  pattern): each has a destination (Filter 1/2 cutoff, Q, resonance,
  topology/FX parameters, VCA — final destination list from the manual
  in Phase 0) and an amount (−100%…+100%).
- **CV Outputs ×2** (hardware has 2 CV outs): fixed function per the
  manual — CV Output Left carries Filter 1’s effective internal cutoff
  CV (following sequencer, filter envelope, and LFOs), CV Output Right
  carries Filter 2’s. No source selectors.
- MIDI in (context-menu device): notes play both filters (pitch tracking
  + envelope triggers), CCs are *not* internally mapped (Rack MIDI-Map
  and ConFlyp target parameters by name, suite pattern).

## Panel and RackAccess requirements (non-negotiable)

- Wide panel (Collider/BlueStar class or wider), standard height.
  Bands: Inputs + Topology; Filter 1; Filter 2; Envelopes/VCA; FX;
  Sequencer transport + focused step editor; CV assignables (focused
  editor); outputs. Filter knobs dedicated per filter (always live);
  focused editors ONLY for sequencer steps and CV assignables (the two
  systems the hardware itself hides in menus).
- Creation order equals panel order band by band; scripted audit gate
  (bounds/duplicates/overlaps/labels/dead controls) before packaging;
  artwork generated from final coordinates; no hidden widgets, no
  mouse-only interactions (touchpad explicitly excluded).
- Real-unit spoken values throughout (Hz, Q/resonance class, ms/s, %,
  steps/bars, volts).

## Persistence and presets

- All state is parameters plus module JSON (sequencer patterns and CV
  assignable definitions) — Rack patch/preset files carry it unchanged
  between machines; MIDI device selections by name (rebindable).
- Factory presets (builder detail, tuned by ear): Init, Filter Dance,
  Self-Osc Melody, Feedback Wash. Final list in the implementation plan.

## Acceptance (by ear, RackAccess)

1. Each topology (Stereo/Parallel/Serial/Feedback/Feedback-Parallel)
   sounds distinct; FX feedback amount grows tape/waveguide character.
2. Per-pole morph: LP→BP→HP sweeps per filter; Q narrow-band whistle
   without resonance; self-oscillation at top of Resonance travel.
3. All 16 FX programs audible and correctly named, 3 parameters each.
4. Filter 1/2 CV inputs play the filters melodically and independently;
   shared Gate triggers both ADSRs; envelope followers track input level.
5. Sequencer: edited steps play back per filter; Record captures
   CV-performed effective values (incl. LFO/envelope contributions);
   Undo restores.
6. Assignable CV destinations audibly correct; CV outputs carry each
   filter's effective cutoff CV (sequencer/envelope/LFO follow).
7. Full tab walk in band order, every name specific, no dead controls,
   panel audit clean before packaging.
