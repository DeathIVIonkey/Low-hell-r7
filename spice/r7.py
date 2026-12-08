"""Low Hell R-7 (from EAE '30V fx10' schematic) ngspice netlist generator + runner."""
import subprocess, tempfile, os, numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))

def c_taper(rot):
    """C (reverse-log) taper: fraction of R between pin 1 and wiper at knob rotation 0..1 (~90% at noon)."""
    return 1 - (81**(1 - rot) - 1) / 80

def netlist(level=0.5, taper=True, tone=0.5, vrail=16.0, rlevel=500e3, rtone=100e3, r7=10e3,
            analysis="ac", src="", load=1e6):
    m = lambda r: max(r, 1.0)
    # LEVEL pot: pin1 = node X (IC1B +), pin3 = R7 end (CW, assumed max), wiper -> C7 -> GND
    k = c_taper(level) if taper else level
    lu, ll = m(rlevel*k), m(rlevel*(1-k))
    # TONE pot: pin3 (CW, assumed bright) -> R10/C14 ; pin1 -> node Y (C9/R13) ; wiper -> IC1B -
    tl, tr = m(rtone*(1-tone)), m(rtone*tone)
    return f"""* Low Hell R-7 - transcription of EAE 30V fx10 audio path
.include {HERE}/tl072.lib
VP va 0 DC {vrail}
VN vna 0 DC {-vrail}
{src}
R1  in 0 1Meg
C1  in n1 10n
R2  n1 inp 10k
R3  inp 0 3.9Meg
XU1A inp inm va vna o1 TL072
R5  inm o1 330k
C2  inm n2 22n
R6  n2 o1 100k
C3  inm o1 120p
R7  inm n3 {r7}
* LEVEL pot (combined gain + level)
RLL n3 wl {ll}
RLU x  wl {lu}
C7  wl 0 10u
R9  o1 x 47k
XU1B x tm va vna o2 TL072
C13 tm o2 120p
R11 tm o2 18k
* TONE pot
RTL tm t3 {tl}
RTR tm y  {tr}
R10 t3 t4 3.3k
C14 t4 0 22n
C9  o2 y 100n
R13 y  t5 3.3k
C16 t5 0 10u
R12 o2 n6 1k
C18 n6 out 1u
R14 out 0 100k
RLOAD out 0 {load}
.options reltol=1e-4
{analysis}
.end
"""

def run(net, cmds):
    with tempfile.TemporaryDirectory() as d:
        f = os.path.join(d, "c.cir"); out = os.path.join(d, "o.txt")
        ctl = net.replace(".end\n", f".control\nset wr_singlescale\nset wr_vecnames\nrun\n{cmds.format(out=out)}\nquit\n.endc\n.end\n")
        open(f, "w").write(ctl)
        p = subprocess.run(["ngspice", "-b", f], capture_output=True, text=True)
        if not os.path.exists(out):
            raise RuntimeError(p.stdout[-3000:] + p.stderr[-3000:])
        return np.genfromtxt(out, names=True)

def ac(**kw):
    net = netlist(analysis=".ac dec 60 10 40k", src="VIN in 0 DC 0 AC 1", **kw)
    d = run(net, "wrdata {out} vdb(out) vp(out) vdb(o1) vdb(x) vdb(o2) vdb(o2)-vdb(x)")
    return d

def tran(amp=0.5, freq=1000, cycles=6, **kw):
    T = cycles/freq; step = 1/(freq*400)
    net = netlist(analysis=f".tran {step} {T+0.25} 0.25 {step}",
                  src=f"VIN in 0 DC 0 SIN(0 {amp} {freq})", **kw)
    return run(net, "wrdata {out} v(in) v(o1) v(x) v(o2) v(out)")
