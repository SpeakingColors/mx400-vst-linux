// Value table and audio part: every effect has a scale for every knob, texts are right, typed values come back, and the audio code does what it says.
#include "../src/core/Mx400Values.h"
#include "../src/core/Mx400Audio.h"
#include <cstdio>
using namespace mx400;
static int fails = 0, checks = 0;
#define CHECK(...) do { ++checks; if (!(__VA_ARGS__)) { ++fails; std::printf("FAIL line %d: %s\n", __LINE__, #__VA_ARGS__); } } while (0)
static std::string say(int id, int step, Context c = {}) { return valueText(*scaleOf(id), step, c); }
#define TEXT(id, step, want) do { const auto got = say(id, step); ++checks; if (got != want) { ++fails; std::printf("FAIL line %d: %d step %d = %s, wanted %s\n", __LINE__, id, step, got.c_str(), want); } } while (0)

int main()
{
    for (auto kind : { MapKind::Stereo, MapKind::DualStereo, MapKind::Surround }) for (auto& t : effectTypes(kind))
    {   // every knob of the CC map has a parameter behind it, and nothing is used twice in one effect
        const Map& m = kind == MapKind::Stereo ? stereoMap() : kind == MapKind::DualStereo ? dualStereoMap() : surroundMap(); std::map<int, int> seen;
        for (auto& c : controlsFor(m, effectIndex(m, t.row), 0)) { if (c.fixed || c.key[0] == 't' || c.key == "routing") continue; if (c.key == "mixFront") continue; const int id = paramIdFor(kind, t.id, c.key); if (t.id == 881 && c.key == "p4") { CHECK(id == 0); continue; } CHECK(id != 0 && scaleOf(id)); if (id) CHECK(++seen[id] == 1); }
        for (int id : effectParams(t.id)) if (id)
        {
            const auto& s = *scaleOf(id); const auto f = reverbFit(t.id); Context c; if (f.size > 0) { c.size = f.sizeId ? numberAt(*scaleOf(f.sizeId), 1) : f.size; c.lo = f.lo; c.hi = f.hi; } c.tempoMs = 500;
            if (id == 1931 || id == 1956) CHECK(f.size > 0);
            for (int i = 0; i <= s.max(); ++i) { const auto x = valueText(s, i, c); if (x.empty() || stepOf(s, knobOf(s, i)) != i) CHECK(false); if (s.special != Special::Tempo) { const int b = stepFromText(s, x, c); if (b < 0 || valueText(s, b, c) != x) { std::printf("  type %d id %d step %d text %s -> %d\n", t.id, id, i, x.c_str(), b); CHECK(false); } } }
            ++checks;
        }
    }
    // spot checks at the ends and at the joins between runs
    TEXT(1929, 40, "40ms"); TEXT(1937, 200, "200ms"); TEXT(1932, 60, "800ms"); TEXT(1938, 0, "1"); TEXT(1938, 63, "64"); TEXT(1940, 0, "1.00kHz"); TEXT(1940, 13, "20.0kHz"); TEXT(1943, 0, "100Hz"); TEXT(1943, 13, "2.00kHz"); TEXT(1942, 5, "1.2X");
    TEXT(1949, 1, "9m"); TEXT(1949, 2, "10m"); TEXT(1949, 7, "20m"); TEXT(1950, 4, "28m"); TEXT(1950, 6, "36m"); TEXT(1951, 5, "20m"); TEXT(1951, 6, "24m"); TEXT(1952, 11, "20m"); TEXT(1953, 9, "16m"); TEXT(1955, 11, "20m"); TEXT(1955, 16, "40m");
    TEXT(1863, 99, "99"); TEXT(1863, 100, "R-Hold"); TEXT(1876, 0, "Off"); TEXT(1876, 31, "20.0kHz"); TEXT(1877, 31, "Off"); TEXT(1887, 0, "L99"); TEXT(1887, 99, "C"); TEXT(1887, 198, "R99"); TEXT(1872, 22, "12:1"); TEXT(1870, 0, "-70dB"); TEXT(1870, 70, "0dB");
    TEXT(843, 0, "0.05Hz"); TEXT(843, 94, "0.99Hz"); TEXT(843, 95, "1.0Hz"); TEXT(843, 245, "16.0Hz"); TEXT(1356, 0, "Stop"); TEXT(1356, 1, "0.05Hz"); TEXT(1356, 166, "8.0Hz"); TEXT(909, 200, "20.0ms"); TEXT(911, 90, "180\xC2\xB0"); TEXT(971, 2, "12");
    TEXT(204, 8, "0.9ms"); TEXT(204, 9, "1ms"); TEXT(204, 208, "200ms"); TEXT(3075, 0, "1.60kHz"); TEXT(3075, 11, "2.63kHz"); TEXT(3075, 40, "10.0kHz"); TEXT(1736, 41, "10.5kHz"); TEXT(1736, 55, "20.0kHz"); TEXT(1737, 24, "0semi"); TEXT(1680, 0, "-100cents"); TEXT(1868, 428, "140.2BPM");
    CHECK(scaleOf(1872)->max() == 22 && scaleOf(3075)->max() == 40 && scaleOf(1736)->max() == 55 && scaleOf(1868)->max() == 5000 && scaleOf(1875)->max() == 2500 && scaleOf(1869)->max() == 72 && scaleOf(205)->max() == 11);
    Context c; c.size = 28; c.lo = .44; c.hi = .95; CHECK(say(1931, 60, c) == "2.668s" || say(1931, 60, c) == "2.667s"); CHECK(say(1931, 0, c) == "939ms" || say(1931, 0, c) == "938ms");
    c.tempoMs = 428; CHECK(say(1869, 24, c) == "321ms 1/8D"); CHECK(say(1869, 36, c) == "428ms 1/4"); CHECK(std::abs(delayCoef(12) - .5) < 1e-9 && std::abs(delayCoef(72) - 2) < 1e-9 && std::abs(delayCoef(20) - 2 / 3.0) < 1e-9);
    // typed values
    CHECK(stepFromText(*scaleOf(1868), "140 bpm", c) == 429 && stepFromText(*scaleOf(1868), "140", c) == 429 && stepFromText(*scaleOf(1868), "500ms", c) == 500 && stepFromText(*scaleOf(1868), "2 s", c) == 2000);
    CHECK(stepFromText(*scaleOf(1869), "1/8d", c) == 24 && stepFromText(*scaleOf(1940), "3150", c) == 5 && stepFromText(*scaleOf(1940), "3.2k", c) == 5 && stepFromText(*scaleOf(1940), "4", c) == 6 && stepFromText(*scaleOf(1887), "c", c) == 99 && stepFromText(*scaleOf(1929), "hello", c) == -1 && stepFromText(*scaleOf(1929), "9999", c) == 100 && stepFromText(*scaleOf(202), "-18", c) == 52);

    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {   // ducker: untouched when off or stopped, deep at the beat, open later, no jumps
        Ducker d; d.prepare(fs); const int n = int(fs); std::vector<float> l(size_t(n), 0.5f), r = l; float* ch[] { l.data(), r.data() };
        d.process(ch, 2, n, false, true, 0, 150, 0, 1, 1, 0.05f); CHECK(l == std::vector<float>(size_t(n), 0.5f)); d.process(ch, 2, n, true, false, 0, 150, 0, 1, 1, 0.05f); CHECK(l == std::vector<float>(size_t(n), 0.5f));
        const double bpm = 120; for (int i = 0, b = 480; i < n; i += b) { float* q[] { l.data() + i, r.data() + i }; const int k = std::min(b, n - i); d.process(q, 2, k, true, true, i / fs * bpm / 60, bpm, 0, 1, 0.8f, 0.05f); }
        const size_t beat = size_t(fs / 2); float low = 1, top = 0, jump = 0; for (size_t i = beat; i < size_t(n) - 1; ++i) { low = std::min(low, l[i]); top = std::max(top, l[i]); jump = std::max(jump, std::abs(l[i + 1] - l[i])); }
        CHECK(low > 0.09f && low < 0.16f); CHECK(top > 0.499f); CHECK(jump < 0.5f * 0.8f / float(0.0012 * fs)); CHECK(l == r);
    }
    {   // depth: a mono rear stays centred, sides get wider, tone darkens highs only, front is untouched at 0 dB
        const double fs = 48000; const int n = 48000; auto run = [&] (double hz, bool side, float width, float tone) { SurroundDepth s; s.prepare(fs); std::vector<float> l(n), r(n), a(n), b(n); for (int i = 0; i < n; ++i) { a[size_t(i)] = float(std::sin(2 * kPiD * hz * i / fs)); b[size_t(i)] = side ? -a[size_t(i)] : a[size_t(i)]; } s.process(l.data(), r.data(), a.data(), b.data(), n, 0, 0, tone, width); double e = 0; for (int i = n / 2; i < n; ++i) e += double(l[size_t(i)]) * l[size_t(i)]; return std::sqrt(e / (n / 2)) * std::sqrt(2.0); };
        CHECK(std::abs(run(200, false, 1.4f, 20000) - 1) < .01); CHECK(std::abs(run(200, true, 1.4f, 20000) - 1.4) < .02); CHECK(run(200, true, 0, 20000) < .001); CHECK(run(8000, false, 1, 3000) < .5 && run(200, false, 1, 3000) > .98);
        SurroundDepth s; s.prepare(fs); std::vector<float> l(512, .3f), r(512, -.2f), z(512, 0.f); s.process(l.data(), r.data(), z.data(), z.data(), 512, 0, -6, 3000, 1.4f); CHECK(l == std::vector<float>(512, .3f) && r == std::vector<float>(512, -.2f));
    }
    for (double iface : { 48000.0, 44100.0, 48010.0, 96000.0 }) for (int block : { 64, 512 })
    {   // direct I/O against a make-believe interface with its own clock and a known delay: the ping finds the real trip, and the sound comes back clean at that place
        const double daw = 48000; const int dev = 256; ClockBridge<4> out, in; out.prepare(daw, iface, block, dev); in.prepare(iface, daw, dev, block);
        const int wire = int(0.0021 * iface); std::vector<float> line[4]; for (auto& x : line) x.assign(size_t(wire), 0.0f); size_t lp = 0; double tDaw = 0, tDev = 0.0007; const auto ping = pingSound(daw); std::vector<float> heard; int found = -1; double seconds = 0; int sent = 0; double err = 0, sig = 0; const int total = int(daw * 7); std::vector<float> src, back;
        for (int done = 0; done < total;)
        {
            if (tDaw <= tDev)
            {
                std::vector<float> a[4]; const float* w[4]; float* rd[4]; for (int k = 0; k < 4; ++k) { a[k].assign(size_t(block), 0.0f); w[k] = rd[k] = a[k].data(); }
                for (int i = 0; i < block; ++i) { const int t = done + i, start = int(daw * 2); float v = 0; if (t >= start && t < start + int(ping.size())) v = ping[size_t(t - start)]; if (t >= int(daw * 4)) v = float(0.4 * std::sin(2 * kPiD * 440 * t / daw)); for (int k = 0; k < 4; ++k) a[k][size_t(i)] = k == 3 ? -v : v; src.push_back(v); }
                out.write(w, block); in.read(rd, block); for (int i = 0; i < block; ++i) { back.push_back(a[0][size_t(i)]); if (std::abs(a[0][size_t(i)] + a[3][size_t(i)]) > 1e-6f) ++sent; const int t = done + i; if (t >= int(daw * 2) && t < int(daw * 3)) heard.push_back(a[0][size_t(i)]); }
                done += block; tDaw += block / daw;
            }
            else { std::vector<float> a[4]; float* rd[4]; const float* w[4]; for (int k = 0; k < 4; ++k) { a[k].resize(size_t(dev)); rd[k] = a[k].data(); w[k] = rd[k]; } out.read(rd, dev); for (int i = 0; i < dev; ++i) { for (int k = 0; k < 4; ++k) std::swap(a[k][size_t(i)], line[k][lp]); lp = (lp + 1) % line[0].size(); } in.write(w, dev); tDev += dev / iface; }
            seconds = tDaw;
        }
        (void) seconds; found = findPing(heard, ping); CHECK(found > int(0.0021 * daw) && found < 6000); CHECK(sent == 0); CHECK(out.underruns == 0 && in.underruns == 0);
        for (int t = int(daw * 5); t < int(daw * 6.5) && found > 0; ++t) { const double e = back[size_t(t + found)] - src[size_t(t)]; err += e * e; sig += double(src[size_t(t)]) * src[size_t(t)]; }
        const double db = 10 * std::log10(err / sig); if (block == 512 || iface == 48010.0) std::printf("  interface %.0f, block %d: %d samples round trip, error %.1f dB\n", iface, block, found, db); CHECK(db < (iface == 48010.0 ? -5 : -15));
    }
    { std::vector<float> noise(48000); unsigned s = 1; for (auto& x : noise) { s = s * 1664525u + 1013904223u; x = float(int(s >> 16) % 2000 - 1000) / 5000.0f; } CHECK(findPing(noise, pingSound(48000)) == -1); CHECK(findPing(std::vector<float>(48000, 0.0f), pingSound(48000)) == -1); }
    std::printf("values and audio: %d checks, %d failed\n", checks, fails); return fails ? 1 : 0;
}
