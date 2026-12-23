#pragma once
// Real values of the MX400's controls: which parameter each knob drives for every effect, and what each step means
// (ms, seconds, Hz, dB, ratios). Pure C++17, no JUCE.
//
// Status: ranges and units come from interoperability study. NOT yet confirmed on a real MX400.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "Mx400Sysex.h"

namespace mx400
{
// A run of evenly spaced steps, or a list of texts. A scale is one or more runs in a row.
struct Run { double from = 0, to = 0, step = 1; int digits = 0; const char* unit = ""; std::vector<const char*> words; int count() const { return words.empty() ? int(std::floor(std::abs((to - from) / step) + 0.5)) + 1 : int(words.size()); } };
enum class Special { None, Pan, ReverbTime, DelayCoef, Tempo };

struct Scale
{
    std::vector<Run> runs; Special special = Special::None; int specialMax = 0;
    int max() const { if (special != Special::None) return specialMax; int n = 0; for (auto& r : runs) n += r.count(); return n - 1; }
};

// reverb time depends on the room size (metres) and two constants per algorithm
struct ReverbFit { double size = 0, lo = 0, hi = 0; int sizeId = 0; };

// everything a text can depend on besides its own step
struct Context { double size = 0, lo = 0.5, hi = 0.9; double tempoMs = 0; };

namespace detail
{
inline Scale linear(double a, double b, double s = 1, const char* u = "", int d = 0) { return { { { a, b, s, d, u, {} } } }; }
inline Scale words(std::vector<const char*> w) { Run r; r.words = std::move(w); return { { r } }; }
inline Scale join(Scale a, const Scale& b) { a.runs.insert(a.runs.end(), b.runs.begin(), b.runs.end()); return a; }
inline Scale special(Special s, int max) { Scale x; x.special = s; x.specialMax = max; return x; }
// the standard third octave series, by position: 0 = 20 Hz .. 30 = 20 kHz
inline const std::vector<const char*>& thirds() { static const std::vector<const char*> t { "20Hz", "25Hz", "31.5Hz", "40Hz", "50Hz", "63Hz", "80Hz", "100Hz", "125Hz", "160Hz", "200Hz", "250Hz", "315Hz", "400Hz", "500Hz", "630Hz", "800Hz", "1.00kHz", "1.25kHz", "1.60kHz", "2.00kHz", "2.50kHz", "3.15kHz", "4.00kHz", "5.00kHz", "6.30kHz", "8.00kHz", "10.0kHz", "12.5kHz", "16.0kHz", "20.0kHz" }; return t; }
inline std::vector<const char*> thirdsFrom(int a, int b) { return { thirds().begin() + a, thirds().begin() + b + 1 }; }
// five even steps between neighbouring thirds, from 1.6 kHz up
inline Scale fineFreq(int lastThird)
{
    static const double f[] = { 1.6, 2, 2.5, 3.15, 4, 5, 6.3, 8, 10, 12.5, 16, 20 }; Scale s;
    for (int i = 0; i < lastThird; ++i) { const double st = (f[i + 1] - f[i]) / 5; s.runs.push_back({ f[i], f[i + 1] - st, st, f[i] >= 10 ? 1 : 2, "kHz", {} }); }
    s.runs.push_back({ f[lastThird], f[lastThird], 1, 1, "kHz", {} }); return s;
}
inline Scale speed(double top) { return join(linear(0.05, 0.99, 0.01, "Hz", 2), linear(1, top, 0.1, "Hz", 1)); }
}

// Scale of a parameter id. nullptr when we do not know it.
inline const Scale* scaleOf(int id)
{
    using namespace detail;
    static const std::map<int, Scale> t = []
    {
        std::map<int, Scale> m; auto put = [&m] (std::initializer_list<int> ids, const Scale& s) { for (int i : ids) m[i] = s; };
        const Scale level = linear(0, 99), ms100 = linear(0, 100, 1, "ms"), pan = special(Special::Pan, 198), ratio = words({ "1.2:1", "1.5:1", "1.8:1", "2.0:1", "2.5:1", "3:1", "4:1", "5:1", "8:1", "10:1", "20:1", "Inf:1" });
        const Scale wave4 = words({ "Tri", "Sine", "Step Tri", "Random" }), wave2 = words({ "Tri", "Sine" }), phase = linear(0, 180, 2, "\xC2\xB0"), cents = linear(-100, 100, 1, "cents"), semis = linear(-24, 24, 1, "semi"), sec1 = linear(0, 1000, 1, "ms");
        put({ prm::Mix, 3141, 3142 }, level);
        put({ prm::Bypass }, words({ "On", "Bypassed" }));
        // reverbs
        put({ 1929 }, ms100); put({ 1937 }, linear(0, 200, 1, "ms")); put({ 1931, 1956 }, special(Special::ReverbTime, 99)); put({ 1932 }, linear(200, 800, 10, "ms"));
        put({ 1933, 1934, 1935, 1939, 1946 }, level); put({ 1938 }, linear(1, 64)); put({ 1940, 1954 }, words(thirdsFrom(17, 30))); put({ 1943 }, words(thirdsFrom(7, 20)));
        put({ 1942 }, words({ "0.2X", "0.4X", "0.6X", "0.8X", "1.0X", "1.2X", "1.5X", "2.0X", "3.0X", "4.0X" }));
        put({ 1944, 1947 }, linear(1, 150, 1, "ms")); put({ 1945 }, linear(1, 100, 1, "ms")); put({ 1948 }, linear(-99, 99));
        put({ 1949 }, join(linear(8, 9, 1, "m"), linear(10, 20, 2, "m"))); put({ 1950 }, join(linear(16, 18, 2, "m"), linear(20, 36, 4, "m"))); put({ 1951 }, join(linear(10, 18, 2, "m"), linear(20, 24, 4, "m")));
        put({ 1952 }, join(linear(4, 9, 1, "m"), linear(10, 20, 2, "m"))); put({ 1953 }, join(linear(4, 9, 1, "m"), linear(10, 16, 2, "m"))); put({ 1955 }, join(join(linear(4, 9, 1, "m"), linear(10, 18, 2, "m")), linear(20, 40, 4, "m")));
        // delays
        put({ 1875 }, special(Special::Tempo, 2500)); put({ 1868 }, special(Special::Tempo, 5000)); put({ 1869 }, special(Special::DelayCoef, 72));
        put({ 1863 }, join(level, words({ "R-Hold" }))); put({ 1870 }, linear(-70, 0, 1, "dB")); put({ 1878 }, linear(-18, 0, 1, "dB")); put({ 1871, 1873, 1882, 1885 }, level); put({ 1881, 1884 }, linear(0, 100, 1, "%"));
        { auto w = thirdsFrom(0, 30); w.insert(w.begin(), "Off"); put({ 1876, 845 }, words(w)); w = thirdsFrom(0, 30); w.push_back("Off"); put({ 1877 }, words(w)); }
        put({ 1887, 1883, 1886, 1740, 1744, 1676, 1679 }, pan); put({ 1879 }, words({ "L>R", "R>L" })); put({ 1880 }, words({ "Digital", "Tape" }));
        put({ 1872 }, words({ "1:12", "1:6", "1:4", "1:3", "5:12", "1:2", "7:12", "2:3", "3:4", "5:6", "11:12", "1:1", "12:11", "6:5", "4:3", "3:2", "12:7", "2:1", "12:5", "3:1", "4:1", "6:1", "12:1" }));
        // modulation
        put({ 843, 907, 969, 1159, 1288 }, speed(16)); put({ 837, 902, 962, 1156, 1346, 1284, 1158, 1287, 904, 966, 1671 }, level);
        put({ 838, 842, 844, 903, 963, 1155, 1285, 1353, 1355, 1350, 1739, 1743, 1675, 1678 }, level); put({ 908, 970 }, linear(-99, 99)); put({ 909 }, linear(0, 20, 0.1, "ms", 1)); put({ 911, 1161, 1290 }, phase);
        put({ 910, 972, 1160 }, wave4); put({ 846, 1289 }, wave2); put({ 971 }, linear(4, 12, 4)); put({ 1354 }, words({ "Slow", "Fast" })); put({ 1356, 1358 }, join(words({ "Stop" }), speed(8))); put({ 1357, 1359 }, speed(8));
        put({ 1737, 1741 }, semis); put({ 1680, 1681 }, cents); put({ 1738, 1742, 1674, 1677 }, sec1); put({ 1734 }, linear(0, 24, 1, "semi")); put({ 1735 }, words({ "Down", "Up" })); put({ 1736 }, fineFreq(11));
        // dynamics
        put({ 3074, 195 }, ratio); put({ 3075 }, fineFreq(8)); put({ 3076 }, words({ "1/4 oct", "1/8 oct", "1/12 oct", "1/16 oct", "1/20 oct", "1/24 oct" })); put({ 202 }, linear(-70, 0, 1, "dB")); put({ 203 }, linear(0, 12, 1, "dB"));
        put({ 204 }, join(linear(0.1, 0.9, 0.1, "ms", 1), linear(1, 200, 1, "ms"))); put({ 205 }, words({ "360dB/s", "190dB/s", "100dB/s", "72dB/s", "54dB/s", "43dB/s", "34dB/s", "25dB/s", "18dB/s", "13.5dB/s", "9dB/s", "5dB/s" })); put({ 206 }, words({ "Soft", "Hard" }));
        return m;
    }();
    const auto it = t.find(id); return it == t.end() ? nullptr : &it->second;
}

// Parameters of an effect in knob order. The knob order is the order of the printed CC map: p1 p2 p3 p4 x1 .. x8.
inline const char* const kKnobKeys[] = { "p1", "p2", "p3", "p4", "x1", "x2", "x3", "x4", "x5", "x6", "x7", "x8" };
inline std::vector<int> effectParams(int type)                       // 0 = a knob the unit's own list does not have
{
    auto hall = [] (int pre, int size, int er, int lvl) { return std::vector<int> { pre, 1931, size, 1938, 1939, 1954, 1940, 1943, 1942, 1934, er, lvl }; };
    switch (type)
    {
        case 1134: return hall(1929, 1949, 1944, 1946); case 1133: return hall(1937, 1950, 1944, 1946); case 1135: return hall(1929, 1951, 1944, 1946); case 1136: return hall(1937, 1949, 1944, 1946);
        case 1138: return hall(1929, 1949, 1947, 1948); case 1137: return hall(1937, 1950, 1947, 1948); case 1139: return hall(1929, 1951, 1947, 1948); case 1140: return hall(1937, 1949, 1947, 1948);
        case 1141: return hall(1929, 1952, 1945, 1946); case 1144: return hall(1937, 1955, 1944, 1946);
        case 1142: return { 1929, 1931, 1934, 1938, 1939, 1954, 1940, 1945, 1946 }; case 1143: return { 1929, 1953, 1934, 1938, 1939, 1954, 1940 };
        case 1130: case 1131: return { 1937, 1932, 1934 }; case 1132: return { 1929, 1956, 1935 };
        case 1038: return { 1875, 1869, 1863, 1876, 1877, 1878, 1870 }; case 1039: return { 1868, 1869, 1863, 1876, 1877, 1878, 1870, 1887 }; case 1040: return { 1868, 1869, 1863, 1876, 1877, 1878, 1870, 1872, 1879 };
        case 1041: return { 1875, 1869, 1863, 1880, 1881, 1882, 1883, 1884, 1885, 1886 }; case 1042: return { 1875, 1869, 1863, 1876, 1877, 1873 }; case 1043: return { 1868, 1869, 1863, 1887, 1871 }; case 1044: return { 1875, 1869, 1863, 1887, 1871 };
        case 881: return { 843, 838, 842, 0, 846, 844, 845 }; case 882: return { 907, 903, 908, 910, 909, 911 }; case 883: return { 969, 963, 970, 972, 971 }; case 884: return { 1159, 1155, 1161, 1160 };
        case 885: return { 1354, 1353, 1355, 1356, 1357, 1358, 1359, 1350 }; case 886: return { 1288, 1285, 1290, 1289 }; case 887: return { 1737, 1738, 1739, 1741, 1742, 1743, 1740, 1744 }; case 888: return { 1680, 1674, 1675, 1681, 1677, 1678, 1676, 1679 };
        case 1408: return { 3074, 3075, 3076 }; case 194: return { 195, 202, 203, 204, 205, 206 }; case 193: return { 202, 195, 203 };
        // dual stereo versions
        case 1117: case 1119: case 1121: case 1122: case 1123: case 1124: case 1127: case 1128: return { 1929, 1931, 1933 }; case 1118: case 1120: case 1125: case 1126: case 1129: return { 1937, 1931, 1933 };
        case 1032: return { 1875, 1869, 1863, 1870 }; case 1033: return { 1868, 1869, 1863, 1870 }; case 1034: return { 1868, 1869, 1863, 1871 }; case 1035: return { 1868, 1869, 1863, 1872 }; case 1036: return { 1875, 1869, 1863, 1873 }; case 1037: return { 1875, 1869, 1863, 1871 };
        case 872: return { 837, 838, 842 }; case 873: return { 902, 903, 904 }; case 874: return { 962, 963, 966 }; case 875: return { 1156, 1155, 1158 }; case 876: return { 1346, 1350, 1353 }; case 877: return { 1284, 1285, 1287 }; case 878: return { 1734, 1735, 1736 }; case 879: return { 1680, 1681, 1671 };
        default: return {};
    }
}
inline int paramIdFor(MapKind kind, int type, const std::string& key)
{
    if (key == "bypass") return prm::Bypass;
    if (key == "mix") return kind == MapKind::Surround ? 3141 : int(prm::Mix);
    if (key == "mixRear") return kind == MapKind::Surround ? 3142 : 0;
    const auto p = effectParams(type);
    for (size_t i = 0; i < p.size(); ++i) if (key == kKnobKeys[i]) return p[i];
    return 0;
}

inline ReverbFit reverbFit(int type)
{
    switch (type)
    {
        case 1134: case 1136: return { 8, .44, .85, 1949 }; case 1133: case 1137: return { 16, .44, .95, 1950 }; case 1135: case 1139: return { 10, .5, .85, 1951 }; case 1138: return { 8, .44, .9, 1949 }; case 1140: return { 8, .44, .92, 1949 };
        case 1141: return { 4, .3, .9, 1952 }; case 1142: return { 8, .05, .9, 0 }; case 1144: return { 4, .3, .95, 1955 }; case 1132: return { 29, .41195, .80965, 0 };
        case 1117: return { 16, .44242, .78298, 0 }; case 1118: return { 24, .592, .91633, 0 }; case 1119: return { 12, .66515, .81556, 0 }; case 1120: return { 20, .6247, .89476, 0 }; case 1121: return { 12, .29427, .76942, 0 }; case 1122: return { 16, .19573, .68634, 0 };
        case 1123: return { 12, .29427, .592, 0 }; case 1124: return { 8, .29427, .61306, 0 }; case 1125: return { 24, .29427, .85252, 0 }; case 1126: return { 12, .63209, .88836, 0 }; case 1127: return { 24, .35046, .83236, 0 }; case 1128: return { 16, .54247, .91181, 0 }; case 1129: return { 24, .71633, .95516, 0 };
        default: return {};
    }
}
inline double reverbMs(int step, const Context& c) { const double k = c.lo + std::clamp(step, 0, 99) / 99.0 * (c.hi - c.lo); return -0.9 * 637.5 / (48000.0 * std::log10(k)) * 1000.0 * c.size; }
inline double delayCoef(int step) { return step <= 36 ? 0.25 + step * 0.75 / 36.0 : step / 36.0; }          // parts of a quarter note, 1/16 to 1/2
inline const char* noteName(int step) { switch (step) { case 0: return "1/16"; case 4: return "1/8T"; case 6: return "1/16D"; case 12: return "1/8"; case 20: return "1/4T"; case 24: return "1/8D"; case 36: return "1/4"; case 48: return "1/2T"; case 54: return "1/4D"; case 72: return "1/2"; default: return ""; } }

inline double numberAt(const Scale& s, int step) { for (auto& r : s.runs) { if (step < r.count()) return r.words.empty() ? r.from + step * (r.to < r.from ? -r.step : r.step) : 0; step -= r.count(); } return 0; }
inline std::string fmt(double v, int digits, const char* unit) { if (std::abs(v) < 0.5 * std::pow(10.0, -digits)) v = 0; char b[48]; std::snprintf(b, sizeof b, "%.*f%s", digits, v, unit); return b; }
inline std::string timeText(double ms) { return ms < 999.5 ? fmt(ms, 0, "ms") : fmt(ms / 1000.0, 3, "s"); }

inline std::string valueText(const Scale& s, int step, const Context& c)
{
    step = std::clamp(step, 0, s.max());
    switch (s.special)
    {
        case Special::Pan: return step == 99 ? "C" : step < 99 ? "L" + std::to_string(99 - step) : "R" + std::to_string(step - 99);
        case Special::ReverbTime: return c.size > 0 ? timeText(reverbMs(step, c)) : std::to_string(step);
        case Special::DelayCoef: { const std::string t = c.tempoMs > 0 ? timeText(c.tempoMs * delayCoef(step)) : fmt(delayCoef(step), 2, "x"), n = noteName(step); return n.empty() ? t : t + " " + n; }
        case Special::Tempo: return step == 0 ? "Off" : step < 60 ? fmt(step, 0, "ms") : fmt(60000.0 / step, 1, "BPM");
        case Special::None: break;
    }
    for (auto& r : s.runs) { if (step < r.count()) return r.words.empty() ? fmt(r.from + step * r.step, r.digits, r.unit) : std::string(r.words[size_t(step)]); step -= r.count(); }
    return {};
}

// What a typed text means: an exact text of the scale, or the nearest number in the same unit. -1 when it makes no sense.
inline int stepFromText(const Scale& s, const std::string& typed, const Context& c)
{
    auto low = [] (const std::string& t) { std::string o; for (char ch : t) if (ch != ' ') o += char(std::tolower((unsigned char) ch)); return o; };
    const std::string want = low(typed); if (want.empty()) return -1;
    for (int i = 0; i <= s.max(); ++i) { const auto t = valueText(s, i, c); if (low(t) == want) return i; if (s.special == Special::DelayCoef && *noteName(i) && low(noteName(i)) == want) return i; }
    auto number = [&low] (const std::string& t, bool& ok) { const std::string x = low(t); char* e = nullptr; const double v = std::strtod(x.c_str(), &e); ok = e != x.c_str(); const std::string u = ok ? e : ""; return u.rfind("khz", 0) == 0 || u == "k" ? v * 1000 : (u == "s" || u == "sec") ? v * 1000 : v; };
    bool ok = false; double v = number(typed, ok); if (! ok || ! std::isfinite(v)) return -1;
    if (s.special == Special::Tempo) { const bool isTime = want.find("ms") != std::string::npos || want.back() == 's'; return v <= 0 ? 0 : std::clamp(int(std::lround(isTime ? v : 60000.0 / v)), 0, s.max()); }
    const bool bare = want.find_first_not_of("+-.0123456789") == std::string::npos;
    if (bare && s.max() > 0 && valueText(s, s.max(), c).find("kHz") != std::string::npos && v <= 20 && valueText(s, 1, c).find("kHz") != std::string::npos) v *= 1000;
    int best = -1; double gap = 1e300;
    for (int i = 0; i <= s.max(); ++i) { const auto t = valueText(s, i, c); bool g = false; const double x = number(t.substr(0, t.find(' ')), g); if (g && std::abs(x - v) < gap) { gap = std::abs(x - v); best = i; } }
    return best;
}

// knob position (0..127, any fraction) to step and back
inline int stepOf(const Scale& s, float knob) { return std::clamp(int(std::lround(double(knob) / 127.0 * s.max())), 0, s.max()); }
inline float knobOf(const Scale& s, int step) { return s.max() > 0 ? float(127.0 * std::clamp(step, 0, s.max()) / s.max()) : 0.0f; }
}
