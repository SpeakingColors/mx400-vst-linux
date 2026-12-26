// Linux: the DAW keeps the computer keyboard while the plugin window is used. See KeysDaw.h. Run with xvfb-run.
#include "../src/plugin/PluginProcessor.h"
#include "KeysDaw.h"
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

int main()
{
    XSetErrorHandler([] (Display*, XErrorEvent*) { return 0; });      // a server without a window manager misses some names JUCE uses
    juce::ScopedJuceInitialiser_GUI gui; Daw daw;
    std::unique_ptr<juce::AudioProcessor> p(createPluginFilter()); std::unique_ptr<juce::AudioProcessorEditor> ed(p->createEditorIfNeeded());
    return keysTest(daw, ed, {});
}
