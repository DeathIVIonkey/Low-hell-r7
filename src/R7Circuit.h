#pragma once
#include <array>
#include <cstddef>
#include <functional>

namespace lowhell
{
/** Circuit-level model of the R-7 audio path (two op-amp stages).

    Modified nodal analysis with trapezoidal capacitor companions, reduced to a
    state-space model whose states are the capacitor history currents. Each op-amp
    is an ideal amplifier: the output that makes v+ = v- has a closed form because
    the network is linear, and the rail saturation is applied to that value. IC1A
    does not see IC1B, so both outputs are solved in sequence with no iteration.

    Matches ngspice (TL072 macromodel) within 0.1 dB from 20 Hz to 20 kHz at 192 kHz.
    Mirrors model/r7model.py. All voltages are in volts. */
class R7Circuit
{
public:
    enum class OpAmp { TL072 = 0, AD712 = 1 };

    struct Params
    {
        double level = 0.5;    // knob rotation 0..1, 500k C taper
        double tone  = 0.5;    // knob rotation 0..1, 100k B taper, 1 = bright
        double railVolts = 16.0; // each rail, so total supply is twice this
        double r7 = 10e3;      // max gain trim
        OpAmp opAmp = OpAmp::TL072;

        bool operator== (const Params& o) const
        {
            const std::equal_to<double> eq;
            return eq (level, o.level) && eq (tone, o.tone) && eq (railVolts, o.railVolts) && eq (r7, o.r7) && opAmp == o.opAmp;
        }
        bool operator!= (const Params& o) const { return ! (*this == o); }
    };

    static constexpr std::size_t numCaps = 9;

    void prepare (double sampleRate);
    void setParams (const Params& p);
    const Params& getParams() const noexcept { return params; }
    void reset() noexcept { h.fill (0.0); }

    double processSample (double vin) noexcept
    {
        double a = du1[0] * vin, b = du2[0] * vin;
        for (std::size_t i = 0; i < numCaps; ++i) { a += dh1[i] * h[i]; b += dh2[i] * h[i]; }
        const double v1 = saturate (-a / du1[1]);
        const double v2 = saturate (-(b + du2[1] * v1) / du2[2]);

        double y = yu[0] * vin + yu[1] * v1 + yu[2] * v2;
        std::array<double, numCaps> hn {};
        for (std::size_t i = 0; i < numCaps; ++i)
        {
            y += yh[i] * h[i];
            double s = Su[i][0] * vin + Su[i][1] * v1 + Su[i][2] * v2;
            for (std::size_t j = 0; j < numCaps; ++j)
                s += Sh[i][j] * h[j];
            hn[i] = s;
        }
        h = hn;
        lastOp1 = v1; lastOp2 = v2;
        return y;
    }

    double getLastOpAmp1() const noexcept { return lastOp1; }
    double getLastOpAmp2() const noexcept { return lastOp2; }

    /** 500k C taper: fraction of the track between pin 1 and the wiper at a rotation. */
    static double cTaper (double rotation);

private:
    double saturate (double v) const noexcept;
    void rebuild();

    double fs = 48000.0;
    Params params;
    double vsat = 14.48, knee = 60.0;
    std::array<double, numCaps> h {};
    double Sh[numCaps][numCaps] {}, Su[numCaps][3] {};
    double yh[numCaps] {}, yu[3] {};
    double dh1[numCaps] {}, du1[3] {}, dh2[numCaps] {}, du2[3] {};
    double lastOp1 = 0.0, lastOp2 = 0.0;
};
} // namespace lowhell
