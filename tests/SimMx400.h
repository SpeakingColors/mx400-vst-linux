#pragma once
// A stand-in MX400 for the tests: answers like the unit is expected to. It proves our logic, not the real hardware.
#include "../src/core/Mx400Sysex.h"
struct SimMx400
{
    uint8_t dev = 0, product = 3; bool oldProtocol = false, silent = false, oddNames = false, readOnly = false; int cutAfter = -1, loadedBank = 1, loadedIndex = 4; bool dumpEnd = true, silentDump = false;
    mx400::ProgramData edit; std::vector<mx400::ProgramData> user, factory; int writes = 0, acks = 0, restored = 0, badFrames = 0;
    std::deque<mx400::Bytes> out;
    SimMx400()
    {
        for (int b = 0; b < 2; ++b) for (int i = 0; i < 99; ++i) { mx400::ProgramData p; p.bank = b; p.index = i; p.name = (b ? "User " : "Fact ") + std::to_string(i + 1); p.params = { { { 1, mx400::prm::Routing }, 1537 }, { { 2, mx400::prm::EffectType }, uint32_t(i % 2 ? 1134 : 1138) }, { { 2, mx400::prm::Bypass }, 0 }, { { 2, 1931 }, uint32_t(300 + i) }, { { 3, mx400::prm::EffectType }, 1043 }, { { 3, mx400::prm::Bypass }, 1 }, { { 3, 1869 }, 2500 } }; (b ? user : factory).push_back(p); }
        edit = user[4]; edit.name = "Edit Me";
    }
    void say(uint8_t p, mx400::Bytes d) { if (cutAfter == 0) return; if (cutAfter > 0) --cutAfter; out.push_back(mx400::sxBuild({ dev, mx400::kFamily, product, p, std::move(d) })); }
    void ack() { ++acks; say(mx400::proc::Ack, { 0 }); }
    void nack(uint8_t c) { say(mx400::proc::Nack, { c }); }
    void sendProgram(const mx400::ProgramData& p, int bank, int index)
    {
        mx400::Bytes s { uint8_t(bank), uint8_t(index) }; for (char c : p.name) s.push_back(uint8_t(c)); s.push_back(0); s.push_back(0); s.push_back(1); say(mx400::proc::ProgramStart, s);
        mx400::Bytes d; mx400::putU16(d, int(p.params.size())); for (auto& e : p.params) { mx400::putU16(d, e.first.second); if (! oldProtocol) d.push_back(uint8_t(e.first.first)); mx400::putNum(d, e.second); } say(mx400::proc::ProgramParams, d);
        say(mx400::proc::ProgramEnd, { uint8_t(bank), uint8_t(index) });
    }
    void receive(const mx400::Bytes& raw)
    {
        using namespace mx400;
        SxMsg m; if (silent) return; if (! sxParse(raw, m)) { ++badFrames; return; }
        if ((m.dev != kAny && m.dev != dev) || (m.family != kAny && m.family != kFamily) || (m.product != kAny && m.product != product)) return;
        const auto& d = m.data;
        switch (m.proc)
        {
            case proc::Who: say(proc::WhoReply, { 1, 0, 0, 1 }); break;
            case proc::ProgramRequest:
                if (oldProtocol ? (d[0] == kBankUser && d[1] == 0xFF) : d[0] == kBankEdit) sendProgram(edit, d[0], d[1]);
                else if (d[0] > 1) nack(6); else if (d[1] >= 99) nack(5); else sendProgram((d[0] ? user : factory)[d[1]], d[0], d[1]);
                break;
            case proc::NamesRequest: { if (oddNames) { say(proc::Names, { d[0], 1, 2, 3 }); break; } Bytes b { d[0], 99 }; for (auto& p : d[0] ? user : factory) { for (char c : p.name) b.push_back(uint8_t(c)); b.push_back(0); } say(proc::Names, b); break; }
            case proc::StateRequest: say(proc::State, { 0x01, 0x12, 0, 0, uint8_t(oldProtocol ? 0 : 1), uint8_t(loadedBank), uint8_t(loadedIndex), 0 }); break;
            case proc::Load: loadedBank = d[0]; loadedIndex = d[1]; edit = (d[0] ? user : factory)[d[1]]; ack(); break;
            case proc::DumpRequest: if (silentDump) break; if (m.product != kAny || m.dev != kAny) { nack(4); break; } say(proc::DumpStart, { uint8_t(dumpEnd ? 1 : 1), uint8_t(dumpEnd ? 42 : 41), 0, 0, 0, 0, 0 }); for (int i = 0; i < 99; ++i) sendProgram(user[size_t(i)], 1, i); if (dumpEnd) say(proc::DumpEnd, { 0 }); break;
            case proc::Store: { if (d.size() < 6) { nack(8); break; } if (d[2] == kBankEdit) { loadedBank = d[0]; loadedIndex = d[1]; edit = (d[0] ? user : factory)[d[1]]; ack(); break; } if (readOnly) { nack(0x0C); break; } if (d.back() != 0 || d[d.size() - 2] != 0) { nack(8); break; } Reader r { d }; r.u8(); r.u8(); r.u8(); const int i = r.u8(); if (i >= 99) { nack(5); break; } user[size_t(i)] = edit; user[size_t(i)].name = r.str(); ++writes; ack(); break; }
            case proc::Rename: { Reader r { d }; r.u8(); const int i = r.u8(); if (i >= 99) { nack(5); break; } user[size_t(i)].name = r.str(); ++writes; ack(); break; }
            case proc::Param: { Reader r { d }; const int id = r.u16(), pos = r.u8(); edit.params[{ pos, id }] = r.num(); break; }
            case proc::ProgramStart: { Reader r { d }; r.u8(); cur = r.u8(); user[size_t(cur)].name = r.str(); ++restored; ack(); break; }
            case proc::ProgramParams: user[size_t(cur)].params.clear(); readParams(d, user[size_t(cur)].params); ack(); break;
            case proc::ProgramEnd: case proc::DumpStart: case proc::DumpEnd: ack(); break;
            default: nack(0);
        }
    }
    void turnOnPanel(int pos, int id, uint32_t v) { edit.params[{ pos, id }] = v; mx400::Bytes d; mx400::putU16(d, id); d.push_back(uint8_t(pos)); mx400::putNum(d, v); say(mx400::proc::Param, d); }
    int cur = 0;
};
