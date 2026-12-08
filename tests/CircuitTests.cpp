// Compares the C++ circuit model against ngspice reference data in tests/data.
// Usage: R7CircuitTests <path-to-tests/data>
#include "../src/R7Circuit.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using lowhell::R7Circuit;
static constexpr double kFs = 192000.0;
static constexpr double kPi = 3.14159265358979323846;

static std::vector<std::pair<double, double>> readCsv (const std::string& path)
{
    std::vector<std::pair<double, double>> rows;
    std::ifstream in (path);
    std::string line;
    while (std::getline (in, line))
    {
        double a, b; char c;
        std::istringstream ss (line);
        if (ss >> a >> c >> b) rows.emplace_back (a, b);
    }
    return rows;
}

static double interp (const std::vector<std::pair<double, double>>& d, double x)
{
    for (size_t i = 1; i < d.size(); ++i)
        if (d[i].first >= x)
        {
            const double t = (x - d[i - 1].first) / (d[i].first - d[i - 1].first);
            return d[i - 1].second + t * (d[i].second - d[i - 1].second);
        }
    return d.back().second;
}

/** Steady-state gain in dB at one frequency, measured with a small sine (linear region). */
static double measureGainDb (const R7Circuit::Params& p, double freq)
{
    R7Circuit c; c.prepare (kFs); c.setParams (p); c.reset();
    const double amp = 1e-3, w = 2.0 * kPi * freq / kFs;
    const int settle = (int) (kFs * 1.5);
    const int measure = (int) std::round (kFs / freq * std::ceil (0.2 * freq));
    double re = 0, im = 0;
    for (int n = 0; n < settle + measure; ++n)
    {
        const double y = c.processSample (amp * std::sin (w * n));
        if (n >= settle) { re += y * std::sin (w * n); im += y * std::cos (w * n); }
    }
    const double mag = 2.0 * std::sqrt (re * re + im * im) / measure;
    return 20.0 * std::log10 (mag / amp);
}

int main (int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : "tests/data";
    std::ifstream manifest (dir + "/manifest.txt");
    if (! manifest) { std::printf ("cannot open %s/manifest.txt\n", dir.c_str()); return 2; }

    int failures = 0;
    std::string kind, file;
    double level, tone, r7, rail, amp, freq;
    while (manifest >> kind >> file >> level >> tone >> r7 >> rail >> amp >> freq)
    {
        R7Circuit::Params p; p.level = level; p.tone = tone; p.r7 = r7; p.railVolts = rail;
        const auto ref = readCsv (dir + "/" + file);
        if (kind == "ac")
        {
            double worst = 0;
            for (double f : { 20.0, 50.0, 100.0, 300.0, 1000.0, 3000.0, 10000.0, 18000.0 })
                worst = std::max (worst, std::abs (measureGainDb (p, f) - interp (ref, f)));
            const bool ok = worst < 0.3;
            failures += ok ? 0 : 1;
            std::printf ("%s AC level=%.2f tone=%.2f r7=%.0f: worst error %.3f dB\n", ok ? "PASS" : "FAIL", level, tone, r7, worst);
        }
        else
        {
            R7Circuit c; c.prepare (kFs); c.setParams (p); c.reset();
            const double tEnd = ref.back().first;
            std::vector<std::pair<double, double>> sim;
            const int n = (int) std::ceil (tEnd * kFs) + 1;
            sim.reserve ((size_t) n);
            for (int i = 0; i < n; ++i)
                sim.emplace_back (i / kFs, c.processSample (amp * std::sin (2.0 * kPi * freq * i / kFs)));
            double err2 = 0, peak = 0;
            for (auto& [t, v] : ref) { const double e = interp (sim, t) - v; err2 += e * e; peak = std::max (peak, std::abs (v)); }
            const double rel = std::sqrt (err2 / ref.size()) / peak * 100.0;
            const bool ok = rel < 2.5;
            failures += ok ? 0 : 1;
            std::printf ("%s clip %.1f V at %.0f Hz, tone=%.2f, rails ±%.0f V: rms error %.2f%% of peak\n", ok ? "PASS" : "FAIL", amp, freq, tone, rail, rel);
        }
    }
    std::printf (failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
