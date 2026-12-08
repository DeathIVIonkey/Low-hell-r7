import sys, os, numpy as np
sys.path.insert(0, os.path.dirname(__file__)); sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "spice"))
import r7, r7model
FS = 192000
cases = [dict(amp=1.0, freq=100, level=1.0, tone=0.0), dict(amp=4.0, freq=1000, level=1.0, tone=0.5),
         dict(amp=0.3, freq=1000, level=1.0, tone=0.5), dict(amp=0.6, freq=3000, level=1.0, tone=1.0),
         dict(amp=2.0, freq=1000, level=1.0, tone=0.5, vrail=12.0)]
for c in cases:
    c = dict(c); vr = c.pop("vrail", 16.0)
    d = r7.tran(cycles=3, vrail=vr, **c)
    t_sp = d["time"]
    m = r7model.R7Model(FS, level=c["level"], tone=c["tone"], vrail=vr)
    n = int(round(t_sp[-1] * FS)) + 1; t = np.arange(n) / FS
    y, o1, o2 = m.process(c["amp"] * np.sin(2 * np.pi * c["freq"] * t))
    yi = np.interp(t_sp, t, y)
    err = yi - d["vout"]; pk = np.abs(d["vout"]).max()
    print(c, f"rails ±{vr}: spice pk {pk:.2f} V, model pk {np.abs(yi).max():.2f} V, rms err {np.sqrt(np.mean(err**2))/pk*100:.2f}% of peak, max err {np.abs(err).max():.3f} V")
