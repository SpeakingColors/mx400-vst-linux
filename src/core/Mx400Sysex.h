#pragma once
// MX400 System Exclusive: messages, program data and the two-way link. Pure C++17, no JUCE.
//
// Status: built from interoperability study and tested against a simulated unit only. NOT yet
// confirmed on a real MX400. Anything that writes to the unit's memory (store, rename, restore)
// is checked by reading back, and the plugin only offers it after a backup has been saved.
#include <algorithm>
#include <cstdint>
#include <functional>
#include <deque>
#include <memory>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "Mx400Map.h"
#include "Mx400Midi.h"

namespace mx400
{
namespace proc
{
enum : uint8_t { Who = 0x01, WhoReply = 0x02, StateRequest = 0x08, State = 0x09, DumpRequest = 0x18, DumpStart = 0x19, DumpEnd = 0x1B, NamesRequest = 0x21, Names = 0x22,
                 Rename = 0x29, ProgramRequest = 0x2A, ProgramStart = 0x2B, ProgramEnd = 0x2C, ProgramParams = 0x2D,
                 Load = 0x38, Store = 0x39, Param = 0x41, Changed = 0x70, Ack = 0x7E, Nack = 0x7F };
}
namespace prm { enum : int { EffectType = 3136, Bypass = 3137, Mix = 3138, Routing = 3140 }; }
constexpr uint8_t kAny = 0x7F, kFamily = 0x1A;
constexpr uint8_t kBankFactory = 0, kBankUser = 1, kBankEdit = 4;
constexpr int kPrograms = 99;

struct SxMsg { uint8_t dev = kAny, family = kFamily, product = kAny, proc = 0; Bytes data; };

// ---- frame: F0 06 dev family product proc [packed data] checksum F7 ----
inline uint8_t sxChecksum(const uint8_t* p, size_t n) { uint8_t x = 0; for (size_t i = 0; i < n; ++i) x ^= p[i]; return x & 0x7F; }

inline Bytes sxBuild(const SxMsg& m)
{
    Bytes b { 0xF0, 0x06, uint8_t(m.dev & 0x7F), uint8_t(m.family & 0x7F), uint8_t(m.product & 0x7F), uint8_t(m.proc & 0x7F) };
    for (size_t i = 0; i < m.data.size(); i += 7)
    {
        const size_t n = std::min<size_t>(7, m.data.size() - i);
        uint8_t high = 0;
        for (size_t k = 0; k < n; ++k) if (m.data[i + k] & 0x80) high |= uint8_t(0x40 >> k);
        b.push_back(high);
        for (size_t k = 0; k < n; ++k) b.push_back(m.data[i + k] & 0x7F);
    }
    b.push_back(sxChecksum(b.data() + 1, b.size() - 1));
    b.push_back(0xF7);
    return b;
}

inline bool sxParse(const Bytes& b, SxMsg& out)
{
    if (! isValidSysex(b) || b.size() < 8 || b[1] != 0x06) return false;
    if (sxChecksum(b.data() + 1, b.size() - 3) != b[b.size() - 2]) return false;
    out = SxMsg { b[2], b[3], b[4], b[5], {} };
    for (size_t i = 6, end = b.size() - 2; i < end;)
    {
        const uint8_t high = b[i++];
        if (i == end) return false;                               // a group leader with nothing behind it
        for (int k = 0; k < 7 && i < end; ++k, ++i) out.data.push_back(uint8_t(b[i] | ((high & (0x40 >> k)) ? 0x80 : 0)));
    }
    return true;
}

// ---- data types ----
inline void putU16(Bytes& b, int v) { b.push_back(uint8_t(v >> 8)); b.push_back(uint8_t(v)); }
inline void putNum(Bytes& b, uint32_t v)
{
    if (v < 128) { b.push_back(uint8_t(v)); return; }
    int n = v > 0xFFFFFF ? 4 : v > 0xFFFF ? 3 : v > 0xFF ? 2 : 1;
    b.push_back(uint8_t(0x80 + n));
    while (n-- > 0) b.push_back(uint8_t(v >> (8 * n)));
}
inline std::string cleanName(const std::string& s, size_t maxLen = 20)
{
    std::string o;
    for (unsigned char c : s) if (c >= 32 && c < 127 && o.size() < maxLen) o += char(c);
    while (! o.empty() && o.back() == ' ') o.pop_back();
    return o;
}
inline void putName(Bytes& b, const std::string& s) { for (char c : cleanName(s)) b.push_back(uint8_t(c)); b.push_back(0); }

struct Reader
{
    const Bytes& b; size_t i = 0; bool ok = true;
    int u8() { if (i >= b.size()) { ok = false; return 0; } return b[i++]; }
    int u16() { const int h = u8(); return (h << 8) | u8(); }
    uint32_t num() { const int c = u8(); if (c < 0x80) return uint32_t(c); const int n = c - 0x80; if (n < 1 || n > 4) { ok = false; return 0; } uint32_t v = 0; for (int k = 0; k < n; ++k) v = (v << 8) | uint32_t(u8()); return v; }
    std::string str() { std::string s; for (;;) { const int c = u8(); if (! ok || c == 0) return s; s += char(c); } }
};

using ParamId = std::pair<int, int>;                               // position (0 global, 1 program, 2 effect 1, 3 effect 2), id
using ParamSet = std::map<ParamId, uint32_t>;

// what the unit says about itself: firmware, protocol and which program is loaded (index 0..98)
struct UnitState { int major = 0, minor = 0, protocol = 1, bank = -1, index = -1; };
struct ProgramData { int bank = 0, index = 0; std::string name; ParamSet params; std::vector<Bytes> raw; };

// Newer units put a position byte in each entry, older ones do not: only one of the two readings uses every byte.
inline bool readParams(const Bytes& d, ParamSet& out)
{
    for (int withPos = 1; withPos >= 0; --withPos)
    {
        Reader r { d }; ParamSet s; const int n = r.u16();
        for (int k = 0; k < n && r.ok; ++k) { const int id = r.u16(), pos = withPos ? r.u8() : 0; const uint32_t v = r.num(); if (pos > 3) r.ok = false; s[{ pos, id }] = v; }
        if (r.ok && r.i == d.size()) { for (auto& e : s) out[e.first] = e.second; return true; }
    }
    return false;
}

// The names reply: bank, how many, then that many zero-ended names. Empty when it does not add up to 99 names.
inline std::vector<std::string> readNames(const Bytes& d)
{
    Reader r { d }; r.u8(); const int n = r.u8(); if (n != kPrograms) return {};
    std::vector<std::string> v; for (int k = 0; k < n && r.ok; ++k) v.push_back(cleanName(r.str()));
    return r.ok ? v : std::vector<std::string>();
}

// A single program from a .syx file (start, parameters, end).
inline bool readProgramFile(const std::vector<Bytes>& msgs, ProgramData& p, int& product)
{
    SxMsg m; int stage = 0; if (msgs.size() < 3 || msgs.size() > 12) return false;
    for (auto& b : msgs)
    {
        if (! sxParse(b, m) || m.family != kFamily) return false;
        if (m.proc == proc::ProgramStart && stage == 0) { Reader r { m.data }; r.u8(); r.u8(); p.name = r.str(); if (! r.ok) return false; product = m.product; stage = 1; }
        else if (m.proc == proc::ProgramParams && stage == 1) { if (! readParams(m.data, p.params)) return false; stage = 2; }
        else if (m.proc == proc::ProgramEnd && stage == 2) stage = 3;
        else return false;
    }
    p.raw = msgs; return stage == 3 && ! p.params.empty();
}
// What "delete" leaves behind: the unit has no empty slots, so the slot keeps a valid program that does nothing: both effects bypassed.
inline ProgramData emptied(ProgramData p) { p.name = "Empty"; for (auto& e : p.params) if (e.first.second == prm::Bypass) e.second = 1; return p; }

inline const char* nackText(int code)
{
    switch (code)
    {
        case 0: return "not supported"; case 1: return "unknown parameter"; case 2: return "unknown effect"; case 4: return "bad section"; case 5: return "bad program number";
        case 6: return "bad bank"; case 7: return "checksum"; case 8: case 9: return "wrong size"; case 0x0A: return "too fast"; case 0x0B: return "wrong mode"; case 0x0C: return "failed"; case 0x0D: return "bad data";
        default: return "refused";
    }
}

// ---- effect and routing lists ----
struct EffectType { int id; const char* name; const char* row; };   // row = the effect row of the CC map that names its knobs
inline const std::vector<EffectType>& effectTypes(MapKind k)
{
    static const std::vector<EffectType> stereo {
        { 1134, "Small Hall", "Hall Reverbs" }, { 1133, "Large Hall", "Hall Reverbs" }, { 1135, "Drum Hall", "Hall Reverbs" }, { 1136, "Vocal Hall", "Hall Reverbs" },
        { 1138, "Small Plate", "Plate Reverbs" }, { 1137, "Large Plate", "Plate Reverbs" }, { 1139, "Drum Plate", "Plate Reverbs" }, { 1140, "Vocal Plate", "Plate Reverbs" },
        { 1141, "Chamber", "Chamber Reverb" }, { 1142, "Room", "Room Reverb" }, { 1143, "Ambience", "Ambience Reverb" }, { 1130, "Gated Reverb", "Gated / Reverse Reverb" }, { 1131, "Reverse Reverb", "Gated / Reverse Reverb" }, { 1132, "Spring", "Spring Reverb" },
        { 1038, "Studio Delay", "Stereo Studio Delay" }, { 1039, "Mono Delay", "Mono Delay" }, { 1040, "Pong Delay", "Pong Delay" }, { 1041, "2-Tap Delay", "2-Tap Delay" }, { 1042, "Mod Delay", "Modulated Delay" }, { 1043, "Tape Delay", "Tape / Reverse Delay" }, { 1044, "Reverse Delay", "Tape / Reverse Delay" },
        { 881, "Chorus", "Chorus" }, { 882, "Flanger", "Flanger" }, { 883, "Phaser", "Phaser" }, { 884, "Tremolo / Pan", "Tremolo / Panner" }, { 885, "Rotary", "Rotary" }, { 886, "Vibrato", "Vibrato" }, { 887, "Pitch Shift", "Pitch Shift / Detune" }, { 888, "Detune", "Pitch Shift / Detune" },
        { 1408, "De Esser", "DeEsser" }, { 194, "Compressor", "Compressor" } };
    static const std::vector<EffectType> half {
        { 1117, "Small Hall", "Small Hall" }, { 1118, "Large Hall", "Large Hall" }, { 1119, "Small Plate", "Small Plate" }, { 1120, "Large Plate", "Large Plate" }, { 1121, "Chamber", "Chamber" }, { 1122, "Room", "Room" }, { 1123, "Studio", "Studio" }, { 1124, "Ambience", "Ambience" },
        { 1125, "Vocal Hall", "Vocal Hall" }, { 1126, "Vocal Plate", "Vocal Plate" }, { 1127, "Drum Hall", "Drum Hall" }, { 1128, "Drum Plate", "Drum Plate" }, { 1129, "Arena", "Arena" }, { 1130, "Gated", "Gated" }, { 1131, "Reverse", "Reverse" }, { 1132, "Spring", "Spring" },
        { 1032, "Studio Delay", "Studio Delay" }, { 1033, "Mono Delay", "Mono Delay" }, { 1034, "Tape Delay", "Tape Delay" }, { 1035, "Pong Delay", "Pong Delay" }, { 1036, "Modulated Delay", "Modulated Delay" }, { 1037, "Reverse Delay", "Reverse Delay" },
        { 872, "Chorus", "Chorus" }, { 873, "Flanger", "Flanger" }, { 874, "Phaser", "Phaser" }, { 875, "Tremolo / Pan", "Tremolo / Pan" }, { 876, "Rotary", "Rotary" }, { 877, "Vibrato", "Vibrato" }, { 878, "Pitch Shift", "Pitch Shift" }, { 879, "Detune", "Detune" }, { 1408, "De Esser", "De Esser" }, { 193, "Compressor", "Compressor" } };
    static const std::vector<EffectType> surround { { 1144, "Surround Hall", "Surround Hall" } };
    return k == MapKind::Stereo ? stereo : k == MapKind::DualStereo ? half : surround;
}
inline int typeIndexByName(MapKind k, const std::string& n) { auto& t = effectTypes(k); for (size_t i = 0; i < t.size(); ++i) if (n == t[i].name) return int(i); for (size_t i = 0; i < t.size(); ++i) if (n == t[i].row) return int(i); return -1; }
inline int typeIndexById(MapKind k, uint32_t id) { auto& t = effectTypes(k); for (size_t i = 0; i < t.size(); ++i) if (uint32_t(t[i].id) == id) return int(i); return -1; }
inline uint32_t routingValue(int routing1to5) { return uint32_t(1535 + std::min(5, std::max(1, routing1to5))); }   // 1536 dual mono .. 1540 stereo
inline int routingFromValue(uint32_t v) { return v >= 1536 && v <= 1540 ? int(v) - 1535 : 0; }

// ---- a whole-unit backup file (.syx) ----
struct BackupCheck { bool ok = false; int programs = 0; std::string why; };
inline BackupCheck checkBackup(const std::vector<Bytes>& msgs)
{
    BackupCheck c; SxMsg m; int announced = 0;
    if (msgs.size() < 3) { c.why = "too short"; return c; }
    for (size_t i = 0; i < msgs.size(); ++i)
    {
        if (! sxParse(msgs[i], m) || m.family != kFamily) { c.why = "message " + std::to_string(i + 1) + " is not a valid MX400 message"; return c; }
        if (i == 0 && m.proc != proc::DumpStart) { c.why = "it does not start like an MX400 backup"; return c; }
        if (i == 0) { Reader r { m.data }; announced = r.u16(); }
        if (i + 1 == msgs.size() && m.proc != proc::DumpEnd && (announced == 0 || size_t(announced) + 1 != msgs.size())) { c.why = "the end is missing"; return c; }
        if (m.proc == proc::ProgramStart) ++c.programs;
    }
    if (c.programs == 0) { c.why = "it holds no programs"; return c; }
    c.ok = true; return c;
}

// ---- the link: one request at a time, answers matched by type, clear failure when the unit stays silent ----
class Link
{
public:
    struct Unit { uint8_t dev = kAny, product = kAny; };            // product 02 dual stereo, 03 stereo, 04 surround
    using Done = std::function<void(bool, const std::string&)>;

    explicit Link(std::function<void(const Bytes&)> out) : send(std::move(out)) {}
    std::function<void(int unit, ParamId, uint32_t)> onParam;       // a value changed on the unit
    std::function<void()> onChanged;                                // the unit says something changed: read again

    bool online() const { return ! units.empty(); }
    const std::vector<Unit>& found() const { return units; }
    size_t waiting() const { return jobs.size(); }
    void reset() { jobs.clear(); units.clear(); pending.clear(); protocols.clear(); }

    // read only
    void identify(Done done = {})
    {
        Job j; j.out = { SxMsg { kAny, kAny, kAny, proc::Who, { 0, 0, 0 } } }; j.timeout = 700; j.collect = true;
        auto got = std::make_shared<std::vector<Unit>>();
        j.onMsg = [got] (const SxMsg& m, const Bytes&) { if (m.proc == proc::WhoReply && m.family == kFamily && (m.product == 2 || m.product == 3 || m.product == 4)) { for (auto& u : *got) if (u.dev == m.dev && u.product == m.product) return Step::Used; got->push_back({ m.dev, m.product }); return Step::Used; } return Step::Ignore; };
        j.done = [this, got, done] (bool, const std::string&) { units = *got; std::sort(units.begin(), units.end(), [] (const Unit& a, const Unit& b) { return a.dev < b.dev; }); protocols.assign(units.size(), 1); if (done) done(! units.empty(), units.empty() ? "no answer" : ""); };
        jobs.push_back(std::move(j));
    }
    void readState(int unit, std::function<void(bool, const UnitState&)> cb)
    {
        Job j; j.out = { msg(unit, proc::StateRequest, {}) }; j.timeout = 1000; auto st = std::make_shared<UnitState>();
        j.onMsg = [st] (const SxMsg& m, const Bytes&)
        {
            if (m.proc != proc::State) return Step::Ignore;
            Reader r { m.data }; auto bcd = [] (int v) { return (v >> 4) * 10 + (v & 15); };
            st->major = bcd(r.u8()); st->minor = bcd(r.u8()); r.u8(); r.u8(); st->protocol = r.u8(); st->bank = r.u8(); st->index = r.u8();
            return r.ok ? Step::Finished : Step::Fail;
        };
        j.done = [this, unit, st, cb] (bool ok, const std::string&) { if (ok && unit < int(protocols.size())) protocols[size_t(unit)] = st->protocol; if (cb) cb(ok, *st); };
        jobs.push_back(std::move(j));
    }
    void readProgram(int unit, int bank, int index, std::function<void(bool, const ProgramData&, const std::string&)> cb)
    {
        Job j; j.out = { msg(unit, proc::ProgramRequest, { uint8_t(bank), uint8_t(index) }) }; j.timeout = 3000;
        auto p = std::make_shared<ProgramData>(); p->bank = bank; p->index = index; auto started = std::make_shared<bool>(false), bad = std::make_shared<bool>(false);
        j.onMsg = [p, started, bad] (const SxMsg& m, const Bytes& raw)
        {
            if (m.proc == proc::ProgramStart) { *started = true; p->params.clear(); p->raw = { raw }; Reader r { m.data }; r.u8(); r.u8(); p->name = r.str(); return Step::Used; }
            if (! *started) return Step::Ignore;
            if (m.proc == proc::ProgramParams) { p->raw.push_back(raw); if (! readParams(m.data, p->params)) *bad = true; return Step::Used; }
            if (m.proc == proc::ProgramEnd) { p->raw.push_back(raw); return *bad ? Step::Fail : Step::Finished; }
            return Step::Ignore;
        };
        j.done = [p, cb] (bool ok, const std::string& why) { if (cb) cb(ok, *p, ok ? "" : why.empty() ? "unreadable program" : why); };
        jobs.push_back(std::move(j));
    }
    // What is loaded now. Units with the older protocol keep it at another address.
    void readCurrent(int unit, std::function<void(bool, const ProgramData&, const std::string&)> cb)
    {
        readProgram(unit, kBankEdit, 0, [this, unit, cb] (bool ok, const ProgramData& p, const std::string& why)
        { if (ok) cb(true, p, ""); else if (why == "no answer") cb(false, p, why); else readProgram(unit, kBankUser, 0xFF, cb); });
    }
    void readBankNames(int unit, int bank, std::function<void(bool, const std::vector<std::string>&, const std::string&)> cb)
    {
        Job j; j.out = { msg(unit, proc::NamesRequest, { uint8_t(bank) }) }; j.timeout = 4000;
        auto names = std::make_shared<std::vector<std::string>>();
        j.onMsg = [names] (const SxMsg& m, const Bytes&) { if (m.proc != proc::Names) return Step::Ignore; *names = readNames(m.data); return names->empty() ? Step::Fail : Step::Finished; };
        j.done = [this, unit, bank, names, cb] (bool ok, const std::string& why)
        { if (ok) cb(true, *names, ""); else if (why == "no answer" && ! online()) cb(false, {}, why); else namesOneByOne(unit, bank, 0, names, cb); };
        jobs.push_back(std::move(j));
    }
    void backup(int unit, std::function<void(int)> progress, std::function<void(bool, const std::vector<Bytes>&, const std::string&)> cb)
    {
        (void) unit; Job j; j.out = { SxMsg { kAny, kFamily, kAny, proc::DumpRequest, { 0 } } }; j.timeout = 8000;       // the whole MX400: every configuration
        auto all = std::make_shared<std::vector<Bytes>>(); auto total = std::make_shared<int>(0);
        j.onMsg = [all, total, progress] (const SxMsg& m, const Bytes& raw)
        {
            if (all->empty() && m.proc != proc::DumpStart) return Step::Ignore;
            if (all->empty()) { Reader r { m.data }; *total = r.u16(); }
            all->push_back(raw); if (progress) progress(int(all->size()));
            return m.proc == proc::DumpEnd || (*total > 0 && int(all->size()) == *total + 1) ? Step::Finished : Step::Used;
        };
        j.done = [all, cb] (bool ok, const std::string& why) { const auto c = checkBackup(*all); cb(ok && c.ok, *all, ! ok ? why : c.why); };
        jobs.push_back(std::move(j));
    }

    // loads a program into the edit buffer, like turning the program knob
    void load(int unit, int bank, int index, Done done)
    {
        Job j; j.timeout = 2500; j.onMsg = ackStep; j.done = std::move(done);
        j.out = { protocolOf(unit) >= 1 ? msg(unit, proc::Store, { uint8_t(bank), uint8_t(index), kBankEdit, 0, 0, 1 }) : msg(unit, proc::Load, { uint8_t(bank), uint8_t(index) }) };
        jobs.push_back(std::move(j));
    }

    // these change the unit's memory
    void store(int unit, int slot, const std::string& name, Done done) { Bytes d { kBankEdit, 0, kBankUser, uint8_t(slot) }; putName(d, name); d.push_back(0); write(unit, proc::Store, d, slot, name, std::move(done)); }
    // Puts a whole program into a user slot (undo of a store, or an emptied slot) and reads it back.
    void writeProgram(int unit, int slot, const ProgramData& p, Done done)
    {
        if (slot < 0 || slot >= kPrograms || p.params.empty()) { done(false, "bad program"); return; }
        Bytes a { kBankUser, uint8_t(slot) }; putName(a, p.name); a.push_back(0); a.push_back(2);
        Bytes b; putU16(b, int(p.params.size())); for (auto& e : p.params) { putU16(b, e.first.second); if (protocolOf(unit) >= 1) b.push_back(uint8_t(e.first.first)); putNum(b, e.second); }
        auto msgs = std::make_shared<std::vector<Bytes>>(std::vector<Bytes> { sxBuild(msg(unit, proc::ProgramStart, a)), sxBuild(msg(unit, proc::ProgramParams, b)), sxBuild(msg(unit, proc::ProgramEnd, {})) });
        restoreStep(msgs, 0, {}, [this, unit, slot, p, done] (bool ok, const std::string& why)
        {
            if (! ok) { done(false, why); return; }
            readProgram(unit, kBankUser, slot, [p, done] (bool ok2, const ProgramData& r, const std::string& w) { const bool same = ok2 && r.params == p.params && cleanName(r.name) == cleanName(p.name); done(same, same ? cleanName(r.name) : ok2 ? "the program read back differently" : w); });
        });
    }
    void rename(int unit, int slot, const std::string& name, Done done) { Bytes d { kBankUser, uint8_t(slot) }; putName(d, name); write(unit, proc::Rename, d, slot, name, std::move(done)); }
    void restore(std::vector<Bytes> msgs, std::function<void(int, int)> progress, Done done)
    {
        const auto c = checkBackup(msgs); if (! c.ok) { done(false, c.why); return; }
        restoreStep(std::make_shared<std::vector<Bytes>>(std::move(msgs)), 0, std::move(progress), std::move(done));
    }

    // Edits what is loaded now (not stored). Only the newest value of a parameter waits.
    void setParam(int unit, int pos, int id, uint32_t value) { for (auto& p : pending) if (p.unit == unit && p.id == ParamId { pos, id }) { p.value = value; return; } pending.push_back({ unit, { pos, id }, value }); }

    void receive(const Bytes& raw, uint64_t nowMs)
    {
        SxMsg m; if (! sxParse(raw, m)) return;
        if (! jobs.empty() && jobs.front().sent)
        {
            auto& j = jobs.front();
            if (m.proc == proc::Nack && ! j.collect) { finish(false, std::string("the MX400 answered: ") + nackText(m.data.empty() ? -1 : m.data[m.data.size() - 1])); return; }
            const Step s = j.onMsg(m, raw);
            if (s == Step::Finished) { finish(true, ""); return; }
            if (s == Step::Fail) { finish(false, ""); return; }
            if (s == Step::Used) { if (! j.collect) j.deadline = nowMs + j.timeout; return; }
        }
        if (m.proc == proc::Param)
        {
            for (int withPos = 1; withPos >= 0; --withPos)
            {
                Reader r { m.data }; const int id = r.u16(), pos = withPos ? r.u8() : 0; const uint32_t v = r.num();
                if (r.ok && r.i == m.data.size() && pos <= 3) { if (onParam) onParam(unitOf(m), { pos, id }, v); break; }
            }
        }
        else if (m.proc == proc::Changed && onChanged) onChanged();
    }
    void tick(uint64_t nowMs)
    {
        if (! jobs.empty())
        {
            auto& j = jobs.front();
            if (! j.sent) { j.sent = true; j.deadline = nowMs + j.timeout; for (auto& m : j.out) send(sxBuild(m)); for (auto& r : j.rawOut) send(r); return; }
            if (nowMs >= j.deadline) finish(j.collect, "no answer");
            return;
        }
        if (! pending.empty() && nowMs >= nextParam)
        {
            const auto p = pending.front(); pending.pop_front(); nextParam = nowMs + 15;
            Bytes d; putU16(d, p.id.second); if (protocolOf(p.unit) >= 1) d.push_back(uint8_t(p.id.first)); putNum(d, p.value); send(sxBuild(msg(p.unit, proc::Param, d)));
        }
    }
private:
    enum class Step { Ignore, Used, Finished, Fail };
    struct Job { std::vector<SxMsg> out; std::vector<Bytes> rawOut; uint64_t timeout = 2000, deadline = 0; bool sent = false, collect = false; std::function<Step(const SxMsg&, const Bytes&)> onMsg; Done done; };
    struct Pending { int unit; ParamId id; uint32_t value; };

    SxMsg msg(int unit, uint8_t p, Bytes d) const { const Unit u = unit >= 0 && unit < int(units.size()) ? units[size_t(unit)] : Unit {}; return { u.dev, kFamily, u.product, p, std::move(d) }; }
    int protocolOf(int unit) const { return unit >= 0 && unit < int(protocols.size()) ? protocols[size_t(unit)] : 1; }
    int unitOf(const SxMsg& m) const { for (size_t i = 0; i < units.size(); ++i) if (units[i].dev == m.dev && units[i].product == m.product) return int(i); return 0; }
    void finish(bool ok, const std::string& why) { auto d = std::move(jobs.front().done); jobs.pop_front(); if (d) d(ok, why); }
    void pushNext(Job j) { jobs.push_front(std::move(j)); }
    static Step ackStep(const SxMsg& m, const Bytes&) { return m.proc == proc::Ack ? Step::Finished : Step::Ignore; }

    void namesOneByOne(int unit, int bank, int i, std::shared_ptr<std::vector<std::string>> names, std::function<void(bool, const std::vector<std::string>&, const std::string&)> cb)
    {
        if (i == 0) names->clear();
        if (i >= kPrograms) { cb(true, *names, ""); return; }
        readProgram(unit, bank, i, [this, unit, bank, i, names, cb] (bool ok, const ProgramData& p, const std::string& why) { if (! ok) { cb(false, {}, why); return; } names->push_back(p.name); namesOneByOne(unit, bank, i + 1, names, cb); });
    }
    void write(int unit, uint8_t p, Bytes d, int slot, const std::string& name, Done done)
    {
        if (slot < 0 || slot >= kPrograms) { done(false, "bad program number"); return; }
        Job j; j.out = { msg(unit, p, std::move(d)) }; j.timeout = 10000; j.onMsg = ackStep;
        j.done = [this, unit, slot, want = cleanName(name), done] (bool ok, const std::string& why)
        {
            if (! ok) { done(false, why); return; }
            readProgram(unit, kBankUser, slot, [want, done] (bool ok2, const ProgramData& r, const std::string& w)
            { const auto got = cleanName(r.name); if (! ok2) done(false, "stored, but reading it back failed: " + w); else if (got.empty() != want.empty() || want.compare(0, got.size(), got) != 0) done(false, "the program read back as \"" + got + "\""); else done(true, got); });
        };
        jobs.push_back(std::move(j));
    }
    void restoreStep(std::shared_ptr<std::vector<Bytes>> msgs, size_t i, std::function<void(int, int)> progress, Done done)
    {
        if (i >= msgs->size()) { done(true, ""); return; }
        Job j; j.rawOut = { (*msgs)[i] }; j.timeout = i + 1 == msgs->size() ? 30000 : 2000; j.onMsg = ackStep;
        j.done = [this, msgs, i, progress, done] (bool ok, const std::string& why)
        {
            if (! ok) { done(false, "stopped at message " + std::to_string(i + 1) + " of " + std::to_string(msgs->size()) + ": " + why); return; }
            if (progress) progress(int(i + 1), int(msgs->size()));
            restoreStep(msgs, i + 1, progress, done);
        };
        pushNext(std::move(j));
    }

    std::function<void(const Bytes&)> send;
    std::vector<Unit> units; std::vector<int> protocols;
    std::deque<Job> jobs;
    std::deque<Pending> pending;
    uint64_t nextParam = 0;
};
}
