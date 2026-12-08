# Low Hell R-7

AU and VST3 plugin (macOS and Windows) modelled at circuit level on the EAE "30V fx10"
boost: a TL072 gain stage whose LEVEL pot sets both gain and output level, followed by a
one-knob active tilt tone stage, running on a ~±16 V charge-pump supply.

![R-7 editor](docs/editor.png)

## Controls

| Where | Control | Notes |
| --- | --- | --- |
| Top bar | Input | -24 to +24 dB. 0 dBFS = 1 V peak at the pedal input |
| Top bar | Output | -36 to +12 dB. 0 dB passes the circuit's output volts as 0 dBFS = 1 V |
| Face | Level | 500k C taper: gain and level together |
| Face | Tone | 100k B taper: counter-clockwise dark, clockwise bright |
| Face | Op-amp switch | TL072 (up) or AD712 (down) |
| Bottom bar | Supply | 9 to 36 V total rail-to-rail (pedal: about 32 V) |
| Bottom bar | Max gain | R7 trim, 2.2k to 47k (pedal: 10k) |
| Bottom bar | Oversampling | 2x, 4x (default), 8x |

## How it works

`src/R7Circuit.*` builds the circuit's nodal equations from the real component values,
reduces them to a state-space model whose states are the nine capacitor histories, and
treats each op-amp as an ideal amplifier with a fitted rail-saturation curve. Because the
network is linear, each op-amp output has a closed form, so there is no iterative solver.
Matrices are rebuilt only while a knob moves. It runs inside JUCE's polyphase IIR
oversampler. About 2% of one core for stereo at 48 kHz with 4x oversampling (Linux CI box).

The AD712 setting uses datasheet swing figures and has not been checked against an AD712
SPICE model yet.

## Layout

- `spice/` ngspice netlist generator (`r7.py`), TL072 macromodel, default netlist
- `run_sims.py` Phase 1 sweeps and plots (`plots/`)
- `model/` Python reference model plus SPICE comparisons
- `src/` plugin source (circuit model, processor, editor)
- `tests/` C++ tests against SPICE reference data in `tests/data`
  (regenerate with `python3 tests/make_reference.py`)

## Build

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release
```

JUCE 8.0.15 is fetched at configure time. JUCE is dual-licensed (AGPLv3 or commercial);
a closed-source release of this plugin needs a JUCE commercial licence.
