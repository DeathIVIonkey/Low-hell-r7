#include "R7Circuit.h"
#include <cmath>
#include <algorithm>
#include <vector>

namespace lowhell
{
namespace
{
    enum Node { IN, N1, INP, INM, O1, N2, N3, WL, X, TM, O2, T3, T4, Y, T5, N6, OUT, NUM_NODES };
    constexpr int GND = -1;
    constexpr int numSources = 3; // vin, IC1A out, IC1B out
    constexpr int dim = NUM_NODES + numSources;
    constexpr int sourceNodes[numSources] = { IN, O1, O2 };

    struct OpAmpSpec { double headroom, knee; };
    // TL072 fitted to the TI macromodel in ngspice; AD712 is provisional (datasheet swing).
    constexpr OpAmpSpec opAmpSpecs[2] = { { 1.52, 60.0 }, { 1.30, 40.0 } };

    using Matrix = std::vector<std::vector<double>>;

    void stamp (Matrix& M, int a, int b, double g)
    {
        if (a != GND) M[(size_t) a][(size_t) a] += g;
        if (b != GND) M[(size_t) b][(size_t) b] += g;
        if (a != GND && b != GND) { M[(size_t) a][(size_t) b] -= g; M[(size_t) b][(size_t) a] -= g; }
    }

    /** Solves M X = B in place (B becomes X) with partial pivoting. */
    void solve (Matrix M, Matrix& B)
    {
        const size_t n = M.size(), m = B[0].size();
        for (size_t c = 0; c < n; ++c)
        {
            size_t p = c;
            for (size_t r = c + 1; r < n; ++r)
                if (std::abs (M[r][c]) > std::abs (M[p][c])) p = r;
            std::swap (M[c], M[p]); std::swap (B[c], B[p]);
            const double inv = 1.0 / M[c][c];
            for (size_t r = 0; r < n; ++r)
            {
                if (r == c) continue;
                const double f = M[r][c] * inv;
                for (size_t k = c; k < n; ++k) M[r][k] -= f * M[c][k];
                for (size_t k = 0; k < m; ++k) B[r][k] -= f * B[c][k];
            }
        }
        for (size_t r = 0; r < n; ++r)
        {
            const double inv = 1.0 / M[r][r];
            for (size_t k = 0; k < m; ++k) B[r][k] *= inv;
        }
    }
} // namespace

double R7Circuit::cTaper (double rotation)
{
    rotation = std::clamp (rotation, 0.0, 1.0);
    return 1.0 - (std::pow (81.0, 1.0 - rotation) - 1.0) / 80.0;
}

void R7Circuit::prepare (double sampleRate)
{
    fs = sampleRate;
    rebuild();
    reset();
}

void R7Circuit::setParams (const Params& p)
{
    if (p == params) return;
    params = p;
    rebuild();
}

double R7Circuit::saturate (double v) const noexcept
{
    const double r = std::abs (v) / vsat;
    if (r < 0.6) return v; // below the knee the correction is under 1e-13
    return v / std::pow (1.0 + std::pow (r, knee), 1.0 / knee);
}

void R7Circuit::rebuild()
{
    const double T = 1.0 / fs;
    auto minR = [] (double r) { return std::max (r, 1.0); };
    const double k = cTaper (params.level);
    const double rLevel = 500e3, rTone = 100e3, tone = std::clamp (params.tone, 0.0, 1.0);

    struct Part { int a, b; double v; };
    const Part resistors[] = {
        { IN, GND, 1e6 }, { N1, INP, 10e3 }, { INP, GND, 3.9e6 },
        { INM, O1, 330e3 }, { N2, O1, 100e3 }, { INM, N3, params.r7 },
        { N3, WL, minR (rLevel * (1.0 - k)) }, { X, WL, minR (rLevel * k) }, { O1, X, 47e3 },
        { TM, O2, 18e3 }, { TM, T3, minR (rTone * (1.0 - tone)) }, { TM, Y, minR (rTone * tone) },
        { T3, T4, 3.3e3 }, { Y, T5, 3.3e3 }, { O2, N6, 1e3 }, { OUT, GND, 100e3 }, { OUT, GND, 1e6 } };
    const Part caps[numCaps] = {
        { IN, N1, 10e-9 }, { INM, N2, 22e-9 }, { INM, O1, 120e-12 }, { WL, GND, 10e-6 },
        { TM, O2, 120e-12 }, { T4, GND, 22e-9 }, { O2, Y, 100e-9 }, { T5, GND, 10e-6 }, { N6, OUT, 1e-6 } };

    Matrix M (dim, std::vector<double> (dim, 0.0));
    for (auto& r : resistors) stamp (M, r.a, r.b, 1.0 / r.v);
    double g[numCaps];
    for (size_t i = 0; i < numCaps; ++i) { g[i] = 2.0 * caps[i].v / T; stamp (M, caps[i].a, caps[i].b, g[i]); }
    for (int j = 0; j < numSources; ++j)
    {
        M[(size_t) sourceNodes[j]][(size_t) (NUM_NODES + j)] = 1.0;
        M[(size_t) (NUM_NODES + j)][(size_t) sourceNodes[j]] = 1.0;
    }

    // Right-hand sides: one column per capacitor history current, then one per source.
    Matrix S (dim, std::vector<double> (numCaps + numSources, 0.0));
    for (size_t i = 0; i < numCaps; ++i)
    {
        if (caps[i].a != GND) S[(size_t) caps[i].a][i] += 1.0;
        if (caps[i].b != GND) S[(size_t) caps[i].b][i] -= 1.0;
    }
    for (int j = 0; j < numSources; ++j) S[(size_t) (NUM_NODES + j)][numCaps + (size_t) j] = 1.0;
    solve (M, S); // now node voltages = S * [h; u]

    auto nodeRow = [&] (int node, size_t col) { return node == GND ? 0.0 : S[(size_t) node][col]; };
    for (size_t c = 0; c < numCaps + numSources; ++c)
    {
        const double d1 = nodeRow (INP, c) - nodeRow (INM, c);
        const double d2 = nodeRow (X, c) - nodeRow (TM, c);
        const double yo = nodeRow (OUT, c);
        if (c < numCaps) { dh1[c] = d1; dh2[c] = d2; yh[c] = yo; }
        else { du1[c - numCaps] = d1; du2[c - numCaps] = d2; yu[c - numCaps] = yo; }

        for (size_t i = 0; i < numCaps; ++i)
        {
            const double vc = nodeRow (caps[i].a, c) - nodeRow (caps[i].b, c);
            const double s = 2.0 * g[i] * vc - (c == i ? 1.0 : 0.0);
            if (c < numCaps) Sh[i][c] = s; else Su[i][c - numCaps] = s;
        }
    }

    const auto& spec = opAmpSpecs[(int) params.opAmp];
    vsat = std::max (params.railVolts - spec.headroom, 0.5);
    knee = spec.knee;
}
} // namespace lowhell
