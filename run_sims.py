import sys, os, json, numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "spice"))
import r7
import matplotlib; matplotlib.use("Agg")
import matplotlib.pyplot as plt
RAMP = ["#84b9f3", "#519ced", "#257de0", "#1b64be", "#0f4a96", "#0e3d7e"]
CAT = ["#257de0", "#f47230", "#00b894", "#f2a600"]
INK, INK2, GRID = "#1f1f1f", "#6b6b6b", "#e6e6e6"
plt.rcParams.update({"font.size": 10, "axes.edgecolor": INK2, "axes.labelcolor": INK, "xtick.color": INK2,
    "ytick.color": INK2, "axes.grid": True, "grid.color": GRID, "axes.spines.top": False,
    "axes.spines.right": False, "lines.linewidth": 2, "legend.frameon": False})
OUT = "plots"; res = {}
def at(d, f, k): return float(d[k][np.argmin(abs(d["frequency"] - f))])

def fr_plot(name, title, key, vals, kwfn, col="vdbout", lab=lambda v: f"{v:.2f}"):
    fig, ax = plt.subplots(figsize=(8, 4.6)); rows = []
    for i, v in enumerate(vals):
        d = r7.ac(**kwfn(v))
        ax.semilogx(d["frequency"], d[col], color=RAMP[min(i, 5)], label=lab(v))
        rows.append({key: v, **{f"{f}Hz": round(at(d, f, col), 2) for f in (30, 100, 1000, 3000, 10000)}})
    ax.set_xlim(10, 40e3); ax.set_xlabel("Frequency (Hz)"); ax.set_ylabel("Gain (dB)")
    ax.set_title(title, loc="left", color=INK); ax.legend(title=key, ncol=2, fontsize=9)
    fig.tight_layout(); fig.savefig(f"{OUT}/{name}.png", dpi=140); plt.close(fig); res[name] = rows

L = [0.1, 0.25, 0.5, 0.75, 0.9, 1.0]; T = [0.0, 0.25, 0.5, 0.75, 1.0]
fr_plot("01_level_sweep", "Input to output, LEVEL knob rotation (500k C taper), TONE noon", "LEVEL", L, lambda v: dict(level=v, tone=0.5))
fr_plot("02_level_gainstage", "IC1A stage only, LEVEL knob rotation (500k C taper)", "LEVEL", L, lambda v: dict(level=v, tone=0.5), col="vdbo1")
fr_plot("03_tone_sweep", "Input to output, TONE rotation (100k B), LEVEL max", "TONE", T, lambda v: dict(level=1.0, tone=v))
fr_plot("04_tone_stage", "IC1B tone stage only, TONE rotation (100k B)", "TONE", T,
        lambda v: dict(level=1.0, tone=v), col="vdbo2vdbx")
fr_plot("05_r7_mod", "Max gain trim (R7) at LEVEL max", "R7", [4.7e3, 10e3, 22e3],
        lambda v: dict(level=1.0, tone=0.5, r7=v), lab=lambda v: f"{v/1e3:g}k")

# transient: clipping at each op-amp
def tran_plot(name, title, amps, freq=1000, **kw):
    fig, axs = plt.subplots(1, len(amps), figsize=(4 * len(amps), 3.6), sharey=True); rows = []
    for ax, a in zip(axs, amps):
        d = r7.tran(amp=a, freq=freq, cycles=3, **{"level": 1.0, **kw}); t = (d["time"] - d["time"][0]) * 1e3
        for k, c, lb in [("vo1", CAT[0], "IC1A out"), ("vo2", CAT[1], "IC1B out"), ("vout", CAT[2], "Jack out")]:
            ax.plot(t, d[k], color=c, label=lb, lw=1.6)
        ax.set_title(f"{a:g} V peak in", loc="left", color=INK, fontsize=10); ax.set_xlabel("ms")
        rows.append({"amp": a, **{k: [round(float(d[k].min()), 2), round(float(d[k].max()), 2)] for k in ("vo1", "vo2", "vout")}})
    axs[0].set_ylabel("Volts"); axs[0].legend(fontsize=8, loc="lower left")
    fig.suptitle(title, x=0.01, ha="left", color=INK); fig.tight_layout(); fig.savefig(f"{OUT}/{name}.png", dpi=140); plt.close(fig)
    res[name] = rows

tran_plot("06_clip_1k_max", "1 kHz, LEVEL 1.0, TONE 0.5, rails ±16 V", [0.3, 1.0, 2.0, 4.0])
tran_plot("07_clip_100hz_max", "100 Hz, LEVEL 1.0, TONE 0.5, rails ±16 V", [0.3, 0.6, 1.0, 2.0], freq=100)
tran_plot("08_clip_bassmax", "100 Hz, LEVEL 1.0, TONE 0 (dark end), rails ±16 V", [0.2, 0.5, 1.0], freq=100, tone=0.0)
tran_plot("09_clip_12v", "1 kHz, LEVEL 1.0, TONE 0.5, sagged rails ±12 V", [0.5, 1.0, 2.0], vrail=12.0)

# clip threshold: smallest input (1kHz & 100Hz) where any op-amp output is within 0.3 V of its swing limit
def headroom(freq, vrail, **kw):
    swing = None; out = []
    for a in np.geomspace(0.05, 8, 28):
        d = r7.tran(amp=a, freq=freq, cycles=2, vrail=vrail, **kw)
        out.append((a, float(np.abs(d["vo1"]).max()), float(np.abs(d["vo2"]).max())))
    return out
hr = {}
for (f, vr, tone) in [(1000, 16, .5), (100, 16, .5), (100, 16, 0.0), (3000, 16, 1.0), (1000, 12, .5)]:
    hr[f"{f}Hz_rail{vr}_tone{tone}"] = headroom(f, vr, level=1.0, tone=tone)
res["headroom"] = hr
json.dump(res, open(f"{OUT}/results.json", "w"), indent=1)
