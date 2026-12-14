# Tornado — project notes

Accessible playable stereo filter-tracker instrument (conceptual clone of
the JoMoX Moonwind MkII architecture), Warrior Audio Labs, slug `Tornado` (display name “Tornado Filter Unit”).
Design contract: `Tornado_Design_Spec.md`; frozen controls will live in a
control spec added at scaffold time; build phases:
`Tornado_Implementation_Plan.md`; owner ear tests:
`Tornado_Acceptance_Checklist.md`. Research basis:
`../VCV Rack accessible modules/Jomox Effects Research.md` and the
extracted MkII manual (`Tornado_Manual_Tables.md`, Phase 0 output).

Suite rules in the workspace root AGENTS.md apply in full (RackAccess
first, standard widgets only, creation order = panel order, real-unit
spoken values, append-only enums, manifest ABI-major packaging gate,
completion sweeps before done).

Key decisions (2026-12-14): full MkII scope minus touchpad (explicitly
excluded — focused step/value editors only); dedicated per-filter knobs
always live; focused editors only for sequencer steps and CV assignables;
full 16-program FX set as original equivalents; sequencer Record captures
fully effective per-step values (CV/LFO/envelope included, no knob-trail
recording); independent Filter 1/2 pitch CV inputs with shared gate
envelopes. Name avoids JoMoX/Moonwind trademarks.
