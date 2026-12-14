# Tornado Filter Unit

This is the Tornado filter unit. A unique filter module plugin for VCV rack. It has multi-mode stereo filters with multiple envelopes and LFOs that you can step sequence with a 64-step sequencer. The LFOs, envelopes and filters can be controlled by CV. And you can record this CV into the module for playback. It also has a sixteen-program effects section woven into the filters' feedback paths, dedicated pitch CV inputs for playing each filter, and six assignable CV inputs you can route to almost any parameter. This module is fully compatible with the Rack Access Accessibility solution. And should be one hundred% usable by blind screen reader users. It was vibe coded with AI, open code specifically. I am not a software developer and I do not claim to be one. If you are a user, please feel free to enjoy this plugin and report back any bugs or errors that you find. And if you are a developer and feel that you can meaningfully contribute to this project, then please submit your contributions for review.

An accessible stereo filter-tracker instrument for VCV Rack, built
RackAccess-first in the BlueStar600/Collider manner. Two morphing OTA-style
multimode filters (per-filter shape, Q, and resonance) connect Stereo /
Parallel / Serial / Feedback / Feedback-Parallel into a 16-program effects
section with analog-style FX feedback, dual ADSRs, per-filter LFOs and
envelope followers, a 64-step sequencer that steps cutoff/Q/resonance for
both filters, dedicated pitch CV inputs for playing each filter, and six
programmable CV assignables. No touchpad: every edit is by knob, focused
step/value editor, or CV — nothing mouse-only.

## Using Tornado Filter Unit with VoiceOver and RackAccess

Tab order follows the panel bands: topology and input routing; Filter 1
(Shape, Cutoff, Q, Resonance, LFO Rate/Wave/Amount, Envelope Follower
Amount — all dedicated, always live); Filter 2 (the same, its own knobs);
Filter Envelope and VCA Envelope ADSRs; FX (Algorithm by spoken program
name, three parameters spoken per algorithm, FX feedback amount);
sequencer transport and the focused step editor (Step selector speaking
step-in-bar and bar, then Filter 1/2 Cutoff/Q/Resonance values for the
selected step); the assignable-CV focused editor; and master/outputs.

**Playing the filters:** Filter 1 CV Input and Filter 2 CV Input accept
1 V/octave pitch summed into each filter’s cutoff, so two melodic CV
sources can play both filters independently in self-resonance under the
shared gate/envelopes. **Record** snapshots the fully effective per-step
values (knob + CV +LFO + envelope contributions) for both filters into the
pattern while it runs; **Undo** restores the pre-record pattern. Step
values play back as bases with live modulation still summing on top.

## Controls reference (summary)

| Group | Key controls | Spoken values |
|---|---|---|
| Topology | Filter Routing, Input Routing | mode names |
| Filters ×2 | Shape, Cutoff, Q, Resonance, LFO Rate/Wave/Amount, Env Follower | Hz, Q class, %, waveform names |
| Envelopes | Filter Env ADSR + amounts L/R, VCA Env ADSR | ms/s, % |
| FX | Algorithm (16), Parameters 1–3, FX Feedback | program/parameter names, % |
| Sequencer | Run, BPM, Division, Length, Record, Undo, Step editor | BPM, steps/bars, Hz/ms values |
| CV assignables | Selector 1–6, Destination, Amount | destination names, % |

Full frozen control contract: `Tornado_Control_Spec.md`; manual tables:
`Tornado_Manual_Tables.md`.

## Ports

| Port | Type | Notes |
|---|---|---|
| Left Input / Right Input | audio in stereo | filter/FX input routing per panel |
| Filter 1 CV Input / Filter 2 CV Input | CV in | 1 V/oct pitch into each cutoff |
| Gate Input | CV in | triggers both ADSRs |
| VCA CV Input | CV in | plugged: VCA follows CV (0 V closed, +5 V open) |
| Clock Input | CV in | sequencer clock |
| Assignable CV Inputs 1–6 | CV in | focused-editor destinations |
| Left Output / Right Output | audio out | stereo mix |
| CV Output Left / Right | CV out | each filter’s effective cutoff CV |

## Building from source

Requirements: [VCV Rack](https://vcvrack.com/) 2.x and the
[Rack SDK](https://vcvrack.com/downloads/) for your platform, plus GNU Make and a
C++11 compiler. This plugin has no extra dependencies.

```
export RACK_DIR=/path/to/Rack-SDK
make            # build plugin.dylib / plugin.dll / plugin.so
make dist       # create dist/Tornado-<version>-<os>-<cpu>.vcvplugin
make install    # build and install into your Rack user plugins folder
```

On Windows, build inside MSYS2 (mingw64 shell) with the Windows Rack SDK.
GitHub Actions builds all four packages (macOS x64 and ARM64, Windows x64,
Linux x64) on every push; pushing a tag such as `v2.0.0` publishes them as a
GitHub Release (the tag must match the version in `plugin.json` — the MAJOR
version must match the Rack ABI major, currently 2).

## Installation

Manual install: unzip the `.vcvplugin` package into Rack’s user plugins folder
(`Documents/Rack2/plugins-mac-arm64/` on macOS ARM64, `plugins-win-x64/` on
Windows, `plugins-lin-x64/` on Linux), then restart Rack. Or use `make install`
when building from source.

## Licence and origins

Tornado Filter Unit is free software under the **GNU General Public License
v3.0 or later** (see the `LICENSE` file). It is an original Warrior Audio
Labs implementation modelled on the JoMoX Moonwind MkII architecture from
published specifications. It is not a JoMoX product and uses no JoMoX code,
text, artwork, or branding; all effects are original re-implementations of
the documented program types.
