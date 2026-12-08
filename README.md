# Low Hell R-7

AU/VST3 plugin (macOS + Windows) modelled on the EAE "30V fx10" boost circuit.

- `spice/` ngspice netlist generator (`r7.py`), TL072 macromodel, default netlist
- `run_sims.py` frequency-response and clipping sweeps, writes `plots/`
- Pots: LEVEL 500k C taper (gain + level), TONE 100k B taper

Run: `python3 run_sims.py` (needs ngspice, numpy, matplotlib).
