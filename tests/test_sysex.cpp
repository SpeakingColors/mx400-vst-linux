// SysEx codec and link against the simulated unit.
#include "SimMx400.h"
#include <cstdio>
#include <random>
using namespace mx400;
static int fails = 0, checks = 0;
#define CHECK(...) do { ++checks; if (!(__VA_ARGS__)) { ++fails; std::printf("FAIL line %d: %s\n", __LINE__, #__VA_ARGS__); } } while (0)
struct Rig
{
    SimMx400 sim; uint64_t now = 0; std::vector<Bytes> sent; Link link { [this] (const Bytes& b) { sent.push_back(b); sim.receive(b); } };
    void run(uint64_t ms = 60000) { for (const uint64_t end = now + ms; now < end; ++now) { link.tick(now); while (! sim.out.empty()) { auto b = sim.out.front(); sim.out.pop_front(); link.receive(b, now); } if (! link.waiting() && sim.out.empty()) { idle++; if (idle > 200) { idle = 0; break; } } else idle = 0; } }
    int idle = 0; void connect() { link.identify(); run(); }
};
int main()
{
    // the four messages known from the study, byte for byte
    CHECK(toHex(sxBuild({ kAny, kAny, kAny, proc::Who, { 0, 0, 0 } })) == "F0 06 7F 7F 7F 01 00 00 00 00 78 F7");
    CHECK(toHex(sxBuild({ kAny, kFamily, 3, proc::ProgramRequest, { 4, 0 } })) == "F0 06 7F 1A 03 2A 00 04 00 4E F7");
    CHECK(toHex(sxBuild({ kAny, kFamily, 3, proc::NamesRequest, { 1 } })) == "F0 06 7F 1A 03 21 00 01 40 F7");
    CHECK(toHex(sxBuild({ kAny, kFamily, 3, proc::DumpRequest, { 0 } })) == "F0 06 7F 1A 03 18 00 00 78 F7");
    std::mt19937 rng(87);
    for (int t = 0; t < 3000; ++t)
    {   // any bytes survive the trip; one wrong bit never does
        SxMsg a { uint8_t(rng() & 127), uint8_t(rng() & 127), uint8_t(rng() & 127), uint8_t(rng() & 127), Bytes(rng() % 40) }; for (auto& b : a.data) b = uint8_t(rng());
        auto w = sxBuild(a); SxMsg b; const bool good = isValidSysex(w) && sxParse(w, b) && b.dev == a.dev && b.product == a.product && b.proc == a.proc && b.data == a.data; if (t < 20 || ! good) CHECK(good);
        w[2 + rng() % (w.size() - 3)] ^= uint8_t(1u << (rng() % 7)); if (sxParse(w, b)) CHECK(false);
        Bytes junk(rng() % 60); for (auto& x : junk) x = uint8_t(rng()); sxParse(junk, b); ParamSet ps; readParams(junk, ps); readNames(junk); checkBackup({ junk, junk, junk });
    }
    for (uint32_t v : { 0u, 127u, 128u, 255u, 256u, 65535u, 65536u, 16777216u, 4294967295u }) { Bytes b; putNum(b, v); Reader r { b }; CHECK(r.num() == v && r.ok && r.i == b.size()); }
    for (auto k : { MapKind::Stereo, MapKind::DualStereo, MapKind::Surround }) { const Map& m = k == MapKind::Stereo ? stereoMap() : k == MapKind::DualStereo ? dualStereoMap() : surroundMap(); std::map<int, int> seen; for (auto& t : effectTypes(k)) { CHECK(effectIndex(m, t.row) >= 0); CHECK(++seen[t.id] == 1); } for (auto& e : m.effects) CHECK(typeIndexByName(k, e.name) >= 0); }
    CHECK(routingValue(1) == 1536 && routingValue(5) == 1540 && routingFromValue(1538) == 3 && routingFromValue(9) == 0);

    for (int dev : { 0, 5, 126 }) for (int product : { 2, 3, 4 })
    {
        Rig r; r.sim.dev = uint8_t(dev); r.sim.product = uint8_t(product); r.connect(); CHECK(r.link.online() && r.link.found().size() == 1 && r.link.found()[0].product == product);
        bool got = false; r.link.readCurrent(0, [&] (bool ok, const ProgramData& p, const std::string&) { got = ok && p.name == "Edit Me" && p.params == r.sim.edit.params; }); r.run(); CHECK(got);
        CHECK(r.sim.writes == 0);
    }
    {   Rig r; r.sim.oldProtocol = true; r.connect(); bool got = false; r.link.readCurrent(0, [&] (bool ok, const ProgramData& p, const std::string&) { got = ok && p.name == "Edit Me"; }); r.run(); CHECK(got); }
    {   Rig r; r.sim.silent = true; bool done = false, ok = true; r.link.identify([&] (bool o, const std::string&) { done = true; ok = o; }); r.run(); CHECK(done && ! ok && ! r.link.online()); }
    for (bool odd : { false, true }) { Rig r; r.sim.oddNames = odd; r.connect(); std::vector<std::string> n; r.link.readBankNames(0, 1, [&] (bool ok, const std::vector<std::string>& v, const std::string&) { if (ok) n = v; }); r.run(); CHECK(n.size() == 99 && n[0] == "User 1" && n[98] == "User 99"); }
    {   // edits of the loaded sound: coalesced, exact value, both directions
        Rig r; r.connect(); r.sent.clear(); for (uint32_t v = 0; v <= 900; ++v) r.link.setParam(0, 2, 1931, v); r.link.setParam(0, 3, prm::EffectType, 1040); r.run();
        CHECK(r.sent.size() == 2 && r.sim.edit.params[{ 2, 1931 }] == 900 && r.sim.edit.params[{ 3, prm::EffectType }] == 1040 && r.sim.writes == 0);
        uint32_t seen = 0; r.link.onParam = [&] (int u, ParamId id, uint32_t v) { if (u == 0 && id == ParamId { 2, 1931 }) seen = v; }; r.sim.turnOnPanel(2, 1931, 4321); r.run(500); CHECK(seen == 4321);
    }
    {   // backup, change things, restore, everything is back
        Rig r; r.connect(); std::vector<Bytes> file; int steps = 0; r.link.backup(0, [&] (int n) { steps = n; }, [&] (bool ok, const std::vector<Bytes>& v, const std::string&) { if (ok) file = v; }); r.run();
        CHECK(checkBackup(file).ok && checkBackup(file).programs == 99 && steps == int(file.size())); file = splitSyx(joinSyx(file));
        std::string res; r.link.store(0, 10, "Rave Hall!", [&] (bool ok, const std::string& s) { res = ok ? s : "FAIL " + s; }); r.run(); CHECK(res == "Rave Hall!" && r.sim.user[10].name == "Rave Hall!" && r.sim.user[9].name == "User 10" && r.sim.user[11].name == "User 12");
        r.link.rename(0, 98, "Last", [&] (bool ok, const std::string& s) { res = ok ? s : "FAIL " + s; }); r.run(); CHECK(res == "Last" && r.sim.user[98].name == "Last");
        bool done = false; r.link.restore(file, {}, [&] (bool ok, const std::string&) { done = ok; }); r.run(600000); CHECK(done && r.sim.restored == 99 && r.sim.user[10].name == "User 11" && r.sim.user[98].name == "User 99" && r.sim.user[10].params == SimMx400().user[10].params);
        auto cut = file; cut.pop_back(); bool said = false; const int before = r.sim.restored; r.link.restore(cut, {}, [&] (bool ok, const std::string&) { said = ! ok; }); r.run(); CHECK(said && r.sim.restored == before);
        auto hurt = file; hurt[50][8] ^= 1; said = false; r.link.restore(hurt, {}, [&] (bool ok, const std::string&) { said = ! ok; }); r.run(); CHECK(said && r.sim.restored == before);
    }
    {   // one program: out, emptied, and back from its file; state, load; a dump that ends by count
        Rig r; r.connect(); ProgramData old; r.link.readProgram(0, kBankUser, 20, [&] (bool ok, const ProgramData& p, const std::string&) { if (ok) old = p; }); r.run(); CHECK(old.name == "User 21" && old.raw.size() == 3);
        std::string res; r.link.writeProgram(0, 20, emptied(old), [&] (bool ok, const std::string& s) { res = ok ? s : "FAIL " + s; }); r.run(); CHECK(res == "Empty" && r.sim.user[20].name == "Empty" && r.sim.user[20].params[{ 2, prm::Bypass }] == 1);
        ProgramData file; int product = 0; CHECK(readProgramFile(splitSyx(joinSyx(old.raw)), file, product) && product == 3 && file.name == "User 21" && file.params == old.params);
        r.link.writeProgram(0, 20, file, [&] (bool ok, const std::string& s) { res = ok ? s : "FAIL " + s; }); r.run(); CHECK(res == "User 21" && r.sim.user[20].params == old.params && r.sim.user[19].name == "User 20" && r.sim.user[21].name == "User 22");
        CHECK(! readProgramFile({ old.raw[0], old.raw[2] }, file, product) && ! readProgramFile({ old.raw[1], old.raw[0], old.raw[2] }, file, product));
        UnitState st; r.link.readState(0, [&] (bool ok, const UnitState& s) { if (ok) st = s; }); r.run(); CHECK(st.major == 1 && st.minor == 12 && st.protocol == 1 && st.bank == 1 && st.index == 4);
        bool ok = false; r.link.load(0, 0, 77, [&] (bool o, const std::string&) { ok = o; }); r.run(); CHECK(ok && r.sim.edit.name == "Fact 78" && r.sim.loadedIndex == 77 && r.sim.writes == 0);
        r.sim.dumpEnd = false; ok = false; std::vector<Bytes> f; r.link.backup(0, {}, [&] (bool o, const std::vector<Bytes>& v, const std::string&) { ok = o; f = v; }); r.run(); CHECK(ok && f.size() == 298 && checkBackup(f).programs == 99);
        Rig o; o.sim.oldProtocol = true; o.connect(); o.link.readState(0, {}); o.run(); o.link.load(0, 1, 3, [&] (bool x, const std::string&) { ok = x; }); o.run(); CHECK(ok && o.sim.loadedIndex == 3);
    }
    {   // failures are reported, never called a success
        Rig r; r.connect(); r.sim.readOnly = true; std::string why; bool ok = true; r.link.store(0, 1, "X", [&] (bool o, const std::string& s) { ok = o; why = s; }); r.run(); CHECK(! ok && why.find("failed") != std::string::npos);
        ok = true; r.link.store(0, 99, "X", [&] (bool o, const std::string&) { ok = o; }); r.run(); CHECK(! ok);
        r.sim.cutAfter = 40; ok = true; r.link.backup(0, {}, [&] (bool o, const std::vector<Bytes>&, const std::string&) { ok = o; }); r.run(); CHECK(! ok); r.sim.cutAfter = -1;
        bool again = false; r.link.readCurrent(0, [&] (bool o, const ProgramData&, const std::string&) { again = o; }); r.run(); CHECK(again);
    }
    std::printf("sysex: %d checks, %d failed\n", checks, fails); return fails ? 1 : 0;
}
