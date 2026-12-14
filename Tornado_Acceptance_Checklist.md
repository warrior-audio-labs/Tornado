# Tornado Acceptance Checklist (owner ear tests, VoiceOver + Rack)

Restart Rack after install. All tests with a fresh module unless noted.
Reference audio: JoMoX Moonwind MkII demos (JoMoX site, reviews, video).

## Filters and topology

- [ ] Each filter’s Shape (LP/HP/BP/Notch) sweeps audibly per pole morph;
      Q narrows without self-oscillation at Resonance 0; Resonance top
      end self-oscillates musically and pitch-tracks.
- [ ] Topology selector: Stereo, Parallel, Serial, Feedback, and
      Feedback-Parallel each sound distinct; feedback extremes stay
      bounded (no runaway/NaN crackle).

## FX section

- [ ] All 16 programs selectable by spoken name, each with its three
      named parameters actually changing the sound as the manual describes.
- [ ] FX Feedback amount grows tape-echo/waveguide character into the
      filters without instability.

## Envelopes, LFOs, VCA

- [ ] Envelope 1 (filter) and Envelope 2 (VCA) times speak in ms/s and
      behave exponentially; shared Gate triggers both.
- [ ] Per-filter envelope followers track input level (quiet/loud test).
- [ ] LFO waveforms incl. random/slew shapes sound as named; audio-rate
      LFO usable for FM-ish timbres.

## Playing the filters

- [ ] Filter 1 CV and Filter 2 CV inputs play each filter melodically
      and independently in self-resonance (two different CV sources).
- [ ] MIDI notes track both filters and trigger envelopes.

## Sequencer

- [ ] Edited steps play back per filter (cutoff/Q/resonance per step,
      both filters), pattern length respected.
- [ ] Record: patch CV sources to parameters, press Record, let it run —
      pattern captures the performed effective values (incl. LFO/envelope
      contributions at each step); playback reproduces them. Undo
      restores the pre-record pattern.
- [ ] No touchpad behaviour anywhere (by design); all editing via the
      focused step editor.

## CV system and outputs

- [ ] Each of the six assignable CVs reaches its spoken destination with
      bipolar amount; CV Outputs 1–2 carry their selected sources.
- [ ] External audio through either input path sounds clean (level trim).

## Spoken values, tab order, persistence

- [ ] Full tab walk in band order; every name specific (no bare
      “Parameter 1” without its algorithm context), no dead controls.
- [ ] Save patch/preset, reload after restart: sequencer pattern, CV
      assignments, filter and FX settings identical.
