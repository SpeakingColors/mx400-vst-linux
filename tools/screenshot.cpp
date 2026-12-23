// Renders the real editor offscreen to PNG files (docs/screenshot.png and one per page).
// Usage: MX400Screenshots <output folder>
#include "../src/plugin/PluginEditor.h"
#include "../tests/SimMx400.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::File out = argc > 1 ? juce::File (argv[1]) : juce::File::getCurrentWorkingDirectory();
    out.createDirectory();
    Mx400Processor proc;
    proc.setSetting ("config", 1);
    // a few values so the pictures show the knobs and graphs in use (not sent anywhere: no port is open)
    auto set = [&proc] (const char* id, int v) { auto* p = proc.apvts.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 ((float) v)); };
    set ("e1_p1", 40); set ("e1_p2", 90); set ("e1_p3", 60); set ("e1_mix", 70); set ("e2_mix", 45);
    set ("e2_p1", 55); set ("e2_p2", 40); set ("e2_p3", 80); set ("a_prog", 25); set ("b_prog", 12);
    set ("duck_on", 1); set ("sd_on", argc > 2 ? 1 : 0);
    // a simulated unit answers, so the pictures show the two-way link in use
    SimMx400 sim; sim.edit.name = "Example Hall";
    sim.edit.params = { { { 1, 3140 }, 1537 }, { { 2, 3136 }, 1133 }, { { 2, 3137 }, 0 }, { { 2, 3138 }, 60 }, { { 2, 1937 }, 40 }, { { 2, 1931 }, 60 }, { { 2, 1950 }, 4 }, { { 2, 1938 }, 49 }, { { 2, 1939 }, 60 }, { { 2, 1954 }, 5 }, { { 2, 1940 }, 6 }, { { 2, 1943 }, 3 }, { { 2, 1942 }, 5 }, { { 2, 1934 }, 65 }, { { 2, 1944 }, 60 }, { { 2, 1946 }, 45 },
                        { { 3, 3136 }, 1043 }, { { 3, 3137 }, 0 }, { { 3, 3138 }, 57 }, { { 3, 1868 }, 429 }, { { 3, 1869 }, 24 }, { { 3, 1863 }, 55 }, { { 3, 1887 }, 99 }, { { 3, 1871 }, 20 } };
    if (argc > 2) { sim.product = 4; sim.edit.params = { { { 1, 3140 }, 1541 }, { { 2, 3136 }, 1144 }, { { 2, 3141 }, 99 }, { { 2, 3142 }, 80 }, { { 2, 1937 }, 30 }, { { 2, 1931 }, 70 }, { { 2, 1955 }, 12 }, { { 2, 1938 }, 30 }, { { 2, 1939 }, 60 }, { { 2, 1954 }, 6 }, { { 2, 1940 }, 8 }, { { 2, 1943 }, 3 }, { { 2, 1942 }, 5 }, { { 2, 1934 }, 65 }, { { 2, 1944 }, 20 }, { { 2, 1946 }, 45 } }; }
    proc.testOut = [&] (const mx400::Bytes& b) { sim.receive (b); while (! sim.out.empty()) { proc.testReceive (sim.out.front()); sim.out.pop_front(); } };
    auto pump = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };
    proc.testConnect(); pump (1500); proc.readUnit(); pump (500); proc.fetchNames(); pump (500);
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    auto* e = dynamic_cast<Mx400Editor*> (ed.get());
    e->setVisible (true);
    pump (300);
    const char* names[] = { "panel", "library", "surround", "settings" };
    for (int i = 0; i < 4; ++i)
    {
        e->showPage (i);
        pump (300);
        auto img = e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        auto f = out.getChildFile (juce::String ("mx400-") + names[i] + ".png");
        f.deleteFile();
        juce::FileOutputStream os (f);
        if (os.openedOk()) png.writeImageToStream (img, os);
    }
    return 0;
}
