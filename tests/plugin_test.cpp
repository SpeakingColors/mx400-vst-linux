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
        CHECK (p->getInt ("config", -1) == 1);                                           // in a DAW the project keeps its own settings until asked
        p->readUnit();
        CHECK (waitFor ([&] { return p->getInt ("config", -1) == 0; }));                 // the unit is in Stereo
        CHECK (p->getInt ("routingA", 0) == 2);
        CHECK (p->getStr (Mx400Processor::viewKey (mx400::stereoMap(), 1).toRawUTF8()) == "Small Plate");
        CHECK (p->getStr (Mx400Processor::viewKey (mx400::stereoMap(), 2).toRawUTF8()) == "Tape Delay");
        CHECK (p->apvts.getRawParameterValue ("e2_bypass")->load() > 0.5f);
        CHECK (drain (*p).empty());                                                      // and none of it is sent back
        { const juce::ScopedLock sl (lock); sim.turnOnPanel (3, mx400::prm::Bypass, 0); p->testReceive (sim.out.back()); sim.out.clear(); }
        CHECK (waitFor ([&] { return p->apvts.getRawParameterValue ("e2_bypass")->load() < 0.5f; }));
        CHECK (drain (*p).empty());
        setP (*p, "e2_bypass", 1); { auto e = drain (*p); CHECK (e.size() == 1 && e[0].d1 == 40 && e[0].d2 == 127); }   // a real move still goes out
        p->setUnitEffect (1, 1137);
        CHECK (waitFor ([&] { const juce::ScopedLock sl (lock); return sim.edit.params[mx400::ParamId (2, mx400::prm::EffectType)] == 1137; }));
        CHECK (waitFor ([&] { return p->getStr (Mx400Processor::viewKey (mx400::stereoMap(), 1).toRawUTF8()) == "Large Plate"; }));
        p->fetchNames(); CHECK (waitFor ([&] { return p->unitName (1, 99) == "User 99" && p->unitName (0, 1) == "Fact 1"; }));
        p->storeProgram (12, "Hoover Hall"); CHECK (waitFor ([&] { return p->unitView().failed; })); CHECK (sim.writes == 0);      // no backup yet: refused
        p->backupUnit(); CHECK (waitFor ([&] { return Mx400Processor::hasBackup() && ! p->unitView().busy; }));
        p->storeProgram (12, "Hoover Hall"); CHECK (waitFor ([&] { return p->unitName (1, 12) == "Hoover Hall"; }));
        CHECK (sim.user[11].name == "Hoover Hall" && sim.writes == 1);
        CHECK (Mx400Processor::dataDir().getChildFile ("replaced programs").getNumberOfChildFiles (juce::File::findFiles) == 1);
        p->renameProgram (99, "Last One"); CHECK (waitFor ([&] { return p->unitName (1, 99) == "Last One"; }));
        const auto file = Mx400Processor::backupDir().findChildFiles (juce::File::findFiles, false, "*.syx")[0];
        p->restoreUnit (file); CHECK (waitFor ([&] { return p->unitView().status.startsWith ("Restored"); }));
        CHECK (sim.user[11].name == "User 12" && sim.user[98].name == "User 99" && Mx400Processor::backupDir().getNumberOfChildFiles (juce::File::findFiles, "*.syx") == 2);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor()); pump (300);   // the window survives a live link
        ed.reset(); p.reset();
    }

    std::printf ("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
