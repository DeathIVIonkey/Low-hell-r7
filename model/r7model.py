"""Low Hell R-7 reference DSP model (Python prototype of the plugin core).

Method: modified nodal analysis with trapezoidal capacitor companions, reduced to a
state-space model whose states are the capacitor history currents. Each op-amp is
an ideal infinite-gain amplifier whose output is a voltage source; because the
network is linear, the output that makes v+ = v- has a closed form, and the op-amp
nonlinearity is applied to it as a rail saturation. IC1A does not see IC1B, so the
two outputs are solved in sequence with no iteration.
"""
import numpy as np

def c_taper(rot):
    """500k C (reverse-log) taper: fraction of R between pin 1 and wiper, ~90% at noon."""
    return 1.0 - (81.0 ** (1.0 - rot) - 1.0) / 80.0

OPAMPS = {
    # headroom: volts below each rail at full swing; knee: sharpness of the clip (higher = harder)
    "TL072": dict(headroom=1.52, knee=60.0),
    "AD712": dict(headroom=1.30, knee=40.0),   # provisional, from datasheet swing; not yet SPICE-validated
}

NODES = ["in", "n1", "inp", "inm", "o1", "n2", "n3", "wl", "x", "tm", "o2", "t3", "t4", "y", "t5", "n6", "out"]
SOURCES = ["in", "o1", "o2"]          # vin, IC1A out, IC1B out

def components(level, tone, r7=10e3, rlevel=500e3, rtone=100e3, load=1e6):
    m = lambda r: max(r, 1.0)
    k = c_taper(level)
    R = [("in", None, 1e6), ("n1", "inp", 10e3), ("inp", None, 3.9e6),
         ("inm", "o1", 330e3), ("n2", "o1", 100e3), ("inm", "n3", r7),
         ("n3", "wl", m(rlevel * (1 - k))), ("x", "wl", m(rlevel * k)), ("o1", "x", 47e3),
         ("tm", "o2", 18e3), ("tm", "t3", m(rtone * (1 - tone))), ("tm", "y", m(rtone * tone)),
         ("t3", "t4", 3.3e3), ("y", "t5", 3.3e3), ("o2", "n6", 1e3), ("out", None, 100e3), ("out", None, load)]
    C = [("in", "n1", 10e-9), ("inm", "n2", 22e-9), ("inm", "o1", 120e-12), ("wl", None, 10e-6),
         ("tm", "o2", 120e-12), ("t4", None, 22e-9), ("o2", "y", 100e-9), ("t5", None, 10e-6),
         ("n6", "out", 1e-6)]
    return R, C

class R7Model:
    def __init__(self, fs, level=0.5, tone=0.5, vrail=16.0, r7=10e3, opamp="TL072"):
        self.fs = fs
        self.set_params(level, tone, vrail, r7, opamp)
        self.h = np.zeros(self.nc)

    def set_params(self, level, tone, vrail=16.0, r7=10e3, opamp="TL072"):
        T = 1.0 / self.fs
        R, C = components(level, tone, r7)
        n, ns = len(NODES), len(SOURCES)
        idx = {nm: i for i, nm in enumerate(NODES)}
        M = np.zeros((n + ns, n + ns))
        def stamp(a, b, g):
            for p, s in ((a, 1), (b, -1)):
                if p is None: continue
                for q, t in ((a, 1), (b, -1)):
                    if q is None: continue
                    M[idx[p], idx[q]] += s * t * g
        for a, b, r in R: stamp(a, b, 1.0 / r)
        g = np.array([2 * c / T for _, _, c in C])
        for (a, b, _), gc in zip(C, g): stamp(a, b, gc)
        for j, s in enumerate(SOURCES):
            M[idx[s], n + j] = 1; M[n + j, idx[s]] = 1
        Mi = np.linalg.inv(M)
        nc = len(C)
        Pc = np.zeros((n + ns, nc))           # history current injection
        Kc = np.zeros((nc, n + ns))           # capacitor voltage readout
        for j, (a, b, _) in enumerate(C):
            Pc[idx[a], j] += 1; Kc[j, idx[a]] += 1
            if b is not None: Pc[idx[b], j] -= 1; Kc[j, idx[b]] -= 1
        Pu = np.zeros((n + ns, ns)); Pu[n:, :] = np.eye(ns)
        X_h, X_u = Mi @ Pc, Mi @ Pu           # x = X_h h + X_u u
        def row(name): return X_h[idx[name]], X_u[idx[name]]
        dh1 = row("inp")[0] - row("inm")[0]; du1 = row("inp")[1] - row("inm")[1]
        dh2 = row("x")[0] - row("tm")[0];   du2 = row("x")[1] - row("tm")[1]
        assert abs(du1[2]) < 1e-12, "IC1A must not depend on IC1B"
        self.dh1, self.du1, self.dh2, self.du2 = dh1, du1, dh2, du2
        self.Sh, self.Su = 2 * g[:, None] * (Kc @ X_h) - np.eye(nc), 2 * g[:, None] * (Kc @ X_u)
        self.yh, self.yu = X_h[idx["out"]], X_u[idx["out"]]
        self.oh = {k: X_h[idx[k]] for k in ("o1", "x", "o2")}
        self.nc = nc
        op = OPAMPS[opamp]
        self.vsat = max(vrail - op["headroom"], 0.5); self.knee = op["knee"]

    def sat(self, v):
        s, k = self.vsat, self.knee
        return v / (1.0 + np.abs(v / s) ** k) ** (1.0 / k)

    def linear_ss(self):
        """Closed-loop state space (A,B,C,D) with ideal unsaturated op-amps."""
        a1 = -self.dh1 / self.du1[1]; b1 = -self.du1[0] / self.du1[1]          # vo1 = a1.h + b1 vin
        e = self.dh2 + self.du2[1] * a1; f = self.du2[0] + self.du2[1] * b1     # vd2 = e.h + f vin + du2[2] vo2
        a2 = -e / self.du2[2]; b2 = -f / self.du2[2]
        Ka = np.vstack([np.zeros_like(a1), a1, a2]); Kb = np.array([1.0, b1, b2])
        A = self.Sh + self.Su @ Ka; B = self.Su @ Kb
        Cy = self.yh + self.yu @ Ka; Dy = self.yu @ Kb
        return A, B, Cy, Dy

    def freq_response(self, f):
        A, B, Cy, Dy = self.linear_ss()
        z = np.exp(2j * np.pi * np.asarray(f) / self.fs)
        I = np.eye(len(B))
        return np.array([Cy @ np.linalg.solve(zz * I - A, B) + Dy for zz in z])

    def process(self, x):
        h = self.h; y = np.empty_like(x); o1 = np.empty_like(x); o2 = np.empty_like(x)
        dh1, du1, dh2, du2 = self.dh1, self.du1, self.dh2, self.du2
        for i, vin in enumerate(x):
            v1 = self.sat(-(dh1 @ h + du1[0] * vin) / du1[1])
            v2 = self.sat(-(dh2 @ h + du2[0] * vin + du2[1] * v1) / du2[2])
            u = np.array([vin, v1, v2])
            y[i] = self.yh @ h + self.yu @ u; o1[i] = v1; o2[i] = v2
            h = self.Sh @ h + self.Su @ u
        self.h = h
        return y, o1, o2
