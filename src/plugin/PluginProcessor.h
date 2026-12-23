#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <atomic>
#include <array>
#include <deque>
#include "Params.h"
#include "../core/Mx400Map.h"
#include "../core/Mx400Midi.h"
#include "../core/Mx400Sysex.h"

// MX400 controller. Audio passes through untouched; the plugin sends MIDI (CC, program change,
// bank select) to the MX400, either straight to a MIDI port or through the host's MIDI output.
// No setting is sent when a project loads unless "Recall on load" is switched on, and then only
// the controls you have touched. Over USB (both ports chosen) it also talks both ways: it asks the
// unit who it is, reads programs and names, makes backups, and stores or restores when you ask.
class Mx400Processor : public juce::AudioProcessor,
                       private juce::Thread,
                       private juce::MidiInputCallback,
                       private juce::AsyncUpdater
{
public:
    Mx400Processor();
    ~Mx400Processor() override;

    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "MX400 Controller"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    // ---- settings (saved with the project) ----
    enum Route { Direct = 0, HostOut = 1, Both = 2 };
    int  getInt (const char* key, int def) const;
    bool getBool (const char* key, bool def) const;
    juce::String getStr (const char* key) const;
    void setSetting (const char* key, const juce::var& v);      // message thread

    mx400::Config config() const { return (mx400::Config) cfg.load(); }
    int routingView (int program) const { return (program == 0 ? routeViewA : routeViewB).load(); }
    const mx400::Map& mapForProgram (int program) const { return mx400::mapFor (config(), routingView (program)); }

    // ---- sending ----
    // CC for a parameter under the current configuration, or -1 when the unit has no such control here.
    int ccFor (int paramIndex, int& channel0) const;
    void sendAllTouched();                 // user action: push every control you have touched
    void resendPrograms();                 // user action: bank + program again
    bool isTouched (int paramIndex) const { return touched[(size_t) paramIndex].load(); }
    void clearTouched();
    std::vector<std::string> lastSent() const;     // newest last, for the monitor on the Settings page
    int sentCount() const { return sent.load(); }

    // ---- MIDI ports ----
    juce::StringArray outputNames() const;         // names, same order as outputIds
    juce::StringArray outputIds() const;
    juce::StringArray inputNames() const;
    juce::StringArray inputIds() const;
    void chooseOutput (const juce::String& id, const juce::String& name);
    void chooseInput (const juce::String& id, const juce::String& name);
    bool outputOpen() const { return outOpen.load(); }
    bool inputOpen() const { return inOpen.load(); }

    // ---- the two-way link (needs the MX400's USB ports, in and out) ----
    struct UnitView
    {
        bool online = false, busy = false, failed = false;  // busy: a long job runs; failed: the last action did not work
        int product = 0, units = 0;                         // product 2 dual stereo, 3 stereo, 4 surround
        std::string current[2];                             // name of the loaded program (A, B)
        mx400::ParamSet params[2];
        std::vector<std::string> names[2];                  // 99 names: factory, user
        juce::String status;                                // one line for the user
    };
    UnitView unitView() const { const juce::ScopedLock sl (viewLock); return view; }
    int uiRevision() const { return uiRev.load(); }        // changes when the window should rebuild
    bool unitOnline() const { return linkUp.load(); }
    bool canReach (int program) const { return linkUp.load() && program < reach.load(); }
    void connectUnit();
    void readUnit();                                        // read what is loaded and show it on the controls
    void fetchNames();
    void backupUnit();
    void restoreUnit (const juce::File&);                   // makes a fresh backup first
    void storeProgram (int program1to99, const juce::String& name);
    void renameProgram (int program1to99, const juce::String& name);
    void setUnitEffect (int effect1to4, int typeId);
    void setUnitRouting (int program, int routing1to5);
    juce::String unitName (int bank, int program1to99) const;
    static juce::File backupDir() { return dataDir().getChildFile ("backups"); }
    static bool hasBackup() { return backupDir().getNumberOfChildFiles (juce::File::findFiles, "*.syx") > 0; }
    bool pickPortsByName();                                 // message thread: choose the MX400's own ports when none are chosen
    static juce::String viewKey (const mx400::Map& m, int effect) { return "view_" + juce::String (m.title).substring (0, 6) + "_" + juce::String (effect); }
    std::function<void (const mx400::Bytes&)> testOut;      // tests only: stands in for the MIDI port
    void testConnect() { testLink = true; }
    void testReceive (const mx400::Bytes& b) { const juce::ScopedLock sl (inLock); incoming.push_back (b); }

    // ---- SysEx capture ----
    struct Capture { juce::Time when; mx400::Bytes data; };
    std::vector<Capture> captures() const;
    void clearCaptures();
    static juce::File dataDir();                   // <app data>/Studio 87/MX400
    juce::File saveCapture (int index);            // writes a .syx file, returns it ({} on failure)
    int saveAllCaptures();

    static std::vector<mx400::Bytes> readSyxFile (const juce::File& f, bool& ok);

private:
    void run() override;
    void serviceOnce();
    void enqueueParam (int i, int value);
    void emit (const mx400::MidiMsg&);
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    void refreshAtomics();
    void checkPorts();                             // sender thread: close unplugged ports, reopen replugged ones
    void snapshotValues();
    void handleAsyncUpdate() override;             // message thread: put what was read from the unit on the controls
    void serviceLink();
    void post (std::function<void()> f) { const juce::ScopedLock sl (inLock); commands.push_back (std::move (f)); }
    void say (const juce::String& s, bool failed = false) { { const juce::ScopedLock sl (viewLock); view.status = s; view.failed = failed; } ++uiRev; }
    void setBusy (bool b) { { const juce::ScopedLock sl (viewLock); view.busy = b; } exclusive = b; ++uiRev; }
    void readCurrentPrograms (bool applyToControls);
    void runBackup (std::function<void (bool)> then);
    void sendSysex (const mx400::Bytes&);
    int unitFor (int program) const { return program == 0 ? 0 : 1; }
    juce::String describe (const mx400::MidiMsg&) const;

    std::vector<std::atomic<float>*> raw;
    std::vector<int> lastSeen;
    int idxBank[2] { -1, -1 }, idxProg[2] { -1, -1 };
    std::vector<std::atomic<bool>> touched;
    mx400::SendQueue queue;

    std::atomic<int> cfg { 1 }, routeViewA { 2 }, routeViewB { 2 }, chA { 1 }, chB { 2 }, routeMode { 0 }, rate { 1 };
    std::atomic<bool> recallOnLoad { false }, manual { false }, thru { true };
    std::atomic<bool> needResync { true }, needSendAll { false }, needPrograms { false }, suspendPolling { false };
    std::atomic<int> sent { 0 };

    juce::CriticalSection portLock;                // guards midiIn/midiOut handles and the wanted device ids
    juce::String wantOutId, wantOutName, wantInId, wantInName;
    juce::CriticalSection outLock;
    std::unique_ptr<juce::MidiOutput> midiOut;
    std::unique_ptr<juce::MidiInput> midiIn;
    std::atomic<bool> outOpen { false }, inOpen { false };

    static constexpr int kFifo = 2048;
    juce::AbstractFifo fifo { kFifo };
    std::array<mx400::MidiMsg, kFifo> fifoBuf;

    // two-way link: everything below runs on the sender thread, the window only sees `view`
    mx400::Link link { [this] (const mx400::Bytes& b) { sendSysex (b); } };
    juce::CriticalSection inLock;
    std::vector<std::function<void()>> commands;
    std::vector<mx400::Bytes> incoming;
    mutable juce::CriticalSection viewLock;
    UnitView view;
    std::atomic<int> uiRev { 0 }, reach { 0 };
    std::atomic<bool> linkUp { false }, applyPending { false }, testLink { false };
    bool exclusive = false, portsWereOpen = false, rereadApply = false;
    int probesLeft = 0;
    double nextProbe = 0, rereadAt = 0;
    std::vector<std::atomic<int>> fromUnit;        // a value that came from the unit: must not be sent back

    mutable juce::CriticalSection logLock;
    std::deque<std::string> log;

    mutable juce::CriticalSection capLock;
    std::vector<Capture> caps;
    mx400::SysexAssembler assembler;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Mx400Processor)
};
