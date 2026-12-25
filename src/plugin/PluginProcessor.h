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
#include "../core/Mx400Values.h"
#include "../core/Mx400Audio.h"
#include "DirectIo.h"

// MX400 controller. Audio passes through untouched unless you switch on Direct I/O, the return ducker or
// the surround depth. Settings go to the MX400 as exact values over its USB port, or as MIDI (CC, program
// change, bank select) through any MIDI port or the host's MIDI output.
// No setting is sent when a project loads unless "Recall on load" is switched on, and then only
// the controls you have touched. Over USB (both ports chosen) it also talks both ways: it asks the
// unit who it is, reads programs and names, makes backups, and stores or restores when you ask.
class Mx400Processor : public juce::AudioProcessor,
                       private juce::Thread,
                       private juce::MidiInputCallback,
                       private juce::AsyncUpdater,
                       private juce::Timer
{
public:
    Mx400Processor();
    ~Mx400Processor() override;

    void prepareToPlay (double, int) override;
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

    // ---- real values ----
    struct Bound { int unit = 0, pos = 0, id = 0; const mx400::Scale* scale = nullptr; };
    Bound bound (int paramIndex) const;                     // what a knob drives with the effect that is chosen now; id 0 when unknown
    int effectTypeId (int effect1to4) const { return fxType[(size_t) (effect1to4 - 1)].load(); }
    mx400::Context context (int effect1to4) const;
    juce::String textFor (int paramIndex, float knob) const;
    float knobFor (int paramIndex, const juce::String& typed, float fallback) const;
    bool effectExists (int effect1to4) const;
    void tapTempo (int effect1to4);

    // ---- audio: Direct I/O, ducker, depth ----
    DirectIo io;
    mx400::Ducker ducker;
    bool directMode() const { return ioMode.load(); }
    void setDirect (bool on);                               // message thread
    void chooseIo (bool output, const juce::String& entry);
    void pingIo();
    void findIo();                                          // starts or stops the search for the pair the MX400 is wired to
    void testFind (std::vector<std::pair<juce::String, juce::String>> order) { hunt = std::move (order); huntAt = 0; huntStage = 0; startTimer (100); }
    void saveSetup();
    bool finding() const { return ! hunt.empty(); }
    static juce::File setupFile() { return dataDir().getChildFile ("my-setup.xml"); }   // ports, channels and wiring: new copies of the plugin start with it
    static std::vector<std::pair<juce::String, juce::String>> huntOrder (const std::vector<DirectIo::Entry>& outs, const std::vector<DirectIo::Entry>& ins);
    std::function<bool (const juce::String&, const juce::String&)> testIoOpen;   // tests only
    bool pinging() const { return pingWait.load() || pingState.load() != 0; }
    juce::String ioStatus() const { const juce::ScopedLock sl (viewLock); return ioText; }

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
        std::vector<std::string> names[2][2];               // per program (A, B): 99 factory and 99 user names
        mx400::UnitState state[2];
        juce::String status;                                // one line for the user
    };
    UnitView unitView() const { const juce::ScopedLock sl (viewLock); return view; }
    int uiRevision() const { return uiRev.load(); }        // changes when the window should rebuild
    bool unitOnline() const { return linkUp.load(); }
    bool canReach (int program) const { return linkUp.load() && program < reach.load(); }
    void connectUnit();
    void readUnit();                                        // read what is loaded and show it on the controls
    void fetchNames (bool quiet = false);
    void backupUnit();
    void restoreUnit (const juce::File&);                   // makes a fresh backup first
    void storeProgram (int which, int program1to99, const juce::String& name);        // which: 0 = program A, 1 = program B
    void renameProgram (int which, int program1to99, const juce::String& name);
    void deleteProgram (int which, int program1to99);       // keeps a copy in a file, then leaves a program that does nothing
    void importProgram (int which, int program1to99, const juce::File&);
    void exportProgram (int which, int bank, int program1to99, const juce::File&);          // one program as a file; only reads
    void copyProgram (int which, int fromBank, int from1to99, int toUser1to99);              // factory or user program into a user slot, old one kept in a file
    static juce::File replacedDir() { return dataDir().getChildFile ("replaced programs"); }
    void setUnitEffect (int effect1to4, int typeId);
    void setUnitRouting (int program, int routing1to5);
    juce::String unitName (int which, int bank, int program1to99) const;
    static juce::File backupDir() { return dataDir().getChildFile ("backups"); }
    static bool hasBackup() { return backupDir().getNumberOfChildFiles (juce::File::findFiles, "*.syx") > 0; }
    bool pickPortsByName();                                 // message thread: choose the MX400's own ports when none are chosen
    static juce::String viewKey (const mx400::Map& m, int effect) { return "view_" + juce::String (m.title).substring (0, 6).removeCharacters (" ") + "_" + juce::String (effect); }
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
    void enqueueParam (int i, float value);
    void toHost (const mx400::MidiMsg&);
    void sendProgramNow (int pr);
    void recallToUnit();
    void servicePing();
    void note (const char*, const mx400::Bytes&);             // one line of the debug log
    bool wantNames = false;
    void sayIo (const juce::String& s) { { const juce::ScopedLock sl (viewLock); ioText = s; } ++uiRev; }
    void loadSetup();
public:
    void keepWidth (int);          // the window opens as it was left
private:
    void timerCallback() override;                 // the search, one pair at a time
    std::vector<std::pair<juce::String, juce::String>> hunt; size_t huntAt = 0; int huntStage = 0; double huntUntil = 0; juce::String huntOut, huntIn;
    void openIo();                                 // message thread
    void keepCopyThen (int which, int slot, std::function<void (const mx400::ProgramData&)>);
    void setName (int which, int slot, const std::string&);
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
    std::vector<float> lastSeen;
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
    std::vector<std::atomic<float>> fromUnit;      // a value that came from the unit: must not be sent back
    std::vector<std::atomic<uint32_t>> movedAt;    // when you last moved a knob here: the unit's own report must not pull it back
    std::array<std::atomic<int>, 4> fxType {};
    std::atomic<bool> restored { false }, recallPending { false };
    std::atomic<int> tapCc { 0 }, stateGen { 0 };
    double pushKnobsAt = 0, tapAt[4] {}, tapGap[4] {};

    std::atomic<bool> ioMode { false }, needIoOpen { false }, pingWait { false };
    std::atomic<int> pingState { 0 };              // 0 idle, 1 asked, 2 running (audio thread), 3 finished
    std::vector<float> pingTone, pingHeard;
    int pingPos = 0;
    double pingAt = 0, hostRate = 48000.0;
    int hostBlock = 512;
    std::atomic<int> pingResult { -2 };
    std::vector<std::pair<int, mx400::ParamId>> pingMix; std::vector<uint32_t> pingMixWas;
    juce::String ioText;
    juce::AudioBuffer<float> ioBuf;
    mx400::SurroundDepth depth;
    std::atomic<float>*duckOn = nullptr, *duckDepth = nullptr, *duckRate = nullptr, *duckSmooth = nullptr, *duckShape = nullptr, *sdOn = nullptr, *sdFront = nullptr, *sdRear = nullptr, *sdTone = nullptr, *sdWidth = nullptr;

    mutable juce::CriticalSection logLock;
    std::deque<std::string> log;

    mutable juce::CriticalSection capLock;
    std::vector<Capture> caps;
    mx400::SysexAssembler assembler;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Mx400Processor)
};
