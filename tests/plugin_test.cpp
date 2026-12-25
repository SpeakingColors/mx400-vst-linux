// Processor checks: parameters to MIDI, no send on load, recall, manual mode, programs, coalescing.
// Runs the real processor offline through the DAW MIDI output route (no hardware, no display).
#include "../src/plugin/PluginProcessor.h"
#include "SimMx400.h"
#include <cstdio>

static int fails = 0, checks = 0;
#define CHECK(...) do { ++checks; if (!(__VA_ARGS__)) { ++fails; std::printf ("FAIL line %d: %s\n", __LINE__, #__VA_ARGS__); } } while (0)

struct Ev { int ch, d1, d2; bool prog; };

static std::vector<Ev> drain (Mx400Processor& p, int waitMs = 120)
{
    juce::Thread::sleep (waitMs);
    std::vector<Ev> out;
    for (int round = 0; round < 6; ++round)
    {
        juce::AudioBuffer<float> buf (2, 256); buf.clear();
        juce::MidiBuffer mb;
        p.processBlock (buf, mb);
        for (auto m : mb)
        {
            const auto msg = m.getMessage();
            if (msg.isController()) out.push_back ({ msg.getChannel(), msg.getControllerNumber(), msg.getControllerValue(), false });
            else if (msg.isProgramChange()) out.push_back ({ msg.getChannel(), msg.getProgramChangeNumber(), 0, true });
        }
        juce::Thread::sleep (20);
    }
    return out;
}

static void setP (Mx400Processor& p, const char* id, int v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 ((float) v));
}

static void setPf (Mx400Processor& p, const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); }

static std::unique_ptr<Mx400Processor> make (int config = 1, int route = 1)
{
    auto p = std::make_unique<Mx400Processor>();
    p->setPlayConfigDetails (2, 2, 44100.0, 256);
    p->setSetting ("config", config);
    p->setSetting ("route", route);           // 1 = DAW MIDI output
    p->setSetting ("rate", 0);                // fast
    drain (*p, 30);                           // let the sender settle
    return p;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    Mx400Processor::setupFile().deleteFile();

    {   // nothing is sent at start
        auto p = make();
        CHECK (drain (*p).empty());
    }
    {   // Dual Stereo, routing view 2 (Dual Stereo map): channel A and B, CC numbers from the map
        auto p = make (1);
        setP (*p, "e1_p1", 100);  auto e = drain (*p);
        CHECK (e.size() == 1 && e[0].ch == 1 && e[0].d1 == 14 && e[0].d2 == 100);
        setP (*p, "e2_mix", 33);  e = drain (*p);
        CHECK (e.size() == 1 && e[0].ch == 1 && e[0].d1 == 27 && e[0].d2 == 33);
        setP (*p, "e3_mix", 44);  e = drain (*p);
        CHECK (e.size() == 1 && e[0].ch == 2 && e[0].d1 == 26 && e[0].d2 == 44);      // program B on channel B
        setP (*p, "e4_p2", 5);    e = drain (*p);
        CHECK (e.size() == 1 && e[0].ch == 2 && e[0].d1 == 22 && e[0].d2 == 5);
        setP (*p, "e1_bypass", 1); e = drain (*p);
        CHECK (e.size() == 1 && e[0].d1 == 13 && e[0].d2 == 127);
        setP (*p, "e1_bypass", 0); e = drain (*p);
        CHECK (e.size() == 1 && e[0].d1 == 13 && e[0].d2 == 0);
        setP (*p, "a_gbypass", 1); e = drain (*p);
        CHECK (e.size() == 1 && e[0].ch == 1 && e[0].d1 == 120 && e[0].d2 == 127);   // program bypass, program A
        setP (*p, "b_gbypass", 1); e = drain (*p);
        CHECK (e.size() == 1 && e[0].ch == 2 && e[0].d1 == 120 && e[0].d2 == 127);   // program B on channel B
        setP (*p, "b_gbypass", 0); e = drain (*p);
        CHECK (e.size() == 1 && e[0].ch == 2 && e[0].d1 == 120 && e[0].d2 == 0);
        setP (*p, "a_gbypass", 0); e = drain (*p);
        setP (*p, "a_routing", 3); e = drain (*p);
        CHECK (e.size() == 1 && e[0].ch == 1 && e[0].d1 == 28 && e[0].d2 == 3);
        setP (*p, "e1_x3", 9);    e = drain (*p);
        CHECK (e.empty());                                                              // Dual Stereo map has no extra 3
    }
    {   // Dual Stereo with routing 5 uses the stereo map
        auto p = make (1);
        p->setSetting ("routingA", 5);
        setP (*p, "e1_x4", 70); auto e = drain (*p);
        CHECK (e.size() == 1 && e[0].d1 == 21 && e[0].d2 == 70);
    }
    {   // Stereo configuration: map p47/48, no program B
        auto p = make (0);
        setP (*p, "e1_mix", 10); setP (*p, "e2_mix", 20); setP (*p, "e3_mix", 30);
        auto e = drain (*p);
        CHECK (e.size() == 2);
        if (e.size() == 2) { CHECK (e[0].d1 == 27 && e[0].d2 == 10); CHECK (e[1].d1 == 54 && e[1].d2 == 20); }
        setP (*p, "e2_x8", 99); e = drain (*p);
        CHECK (e.size() == 1 && e[0].d1 == 52 && e[0].d2 == 99);
        setP (*p, "b_prog", 5); e = drain (*p);
        CHECK (e.empty());                                                              // program B only in Dual Stereo
    }
    {   // Surround
        auto p = make (2);
        setP (*p, "e1_mix", 11); setP (*p, "e1_mixRear", 22); setP (*p, "e2_mix", 33);
        auto e = drain (*p);
        CHECK (e.size() == 2);
        if (e.size() == 2) { CHECK (e[0].d1 == 26 && e[0].d2 == 11); CHECK (e[1].d1 == 27 && e[1].d2 == 22); }
        setP (*p, "e1_assignB", 7); e = drain (*p);
        CHECK (e.size() == 1 && e[0].d1 == 30);
    }
    {   // programs: bank select then program change, on the right channel
        auto p = make (1);
        setP (*p, "a_prog", 7); auto e = drain (*p);
        CHECK (e.size() == 2 && ! e[0].prog && e[0].d1 == 32 && e[0].d2 == 0 && e[1].prog && e[1].d1 == 6 && e[1].ch == 1);
        setP (*p, "b_bank", 1); setP (*p, "b_prog", 99); e = drain (*p);
        CHECK (e.size() == 2 && e[0].d1 == 32 && e[0].d2 == 1 && e[0].ch == 2 && e[1].prog && e[1].d1 == 98 && e[1].ch == 2);
        p->resendPrograms(); e = drain (*p);
        CHECK (e.size() == 4);
    }
    {   // a fast sweep is coalesced and ends on the last value
        auto p = make (1);
        for (int v = 0; v <= 127; ++v) setP (*p, "e1_p2", v);
        auto e = drain (*p, 200);
        CHECK (! e.empty() && e.size() < 20 && e.back().d1 == 15 && e.back().d2 == 127);
    }
    {   // project load is not a move; recall on load sends only touched controls
        juce::MemoryBlock state;
        {
            auto p = make (1);
            setP (*p, "e1_p1", 50); setP (*p, "e2_p3", 60);
            drain (*p);
            p->getStateInformation (state);
        }
        {
            auto p = make (1);
            p->setStateInformation (state.getData(), (int) state.getSize());
            CHECK (drain (*p).empty());                                                  // nothing on load
            CHECK (p->isTouched (mxp::indexOf ("e1_p1")) && p->isTouched (mxp::indexOf ("e2_p3")) && ! p->isTouched (mxp::indexOf ("e1_p2")));
            p->sendAllTouched();
            auto e = drain (*p);
            CHECK (e.size() == 2);
        }
        {
            auto p = make (1);
            p->setSetting ("recallOnLoad", true);
            p->setStateInformation (state.getData(), (int) state.getSize());
            auto e = drain (*p);                                                         // saved state has recallOnLoad false again: nothing
            CHECK (e.empty());
            juce::MemoryBlock st2; p->setSetting ("recallOnLoad", true); p->getStateInformation (st2);
            auto q = make (1);
            q->setStateInformation (st2.getData(), (int) st2.getSize());
            e = drain (*q);
            CHECK (e.size() == 2);                                                       // total recall when switched on
        }
    }
    {   // manual mode: nothing until Send all
        auto p = make (1);
        p->setSetting ("manual", true);
        setP (*p, "e1_p1", 77);
        CHECK (drain (*p).empty());
        p->sendAllTouched();
        auto e = drain (*p);
        CHECK (e.size() == 1 && e[0].d1 == 14 && e[0].d2 == 77);
        p->clearTouched(); p->sendAllTouched();
        CHECK (drain (*p).empty());
    }
    {   // host MIDI pass-through setting
        auto p = make (1);
        juce::AudioBuffer<float> buf (2, 64); buf.clear();
        juce::MidiBuffer in; in.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
        p->processBlock (buf, in);
        CHECK (! in.isEmpty());                                                          // passes through by default
        p->setSetting ("thru", false);
        juce::MidiBuffer in2; in2.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
        p->processBlock (buf, in2);
        CHECK (in2.isEmpty());
    }

    {   // the two-way link against the simulated unit: read, follow the panel, never echo, store and restore safely
        Mx400Processor::dataDir().deleteRecursively();                                   // run.sh and CI give this test its own HOME
        auto p = make (1);
        SimMx400 sim; juce::CriticalSection lock;
        p->testOut = [&] (const mx400::Bytes& b) { std::deque<mx400::Bytes> answers; { const juce::ScopedLock sl (lock); sim.receive (b); answers.swap (sim.out); } for (auto& a : answers) p->testReceive (a); };
        auto pump = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };
        auto waitFor = [&] (std::function<bool()> f) { for (int i = 0; i < 400; ++i) { if (f()) return true; pump (20); } return false; };
        p->testConnect();
        CHECK (waitFor ([&] { return p->unitOnline(); }));
        CHECK (waitFor ([&] { return p->unitView().current[0] == "Edit Me"; }));
        CHECK (waitFor ([&] { return p->getInt ("config", -1) == 0; }));                 // the unit is in Stereo
        CHECK (p->getInt ("routingA", 0) == 2);
        CHECK (p->getStr (Mx400Processor::viewKey (mx400::stereoMap(), 1).toRawUTF8()) == "Small Plate");
        CHECK (p->getStr (Mx400Processor::viewKey (mx400::stereoMap(), 2).toRawUTF8()) == "Tape Delay");
        CHECK (p->apvts.getRawParameterValue ("e2_bypass")->load() > 0.5f);
        CHECK (drain (*p).empty());                                                      // and none of it is sent back
        { const juce::ScopedLock sl (lock); sim.turnOnPanel (3, mx400::prm::Bypass, 0); p->testReceive (sim.out.back()); sim.out.clear(); }
        CHECK (waitFor ([&] { return p->apvts.getRawParameterValue ("e2_bypass")->load() < 0.5f; }));
        CHECK (drain (*p).empty());
        auto unit = [&] (int pos, int id) { const juce::ScopedLock sl (lock); return (int) sim.edit.params[mx400::ParamId (pos, id)]; };
        setP (*p, "e2_bypass", 1); CHECK (waitFor ([&] { return unit (3, mx400::prm::Bypass) == 1; })); CHECK (drain (*p).empty());   // a real move goes out as an exact value, not as MIDI
        // knobs in real units, both ways
        auto say = [&] (const char* id) { return p->textFor (mxp::indexOf (id), p->apvts.getRawParameterValue (id)->load()); };
        auto type = [&] (const char* id, const char* text) { setPf (*p, id, p->knobFor (mxp::indexOf (id), text, -1.0f)); };
        type ("e2_p1", "140 bpm"); CHECK (waitFor ([&] { return unit (3, 1868) == 429; })); CHECK (say ("e2_p1") == "139.9BPM");
        type ("e2_p2", "1/8d"); CHECK (waitFor ([&] { return unit (3, 1869) == 24; })); CHECK (say ("e2_p2") == "322ms 1/8D");
        type ("e1_p1", "40ms"); CHECK (waitFor ([&] { return unit (2, 1929) == 40; })); CHECK (say ("e1_p1") == "40ms");
        { const juce::ScopedLock sl (lock); sim.out.clear(); sim.turnOnPanel (2, 1929, 77); sim.turnOnPanel (3, 1863, 100); for (auto& a : sim.out) p->testReceive (a); sim.out.clear(); }
        juce::Thread::sleep (520); { const juce::ScopedLock sl (lock); sim.turnOnPanel (2, 1929, 77); p->testReceive (sim.out.back()); sim.out.clear(); }
        CHECK (waitFor ([&] { return say ("e1_p1") == "77ms" && say ("e2_p3") == "R-Hold"; })); CHECK (unit (2, 1929) == 77);
        setP (*p, "a_bank", 1); setP (*p, "a_prog", 33); CHECK (waitFor ([&] { const juce::ScopedLock sl (lock); return sim.loadedBank == 1 && sim.loadedIndex == 32 && sim.edit.name == "User 33"; })); CHECK (waitFor ([&] { return p->unitView().current[0] == "User 33"; }));
        { const juce::ScopedLock sl (lock); sim.loadedIndex = 49; sim.edit = sim.user[49]; p->testReceive (mx400::sxBuild ({ sim.dev, mx400::kFamily, sim.product, mx400::proc::Changed, { 0, 1, 49 } })); }
        CHECK (waitFor ([&] { return std::lround (p->apvts.getRawParameterValue ("a_prog")->load()) == 50; })); CHECK (drain (*p).empty()); { const juce::ScopedLock sl (lock); CHECK (sim.loadedIndex == 49); }
        p->setUnitEffect (1, 1137);
        CHECK (waitFor ([&] { const juce::ScopedLock sl (lock); return sim.edit.params[mx400::ParamId (2, mx400::prm::EffectType)] == 1137; }));
        CHECK (waitFor ([&] { return p->getStr (Mx400Processor::viewKey (mx400::stereoMap(), 1).toRawUTF8()) == "Large Plate"; }));
        CHECK (waitFor ([&] { return p->unitName (0, 1, 99) == "User 99" && p->unitName (0, 0, 1) == "Fact 1"; }));          // read by themselves
        p->fetchNames(); CHECK (waitFor ([&] { return p->unitView().status.startsWith ("Factory and user names read"); }));
        p->storeProgram (0, 12, "Hoover Hall"); CHECK (waitFor ([&] { return p->unitView().failed; })); CHECK (sim.writes == 0);      // no backup yet: refused
        p->backupUnit(); CHECK (waitFor ([&] { return Mx400Processor::hasBackup() && ! p->unitView().busy; }));
        p->storeProgram (0, 12, "Hoover Hall"); CHECK (waitFor ([&] { return p->unitName (0, 1, 12) == "Hoover Hall"; }));
        CHECK (sim.user[11].name == "Hoover Hall" && sim.writes == 1);
        CHECK (Mx400Processor::dataDir().getChildFile ("replaced programs").getNumberOfChildFiles (juce::File::findFiles) == 1);
        p->renameProgram (0, 99, "Last One"); CHECK (waitFor ([&] { return p->unitName (0, 1, 99) == "Last One"; }));
        p->deleteProgram (0, 7); CHECK (waitFor ([&] { return p->unitName (0, 1, 7) == "Empty"; })); CHECK (sim.user[6].name == "Empty" && sim.user[6].params[mx400::ParamId (2, mx400::prm::Bypass)] == 1);
        p->importProgram (0, 8, Mx400Processor::replacedDir().findChildFiles (juce::File::findFiles, false, "*User 7 *")[0]); CHECK (waitFor ([&] { return p->unitName (0, 1, 8) == "User 7"; })); CHECK (sim.user[7].params == SimMx400().user[6].params);
        {   // copy a factory program into a chosen user slot, and one program to a file and back
            const auto before = sim.user[20].name; p->copyProgram (0, 0, 3, 21); CHECK (waitFor ([&] { return p->unitName (0, 1, 21) == juce::String (mx400::cleanName (sim.factory[2].name)); }));
            CHECK (sim.user[20].params == sim.factory[2].params); CHECK (Mx400Processor::replacedDir().findChildFiles (juce::File::findFiles, false, "*User 21 *").size() == 1); CHECK (before != sim.user[20].name);
            const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mx400-one.syx"); f.deleteFile(); const int w = sim.writes; p->exportProgram (0, 1, 9, f); CHECK (waitFor ([&] { return p->unitView().status.startsWith ("Saved"); })); CHECK (sim.writes == w);
            p->importProgram (0, 30, f); CHECK (waitFor ([&] { return p->unitName (0, 1, 30) == juce::String (mx400::cleanName (sim.user[8].name)); })); CHECK (sim.user[29].params == sim.user[8].params); f.deleteFile();
        }
        const auto file = Mx400Processor::backupDir().findChildFiles (juce::File::findFiles, false, "*.syx")[0];
        p->restoreUnit (file); CHECK (waitFor ([&] { return p->unitView().status.startsWith ("Restored"); }));
        CHECK (sim.user[11].name == "User 12" && sim.user[98].name == "User 99" && Mx400Processor::backupDir().getNumberOfChildFiles (juce::File::findFiles, "*.syx") == 2);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor()); pump (300);   // the window survives a live link
        ed->setSize (1200, 752); ed.reset(); ed.reset (p->createEditor()); CHECK (ed->getWidth() == 1200);                // and comes back as it was left
        ed.reset(); p.reset();
    }

    {   // Dual Stereo: two programs, two addresses, one plugin
        auto p = make (1); SimMx400 a, b; a.product = b.product = 2; b.dev = 1; b.silentDump = true; for (auto& u : b.user) u.name = "B " + u.name; b.edit.name = "Side B"; b.edit.params[{ 1, mx400::prm::Routing }] = 1539;
        for (auto* s : { &a, &b }) { s->edit.params = { { { 1, mx400::prm::Routing }, s == &a ? 1537u : 1539u }, { { 2, mx400::prm::EffectType }, 1118 }, { { 2, 1937 }, 60 }, { { 2, 1931 }, 40 }, { { 2, 1933 }, 5 }, { { 3, mx400::prm::EffectType }, 1033 }, { { 3, 1868 }, 500 }, { { 3, mx400::prm::Mix }, s == &a ? 11u : 22u } }; }
        juce::CriticalSection lock; p->testOut = [&] (const mx400::Bytes& m) { std::deque<mx400::Bytes> o; { const juce::ScopedLock sl (lock); a.receive (m); b.receive (m); o = a.out; o.insert (o.end(), b.out.begin(), b.out.end()); a.out.clear(); b.out.clear(); } for (auto& x : o) p->testReceive (x); };
        auto pump = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }; auto waitFor = [&] (std::function<bool()> f) { for (int i = 0; i < 400; ++i) { if (f()) return true; pump (20); } return false; };
        p->testConnect(); CHECK (waitFor ([&] { return p->canReach (1) && p->unitView().current[1] == "Side B" && p->getInt ("routingB", 0) == 4; }));
        CHECK (waitFor ([&] { return p->textFor (mxp::indexOf ("e4_mix"), p->apvts.getRawParameterValue ("e4_mix")->load()) == "22"; }));
        setPf (*p, "e3_p1", p->knobFor (mxp::indexOf ("e3_p1"), "99ms", -1)); CHECK (waitFor ([&] { const juce::ScopedLock sl (lock); return b.edit.params[mx400::ParamId (2, 1937)] == 99; })); CHECK (a.edit.params[mx400::ParamId (2, 1937)] == 60);
        p->fetchNames(); CHECK (waitFor ([&] { return p->unitName (1, 1, 99) == "B User 99" && p->unitName (0, 1, 99) == "User 99"; }));
        p->storeProgram (1, 5, "B Hall"); CHECK (waitFor ([&] { return p->unitName (1, 1, 5) == "B Hall"; })); CHECK (b.user[4].name == "B Hall" && a.user[4].name == "User 5" && b.user[4].params == b.edit.params);
        p->renameProgram (1, 6, "B Two"); CHECK (waitFor ([&] { return p->unitName (1, 1, 6) == "B Two"; })); CHECK (a.writes == 0);
        // the project's whole sound goes back onto the unit when recall is on
        p->setSetting ("recallOnLoad", true); juce::MemoryBlock st; p->getStateInformation (st);
        { const juce::ScopedLock sl (lock); for (auto* s : { &a, &b }) { s->edit.params[{ 2, 1937 }] = 1; s->edit.params[{ 3, 1868 }] = 1; s->edit.params[{ 2, mx400::prm::EffectType }] = 1119; } }
        auto q = make (1); q->testOut = p->testOut = [&] (const mx400::Bytes& m) { std::deque<mx400::Bytes> o; { const juce::ScopedLock sl (lock); a.receive (m); b.receive (m); o = a.out; o.insert (o.end(), b.out.begin(), b.out.end()); a.out.clear(); b.out.clear(); } for (auto& x : o) q->testReceive (x); };
        p.reset(); q->testConnect(); q->setStateInformation (st.getData(), (int) st.getSize());
        CHECK (waitFor ([&] { const juce::ScopedLock sl (lock); return b.edit.params[mx400::ParamId (2, 1937)] == 99 && a.edit.params[mx400::ParamId (2, 1937)] == 60 && a.edit.params[mx400::ParamId (3, 1868)] == 500 && a.edit.params[mx400::ParamId (2, mx400::prm::EffectType)] == 1118; }));
        q->setSetting ("recallOnLoad", false); q.reset();
    }
    {   // projects from 0.1 (whole numbers) open with the same knob positions
        auto p = make (0); juce::MemoryBlock st; p->getStateInformation (st); auto xml = juce::AudioProcessor::getXmlFromBinary (st.getData(), (int) st.getSize()); int set = 0;
        for (auto* c : xml->getChildIterator()) if (c->getStringAttribute ("id") == "e1_p2") { c->setAttribute ("value", 73.0); ++set; } else if (c->getStringAttribute ("id").startsWith ("duck") || c->getStringAttribute ("id").startsWith ("sd_")) c->setAttribute ("id", "gone_" + c->getStringAttribute ("id"));
        juce::MemoryBlock old; juce::AudioProcessor::copyXmlToBinary (*xml, old); auto q = make (0); q->setStateInformation (old.getData(), (int) old.getSize()); CHECK (set == 1 && std::abs (q->apvts.getRawParameterValue ("e1_p2")->load() - 73.0f) < 1e-4f && q->apvts.getRawParameterValue ("duck_on")->load() < 0.5f);
    }
    {   // Dual Stereo projects from up to 0.1.2 did not open again once an effect was picked: they do now
        auto p = make (1); p->setSetting (Mx400Processor::viewKey (mx400::dualStereoMap(), 1).toRawUTF8(), "Arena"); setP (*p, "e1_p2", 44); juce::MemoryBlock st; p->getStateInformation (st);
        auto q = make (0); q->setStateInformation (st.getData(), (int) st.getSize()); CHECK (q->getInt ("config", 0) == 1 && q->effectTypeId (1) == 1129);
        juce::String t = juce::String::fromUTF8 ((const char*) st.getData() + 8, (int) st.getSize() - 8).replace ("view_DualS_", "view_Dual S_"); juce::MemoryBlock old (st.getData(), 8); old.append (t.toRawUTF8(), t.getNumBytesAsUTF8() + 1);
        auto o = make (0); o->setStateInformation (old.getData(), (int) old.getSize()); CHECK (o->getInt ("config", 0) == 1 && o->effectTypeId (1) == 1129 && std::abs (o->apvts.getRawParameterValue ("e1_p2")->load() - 44) < 0.01f);
    }
    {   // audio: untouched by default; Direct I/O sends out, brings back, and the ping sets the latency; the setup is remembered
        auto p = make (0); p->prepareToPlay (48000, 480); juce::MidiBuffer mb; juce::AudioBuffer<float> b (2, 480); juce::Random rnd (3); for (int c = 0; c < 2; ++c) for (int i = 0; i < 480; ++i) b.setSample (c, i, rnd.nextFloat() - 0.5f); auto was = b; p->processBlock (b, mb); bool same = true; for (int c = 0; c < 2; ++c) for (int i = 0; i < 480; ++i) same = same && juce::exactlyEqual (b.getSample (c, i), was.getSample (c, i)); CHECK (same);
        p->setDirect (true); CHECK (p->ioStatus().isNotEmpty()); p->processBlock (b, mb); CHECK (b.getMagnitude (0, 480) < 1e-9f);       // nothing chosen yet: silence, no crash
        p->io.testStart (48000, 256, 48000, 480); std::vector<float> wire (2000, 0.0f); size_t w = 0; bool deaf = false;
        double host = 0, dev = 0; auto run = [&] (double seconds) { const double until = host + seconds; float peak = 0; while (host < until) { if (host <= dev) { for (int i = 0; i < 480; ++i) for (int c = 0; c < 2; ++c) b.setSample (c, i, 0.0f); p->processBlock (b, mb); peak = juce::jmax (peak, b.getMagnitude (0, 480)); host += 0.01; juce::MessageManager::getInstance()->runDispatchLoopUntil (1); } else { juce::AudioBuffer<float> i (4, 256), o (4, 256); i.clear(); for (int k = 0; k < 256; ++k) { const size_t at = (w + (size_t) k) % wire.size(); i.setSample (0, k, wire[at]); i.setSample (1, k, wire[at]); } p->io.testCallback (i.getArrayOfReadPointers(), 4, o.getArrayOfWritePointers(), 4, 256); for (int k = 0; k < 256; ++k) { wire[w] = deaf ? 0.0f : o.getSample (0, k); w = (w + 1) % wire.size(); } dev += 256.0 / 48000; } } return peak; };
        run (2.5); p->pingIo(); const float leak = run (4.0); CHECK (p->getLatencySamples() > 2000 && p->getLatencySamples() < 6000); CHECK (leak < 1e-6f); CHECK (p->ioStatus().startsWith ("measured")); std::printf ("  direct I/O: %d samples, %s\n", p->getLatencySamples(), p->ioStatus().toRawUTF8());
        p->apvts.state.setProperty ("ioOut", "T|ADAT (5+6) (X)|0", nullptr); p->saveSetup(); p->setSetting ("chA", 7); auto q = make (0); CHECK (q->getStr ("ioOut") == "T|ADAT (5+6) (X)|0" && q->getInt ("chA", 1) == 7 && q->directMode()); q.reset();
        // the search order: matching pairs first, never the speakers
        std::vector<DirectIo::Entry> outs, ins; for (auto n : { "ADAT (1+2) (X)", "Speakers A (X)", "ADAT (3+4) (X)", "TV (HDMI)" }) outs.push_back ({ juce::String ("T|") + n + "|0", n }); for (auto n : { "ADAT (3+4) (X)", "ADAT (7+8) (X)", "Microphone (Y)" }) ins.push_back ({ juce::String ("T|") + n + "|0", n });
        const auto order = Mx400Processor::huntOrder (outs, ins); CHECK (order.size() == 4 && order[0].first == "T|ADAT (3+4) (X)|0" && order[0].second == order[0].first); for (auto& o : order) CHECK (! o.first.contains ("Speakers") && ! o.first.contains ("TV"));
        p->testIoOpen = [&] (const juce::String& o, const juce::String& i) { p->io.testStart (48000, 256, 48000, 480); deaf = ! (o == "T|ADAT (3+4) (X)|0" && i == "T|ADAT (7+8) (X)|0"); return true; };
        p->testFind (order); double t0 = juce::Time::getMillisecondCounterHiRes(); while (p->finding() && juce::Time::getMillisecondCounterHiRes() - t0 < 40000) run (0.2);
        CHECK (p->getStr ("ioOut") == "T|ADAT (3+4) (X)|0" && p->getStr ("ioIn") == "T|ADAT (7+8) (X)|0" && p->ioStatus().startsWith ("found")); std::printf ("  search: %s\n", p->ioStatus().toRawUTF8());
        p->setDirect (false); CHECK (p->getLatencySamples() == 0); Mx400Processor::setupFile().deleteFile();
    }
    {   // the ducker works on the return, in time with the DAW
        struct Head : juce::AudioPlayHead { double ppq = 0; juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setIsPlaying (true); i.setPpqPosition (ppq); i.setBpm (120.0); return i; } } head;
        auto p = make (0); p->prepareToPlay (48000, 480); p->setPlayHead (&head); setP (*p, "duck_on", 1); juce::MidiBuffer mb; float low = 1, top = 0;
        for (int k = 0; k < 200; ++k) { juce::AudioBuffer<float> b (2, 480); for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::fill (b.getWritePointer (c), 0.5f, 480); p->processBlock (b, mb); head.ppq += 0.02; if (k > 60) { const auto r = b.findMinMax (0, 0, 480); low = juce::jmin (low, r.getStart()); top = juce::jmax (top, r.getEnd()); } }
        CHECK (low < 0.16f && top > 0.49f);
    }

    std::printf ("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
