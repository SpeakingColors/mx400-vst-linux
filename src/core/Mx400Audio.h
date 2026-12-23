#pragma once
// The small audio part of the plugin: return ducker, surround to stereo depth, and the parts of Direct I/O
// (clock bridge and latency ping). Pure C++17, no JUCE, no allocation on the audio thread after prepare().
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>
#include "ScaredyEnv.h"

namespace mx400
{
constexpr double kPiD = 3.14159265358979323846;
inline constexpr double kDuckBeats[] = { 4.0, 2.0, 1.0, 0.5, 0.25 };
inline constexpr const char* kDuckRates[] = { "1/1", "1/2", "1/4", "1/8", "1/16" };

// Tempo-synced ducking with the Scaredy Cat curve engine: the curve runs once per beat division while the DAW plays.
class Ducker
{
public:
    static constexpr int kShapes = 12;
    Ducker() { for (int s = 0; s < kShapes; ++s) { table[size_t(s)].resize(scaredy::kTable + 1); scaredy::bakeCurve(scaredy::shapeCurve(s), table[size_t(s)].data()); } }
    void prepare(double rate) { fs = rate; env = 1; wet = 0; }
    float shapeAt(int shape, float where) const { const auto& t = table[size_t(std::clamp(shape, 0, kShapes - 1))]; const float x = std::clamp(where, 0.0f, 1.0f) * scaredy::kTable; const int i = std::min(int(x), scaredy::kTable - 1); return t[size_t(i)] + (t[size_t(i) + 1] - t[size_t(i)]) * (x - float(i)); }
    void process(float* const* ch, int chans, int n, bool on, bool playing, double ppq, double bpm, int shape, double beats, float depth, float smooth)
    {
        const bool run = on && playing;
        if (! run && wet <= 0) { phase = -1; env = 1; return; }                 // off: the sound is untouched, bit for bit
        const float coef = float(1.0 - std::exp(-1.0 / ((0.0003 + std::clamp(smooth, 0.0f, 1.0f) * 0.02) * fs))), fade = float(1.0 / (0.01 * fs));
        const double step = std::clamp(bpm, 20.0, 400.0) / 60.0 / fs / beats; double p = ppq / beats;
        for (int i = 0; i < n; ++i, p += step)
        {
            wet = run ? std::min(1.0f, wet + fade) : std::max(0.0f, wet - fade);
            const float ph = float(p - std::floor(p)), target = 1.0f - depth * (1.0f - shapeAt(shape, ph)); env += (target - env) * coef;
            const float g = 1.0f + (env - 1.0f) * wet; for (int c = 0; c < chans; ++c) ch[c][i] *= g; phase = ph;
        }
        gainNow = 1.0f + (env - 1.0f) * wet;
    }
    std::atomic<float> phase { -1 }, gainNow { 1 };                            // for the display
private:
    std::array<std::vector<float>, kShapes> table; double fs = 48000; float env = 1, wet = 0;
};

// Front return stays close; the rear return is placed further away: level, darker tone, wider sides.
class SurroundDepth
{
public:
    void prepare(double rate) { fs = rate; lp[0] = lp[1] = 0; first = true; }
    void process(float* l, float* r, const float* rl, const float* rr, int n, float frontDb, float rearDb, float toneHz, float width)
    {
        const float f = frontDb <= -59.9f ? 0 : std::pow(10.0f, frontDb / 20), b = rearDb <= -59.9f ? 0 : std::pow(10.0f, rearDb / 20), k = toneHz >= 19900 ? 1.0f : float(1 - std::exp(-2 * kPiD * std::min(double(toneHz), 0.45 * fs) / fs));
        if (first) { gf = f; gb = b; gk = k; gw = width; first = false; }
        const float a = float(1 - std::exp(-1 / (0.01 * fs)));
        for (int i = 0; i < n; ++i)
        {
            gf += (f - gf) * a; gb += (b - gb) * a; gk += (k - gk) * a; gw += (width - gw) * a;
            lp[0] += (rl[i] - lp[0]) * gk; lp[1] += (rr[i] - lp[1]) * gk;
            const float m = (lp[0] + lp[1]) * 0.5f, s = (lp[0] - lp[1]) * 0.5f * gw;
            l[i] = l[i] * gf + (m + s) * gb; r[i] = r[i] * gf + (m - s) * gb;
        }
        for (auto& x : lp) if (! std::isfinite(x) || std::abs(x) < 1e-20f) x = 0;
    }
private:
    double fs = 48000; float lp[2] {}, gf = 1, gb = 0, gk = 1, gw = 1; bool first = true;
};

// Moves sound from one clock to another (the DAW's and the audio interface's may differ). One writer, one reader, no locks.
// A 32 tap windowed sinc reads the ring; the reading speed follows the fill level very slowly, so drift never clicks.
template <int Chans> class ClockBridge
{
public:
    static constexpr int kRing = 1 << 16, kTaps = 32, kPhases = 256;
    void prepare(double sourceRate, double targetRate, int sourceBlock, int targetBlock)
    {
        ratio = sourceRate / targetRate; const double cut = std::min(1.0, targetRate / sourceRate) * 0.96;
        for (auto& r : ring) r.assign(size_t(kRing), 0.0f);
        table.assign(size_t((kPhases + 1) * kTaps), 0.0f);
        for (int p = 0; p <= kPhases; ++p)
        {
            double total = 0; float* t = &table[size_t(p * kTaps)];
            for (int k = 0; k < kTaps; ++k)
            {
                const double x = double(k - kTaps / 2 + 1) - double(p) / kPhases, w = x / (kTaps / 2), win = std::abs(w) >= 1.0 ? 0.0 : 0.42 + 0.5 * std::cos(kPiD * w) + 0.08 * std::cos(2 * kPiD * w);
                const double s = std::abs(x) < 1e-9 ? cut : std::sin(kPiD * x * cut) / (kPiD * x); t[k] = float(s * win); total += t[k];
            }
            for (int k = 0; k < kTaps; ++k) t[k] = float(t[k] / total);
        }
        target = double(std::max(sourceBlock, int(std::ceil(targetBlock * ratio)))) + sourceBlock * 1.6 + kTaps + 32; rate = sourceRate;
        written.store(0); pos = sum = time = trim = 0; counted = 0; running = settled = false; smooth = target; gain = 0; underruns = 0;
    }
    void write(const float* const* in, int n)
    {
        const uint64_t w = written.load(std::memory_order_relaxed);
        for (int c = 0; c < Chans; ++c) for (int i = 0; i < n; ++i) ring[size_t(c)][size_t((w + uint64_t(i)) & (kRing - 1))] = in[c] ? in[c][i] : 0.0f;
        written.store(w + uint64_t(n), std::memory_order_release);
    }
    void read(float* const* out, int n)
    {
        for (int c = 0; c < Chans; ++c) std::fill(out[c], out[c] + n, 0.0f);
        if (table.empty()) return;
        const double w = double(written.load(std::memory_order_acquire)), fill = w - pos;
        if (! running)
        {   // first listen to how full the ring is on average, silently, then jump once to the right place: the delay is the same every time
            if (settled) { if (fill < target) return; pos = w - target; smooth = target; running = true; gain = 0; return; }      // after a dropout: go on at once, the servo does the rest
            if (w < target * 2) return;
            if (counted == 0) pos = w - target;
            sum += w - pos; ++counted; time += n * ratio / rate; pos += n * ratio;
            if (time < 0.8) return;
            pos += sum / counted - target; smooth = target; running = true; gain = 0; sum = time = 0; counted = 0; settled = true; return;
        }
        if (fill > kRing / 2) { running = false; pos = w; trim = 0; ++underruns; return; }                       // one side stood still for a while: start again
        smooth += (fill - smooth) * std::min(1.0, n * ratio / rate / 0.8);
        const double e = (smooth - target) / rate; trim = std::clamp(trim + e / 36.0 * n * ratio / rate, -0.003, 0.003);     // learns the difference between the two clocks
        const double step = ratio * (1.0 + std::clamp(e / 3.0 + trim, -0.004, 0.004)); const float fade = float(1.0 / (0.01 * rate / ratio));
        for (int i = 0; i < n; ++i)
        {
            const int64_t at = int64_t(pos);
            if (double(at) + kTaps / 2 + 1 >= w) { running = false; pos = w; ++underruns; break; }                // nothing left: wait until there is enough again
            const double fr = (pos - double(at)) * kPhases; const int p = int(fr); const float mix = float(fr - p); const float *a = &table[size_t(p * kTaps)], *b = a + kTaps;
            gain = std::min(1.0f, gain + fade);
            for (int c = 0; c < Chans; ++c) { float s = 0; for (int k = 0; k < kTaps; ++k) s += (a[k] + (b[k] - a[k]) * mix) * ring[size_t(c)][size_t((at + k - kTaps / 2 + 1) & (kRing - 1))]; out[c][i] = s * gain; }
            pos += step;
        }
    }
    std::atomic<int> underruns { 0 };
private:
    std::array<std::vector<float>, size_t(Chans)> ring; std::vector<float> table; std::atomic<uint64_t> written { 0 }; double ratio = 1, pos = 0, target = 0, smooth = 0, rate = 48000, sum = 0, time = 0, trim = 0; int counted = 0; bool running = false, settled = false; float gain = 0;
};

// Latency ping: a short quiet sweep goes out, and the place where it comes back is the real round trip.
inline std::vector<float> pingSound(double fs)
{
    std::vector<float> v(size_t(0.03 * fs)); double ph = 0;
    for (size_t i = 0; i < v.size(); ++i) { const double t = double(i) / double(v.size()); ph += 2 * kPiD * (400.0 * std::pow(15.0, t)) / fs; v[i] = float(0.25 * std::sin(ph) * std::sin(kPiD * t) * std::sin(kPiD * t)); }
    return v;
}
// Samples between sending and hearing it again, or -1 when nothing recognisable came back.
inline int findPing(const std::vector<float>& heard, const std::vector<float>& ping)
{
    if (heard.size() <= ping.size() || ping.empty()) return -1;
    double ep = 0, eh = 0, best = 0; for (float x : ping) ep += double(x) * x;
    int at = -1; const size_t m = ping.size(); for (size_t i = 0; i < m; ++i) eh += double(heard[i]) * heard[i];
    for (size_t s = 0; s + m < heard.size(); ++s)
    {
        if (eh > 1e-9) { double c = 0; const float *a = heard.data() + s, *b = ping.data(); for (size_t i = 0; i < m; ++i) c += double(a[i] * b[i]); const double q = std::abs(c) / std::sqrt(eh * ep); if (q > best + 1e-9) { best = q; at = int(s); } }
        eh += double(heard[s + m]) * heard[s + m] - double(heard[s]) * heard[s];
    }
    return best > 0.5 ? at : -1;
}
}
