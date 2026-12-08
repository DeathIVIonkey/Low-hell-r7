"""Regenerate tests/data from ngspice. Run from the repo root: python3 tests/make_reference.py"""
import os, sys, json, numpy as np
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "spice")); import r7
OUT = os.path.join(ROOT, "tests", "data"); os.makedirs(OUT, exist_ok=True)
manifest = {"ac": [], "tran": []}
for i, (L, T, R7) in enumerate([(0.1, .5, 10e3), (.5, .5, 10e3), (1, 0, 10e3), (1, .5, 10e3), (1, 1, 10e3), (.75, .25, 4.7e3)]):
    d = r7.ac(level=L, tone=T, r7=R7); f = d["frequency"]; s = (f >= 20) & (f <= 20000)
    name = f"ac_{i}.csv"
    np.savetxt(os.path.join(OUT, name), np.c_[f[s], d["vdbout"][s]], delimiter=",", fmt="%.6g")
    manifest["ac"].append(dict(file=name, level=L, tone=T, r7=R7, rail=16.0))
for i, c in enumerate([dict(amp=1.0, freq=100, level=1.0, tone=0.0, vrail=16.0),
                       dict(amp=4.0, freq=1000, level=1.0, tone=0.5, vrail=16.0),
                       dict(amp=0.6, freq=3000, level=1.0, tone=1.0, vrail=16.0),
                       dict(amp=2.0, freq=1000, level=1.0, tone=0.5, vrail=12.0)]):
    d = r7.tran(cycles=3, **c); name = f"tran_{i}.csv"
    np.savetxt(os.path.join(OUT, name), np.c_[d["time"], d["vout"]], delimiter=",", fmt="%.8g")
    manifest["tran"].append(dict(file=name, r7=10e3, **c))
json.dump(manifest, open(os.path.join(OUT, "manifest.json"), "w"), indent=1)
# flat manifest the C++ test can read without a JSON parser
with open(os.path.join(OUT, "manifest.txt"), "w") as fh:
    for e in manifest["ac"]: fh.write(f"ac {e['file']} {e['level']} {e['tone']} {e['r7']} {e['rail']} 0 0\n")
    for e in manifest["tran"]: fh.write(f"tran {e['file']} {e['level']} {e['tone']} {e['r7']} {e['vrail']} {e['amp']} {e['freq']}\n")
