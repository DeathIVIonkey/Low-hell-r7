import sys, os, numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(__file__))); sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "spice"))
import r7, r7model
worst = 0
for L in (0.1, 0.5, 0.9, 1.0):
    for T in (0.0, 0.5, 1.0):
        d = r7.ac(level=L, tone=T)
        f = d["frequency"]; sel = (f >= 20) & (f <= 20000)
        m = r7model.R7Model(192000, level=L, tone=T)
        H = 20 * np.log10(np.abs(m.freq_response(f[sel])))
        err = H - d["vdbout"][sel]; i = np.argmax(abs(err))
        worst = max(worst, abs(err[i]))
        print(f"L={L} T={T}: max err {err[i]:+.3f} dB at {f[sel][i]:.0f} Hz")
print("worst", worst)
