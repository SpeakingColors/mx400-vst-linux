#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace mx400;

static juce::AudioProcessorValueTreeState::ParameterLayout makeLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for (const auto& p : mxp::table())
    {
        const juce::ParameterID pid { p.id, 1 };
        if (p.kind == mxp::Kind::Toggle)
            l.add (std::make_unique<juce::AudioParameterBool> (pid, p.name, false));
        else if (p.key == "bank")
            l.add (std::make_unique<juce::AudioParameterInt> (pid, p.name, 0, 1, 0));
        else if (p.key == "prog")
            l.add (std::make_unique<juce::AudioParameterInt> (pid, p.name, 1, 99, 1));
        else
            l.add (std::make_unique<juce::AudioParameterInt> (pid, p.name, 0, 127, p.def));
    }
    return l;
}

Mx400Processor::Mx400Processor()
    : juce::AudioProcessor (BusesProperties()
                                .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      juce::Thread ("MX400 sender"),
      apvts (*this, nullptr, "MX400", makeLayout()),
      touched (mxp::table().size()),
      fromUnit (mxp::table().size())
{
    const auto& t = mxp::table();
    raw.resize (t.size());
    lastSeen.assign (t.size(), 0);
    for (size_t i = 0; i < t.size(); ++i)
    {
        raw[i] = apvts.getRawParameterValue (t[i].id);
        touched[i].store (false);
        fromUnit[i].store (-1);
        lastSeen[i] = (int) (raw[i]->load() + 0.5f);
        if (t[i].key == "bank") idxBank[t[i].program] = (int) i;
        if (t[i].key == "prog") idxProg[t[i].program] = (int) i;
    }
    refreshAtomics();
    link.onParam = [this] (int unit, ParamId id, uint32_t v)
    {
        { const juce::ScopedLock sl (viewLock); if (unit < 2) view.params[unit][id] = v; }
        if (id.second == prm::EffectType) { rereadAt = juce::Time::getMillisecondCounterHiRes() + 300.0; rereadApply = true; }   // a new effect brings new settings
        else if (id.second == prm::Bypass || id.second == prm::Routing) { applyPending = true; triggerAsyncUpdate(); }
    };
    link.onChanged = [this] { rereadAt = juce::Time::getMillisecondCounterHiRes() + 400.0; rereadApply = true; };
    startThread();
}

Mx400Processor::~Mx400Processor()
{
    stopThread (2000);
    cancelPendingUpdate();
    const juce::ScopedLock pl (portLock);
    if (midiIn) midiIn->stop();
    midiIn.reset();
    const juce::ScopedLock sl (outLock);
    midiOut.reset();
}

bool Mx400Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto o = l.getMainOutputChannelSet();
    return (o == juce::AudioChannelSet::stereo() || o == juce::AudioChannelSet::mono()) && o == l.getMainInputChannelSet();
}

void Mx400Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c)
        buffer.clear (c, 0, buffer.getNumSamples());      // audio otherwise passes through untouched
    if (! thru.load()) midi.clear();

    int s1, n1, s2, n2;
    fifo.prepareToRead (fifo.getNumReady(), s1, n1, s2, n2);
    for (int i = 0; i < n1; ++i) { const auto& m = fifoBuf[(size_t) (s1 + i)]; midi.addEvent (juce::MidiMessage (m.b.data(), (int) m.n), 0); }
    for (int i = 0; i < n2; ++i) { const auto& m = fifoBuf[(size_t) (s2 + i)]; midi.addEvent (juce::MidiMessage (m.b.data(), (int) m.n), 0); }
    fifo.finishedRead (n1 + n2);
}

juce::AudioProcessorEditor* Mx400Processor::createEditor() { return new Mx400Editor (*this); }

// ---- settings ----------------------------------------------------------------------------

int Mx400Processor::getInt (const char* k, int def) const { return (int) apvts.state.getProperty (k, def); }
bool Mx400Processor::getBool (const char* k, bool def) const { return (bool) apvts.state.getProperty (k, def); }
juce::String Mx400Processor::getStr (const char* k) const { return apvts.state.getProperty (k).toString(); }

void Mx400Processor::setSetting (const char* k, const juce::var& v)
{
    apvts.state.setProperty (k, v, nullptr);
    refreshAtomics();
}

void Mx400Processor::refreshAtomics()
{
    cfg = juce::jlimit (0, 2, getInt ("config", 1));
    routeViewA = juce::jlimit (1, 5, getInt ("routingA", 2));
    routeViewB = juce::jlimit (1, 5, getInt ("routingB", 2));
    chA = juce::jlimit (1, 16, getInt ("chA", 1));
    chB = juce::jlimit (1, 16, getInt ("chB", 2));
    routeMode = juce::jlimit (0, 2, getInt ("route", 0));
    rate = juce::jlimit (0, 2, getInt ("rate", 1));
    recallOnLoad = getBool ("recallOnLoad", false);
    manual = getBool ("manual", false);
    thru = getBool ("thru", true);
}

// ---- state --------------------------------------------------------------------------------

void Mx400Processor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::StringArray ids;
    for (size_t i = 0; i < touched.size(); ++i)
        if (touched[i].load()) ids.add (juce::String (mxp::table()[i].id));
    apvts.state.setProperty ("touched", ids.joinIntoString (","), nullptr);
    apvts.state.setProperty ("stateVersion", kStateVersion, nullptr);
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void Mx400Processor::setStateInformation (const void* data, int size)
{
    if (data == nullptr || size <= 0) return;
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    suspendPolling = true;                    // values that come from the saved project are not user moves
    apvts.replaceState (juce::ValueTree::fromXml (*xml));
    refreshAtomics();
    const auto list = juce::StringArray::fromTokens (getStr ("touched"), ",", "");
    for (size_t i = 0; i < touched.size(); ++i)
        touched[i].store (list.contains (juce::String (mxp::table()[i].id)));
    chooseOutput (getStr ("outId"), getStr ("outName"));
    chooseInput (getStr ("inId"), getStr ("inName"));
    needResync = true;
    suspendPolling = false;
}

void Mx400Processor::clearTouched() { for (auto& t : touched) t.store (false); }

// ---- sending ------------------------------------------------------------------------------

int Mx400Processor::ccFor (int pi, int& ch) const
{
    const auto& p = mxp::table()[(size_t) pi];
    const auto c = config();
    ch = chA.load() - 1;
    if (p.kind == mxp::Kind::Program) return -1;
    int program = p.program, effect = p.effect;
    if (effect > 0) program = effect >= 3 ? 1 : 0;
    if (program == 1)
    {
        if (c != Config::DualStereo) return -1;        // program B exists only in Dual Stereo
        ch = chB.load() - 1;
    }
    if (p.key == "globalBypass") return kProgramBypassCc;   // whole program, same CC in every map
    if (c == Config::Surround && effect > 1) return -1;
    if (c == Config::Stereo && effect > 2) return -1;

    const auto& m = mapFor (c, routingView (program));
    const int slot = (c == Config::Surround) ? 0 : (effect == 0 ? 0 : (effect - 1) % 2);
    std::string key = p.key;
    if (key == "type") key = "effectType";
    if (c == Config::Surround && key == "mix") key = "mixFront";
    const int ci = columnIndex (m, key);
    if (ci >= 0) { const int cc = m.columns[(size_t) ci].cc[slot]; return cc == kNone ? -1 : cc; }
    for (const auto& f : m.fixed)
        if (key == f.key) return f.cc[slot] == kNone ? -1 : f.cc[slot];
    return -1;
}

void Mx400Processor::snapshotValues()
{
    for (size_t i = 0; i < raw.size(); ++i) lastSeen[i] = (int) (raw[i]->load() + 0.5f);
}

void Mx400Processor::enqueueParam (int i, int value)
{
    const auto& p = mxp::table()[(size_t) i];
    int ch = 0;
    const int cc = ccFor (i, ch);
    if (cc < 0) return;
    queue.push (makeCC (ch, cc, p.kind == mxp::Kind::Toggle ? (value ? 127 : 0) : value));
}

void Mx400Processor::sendAllTouched() { needSendAll = true; }
void Mx400Processor::resendPrograms() { needPrograms = true; }

void Mx400Processor::run()
{
    int sincePortCheck = 0;
    while (! threadShouldExit())
    {
        serviceOnce();
        wait (2);
        if ((sincePortCheck += 2) >= 1000) { sincePortCheck = 0; checkPorts(); }
    }
}

void Mx400Processor::serviceOnce()
{
    if (suspendPolling.load()) return;
    const uint64_t now = (uint64_t) ((double) juce::Time::getHighResolutionTicks() * 1.0e6 / (double) juce::Time::getHighResolutionTicksPerSecond());
    queue.setProfile (rate == 0 ? rateFast() : rate == 2 ? rateSlow() : rateNormal());

    auto sendProgram = [this] (int pr)
    {
        if (pr == 1 && config() != Config::DualStereo) return;
        const int ch = (pr == 0 ? chA.load() : chB.load()) - 1;
        queue.push (makeBankSelect (ch, lastSeen[(size_t) idxBank[pr]] != 0));
        queue.push (makeProgramChange (ch, lastSeen[(size_t) idxProg[pr]]));
    };
    auto sendAllNow = [this, &sendProgram]
    {
        const auto& t = mxp::table();
        for (size_t i = 0; i < t.size(); ++i)
            if (t[i].kind != mxp::Kind::Program && touched[i].load()) enqueueParam ((int) i, lastSeen[i]);
        for (int pr = 0; pr < 2; ++pr)
            if (touched[(size_t) idxProg[pr]].load() || touched[(size_t) idxBank[pr]].load()) sendProgram (pr);
    };

    if (needResync.exchange (false))
    {
        snapshotValues();                              // loading a project is not a move
        if (recallOnLoad.load()) sendAllNow();         // unless total recall is switched on
    }
    if (needSendAll.exchange (false)) sendAllNow();
    if (needPrograms.exchange (false)) { sendProgram (0); sendProgram (1); }

    bool progChanged[2] { false, false };
    const auto& t = mxp::table();
    for (size_t i = 0; i < raw.size(); ++i)
    {
        const int v = (int) (raw[i]->load() + 0.5f);
        if (v == lastSeen[i]) continue;
        lastSeen[i] = v;
        if (fromUnit[i].exchange (-1) == v) continue;  // this came from the MX400: it already has it
        touched[i].store (true);
        if (manual.load()) continue;                   // manual mode: only "Send all" sends
        if (t[i].kind == mxp::Kind::Program) progChanged[t[i].program] = true;
        else enqueueParam ((int) i, v);
    }
    for (int pr = 0; pr < 2; ++pr) if (progChanged[pr]) sendProgram (pr);

    serviceLink();
    if (exclusive) return;                             // a backup or restore is running: controls wait
    MidiMsg m;
    while (queue.pop (now, m))
    {
        emit (m);
        if ((m.b[0] & 0xF0) == 0xC0 && linkUp.load()) { rereadAt = juce::Time::getMillisecondCounterHiRes() + 600.0; rereadApply = true; }
    }
}

// ---- the two-way link (sender thread) -----------------------------------------------------

void Mx400Processor::sendSysex (const Bytes& b)
{
    if (testOut) testOut (b);
    else { const juce::ScopedLock sl (outLock); if (midiOut) midiOut->sendMessageNow (juce::MidiMessage (b.data(), (int) b.size())); }
    ++sent;
    const juce::ScopedLock sl (logLock);
    log.push_back ("SysEx " + toHex (b, 12));
    while (log.size() > 40) log.pop_front();
}

void Mx400Processor::serviceLink()
{
    const double ms = juce::Time::getMillisecondCounterHiRes();
    const bool open = testLink.load() || (routeMode.load() != HostOut && outOpen.load() && inOpen.load());
    if (open != portsWereOpen)
    {
        portsWereOpen = open; link.reset(); linkUp = false; reach = 0; exclusive = false; rereadAt = 0;
        { const juce::ScopedLock sl (viewLock); view = {}; }
        probesLeft = open ? 3 : 0; nextProbe = ms; ++uiRev;
    }
    std::vector<std::function<void()>> todo; std::vector<Bytes> in;
    { const juce::ScopedLock sl (inLock); todo.swap (commands); in.swap (incoming); }
    if (! open) { if (! todo.empty()) say ("Choose the MX400's USB ports (out and in) in Settings first.", true); return; }
    for (auto& f : todo) f();

    if (probesLeft > 0 && ms >= nextProbe && ! link.online())
    {
        --probesLeft; nextProbe = ms + 2500.0;
        link.identify ([this] (bool ok, const std::string&)
        {
            const auto units = link.found();
            linkUp = ok; reach = juce::jmin (2, (int) units.size());
            {
                const juce::ScopedLock sl (viewLock);
                view.online = ok; view.units = (int) units.size(); view.product = ok ? units[0].product : 0; view.failed = ! ok;
                view.status = ok ? juce::String ("Connected") : juce::String ("No answer. Two-way needs the MX400's USB cable: it has no MIDI OUT socket.");
            }
            ++uiRev;
            if (ok) { probesLeft = 0; readCurrentPrograms (wrapperType == wrapperType_Standalone); }
        });
    }
    if (rereadAt > 0 && ms >= rereadAt && ! exclusive) { rereadAt = 0; const bool a = rereadApply; rereadApply = false; if (link.online()) readCurrentPrograms (a); }

    const auto t = (uint64_t) ms;
    for (auto& b : in) link.receive (b, t);
    link.tick (t);
}

void Mx400Processor::readCurrentPrograms (bool apply)
{
    for (int u = 0; u < reach.load(); ++u)
        link.readCurrent (u, [this, u, apply] (bool ok, const ProgramData& p, const std::string& why)
        {
            if (! ok) { say ("Could not read the loaded program: " + juce::String (why), true); return; }
            { const juce::ScopedLock sl (viewLock); view.current[u] = cleanName (p.name); view.params[u] = p.params; }
            ++uiRev;
            if (apply) { applyPending = true; triggerAsyncUpdate(); }
        });
}

void Mx400Processor::runBackup (std::function<void (bool)> then)
{
    setBusy (true); say ("Backup: asking the MX400 for everything it holds...");
    link.backup (0, [this] (int n) { if (n % 10 == 0) say ("Backup: " + juce::String (n) + " messages received"); },
        [this, then] (bool ok, const std::vector<Bytes>& msgs, const std::string& why)
        {
            juce::File f;
            if (ok)
            {
                backupDir().createDirectory();
                f = backupDir().getChildFile ("MX400-backup-" + juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S") + ".syx").getNonexistentSibling();
                const auto all = joinSyx (msgs); bool read = false;
                ok = f.replaceWithData (all.data(), all.size());
                const auto back = readSyxFile (f, read);                      // only called saved once it opens again
                ok = ok && read && joinSyx (back) == all && checkBackup (back).ok;
                if (! ok) f.deleteFile();
            }
            setBusy (false);
            if (ok) say ("Backup saved: " + f.getFileName() + " (" + juce::String (checkBackup (msgs).programs) + " programs)");
            else say ("Backup not made: " + juce::String (why.empty() ? "the file could not be written" : why.c_str()), true);
            if (then) then (ok);
        });
}

void Mx400Processor::connectUnit() { post ([this] { link.reset(); linkUp = false; reach = 0; probesLeft = 1; nextProbe = 0; say ("Looking for the MX400..."); }); }
#define MX_NEEDS_LINK if (! link.online()) { say ("Not connected to the MX400.", true); return; } if (exclusive) { say ("Wait: a backup or restore is running.", true); return; }
void Mx400Processor::readUnit() { post ([this] { MX_NEEDS_LINK readCurrentPrograms (true); say ("Reading the loaded program..."); }); }
void Mx400Processor::backupUnit() { post ([this] { MX_NEEDS_LINK runBackup ({}); }); }

void Mx400Processor::fetchNames()
{
    post ([this]
    {
        MX_NEEDS_LINK
        say ("Reading the program names...");
        for (int b = 0; b < 2; ++b)
            link.readBankNames (0, b, [this, b] (bool ok, const std::vector<std::string>& n, const std::string& why)
            {
                if (! ok) { say ("Could not read the names: " + juce::String (why), true); return; }
                { const juce::ScopedLock sl (viewLock); view.names[b] = n; }
                say (b == 0 ? "Factory names read" : "Factory and user names read");
            });
    });
}

void Mx400Processor::storeProgram (int program, const juce::String& name)
{
    post ([this, slot = program - 1, nm = cleanName (name.toStdString())]
    {
        MX_NEEDS_LINK
        if (! hasBackup()) { say ("Make a backup first, then storing is switched on.", true); return; }
        setBusy (true); say ("Storing: keeping a copy of the old program first...");
        link.readProgram (0, kBankUser, slot, [this, slot, nm] (bool ok, const ProgramData& old, const std::string& why)
        {
            if (ok)
            {
                auto dir = dataDir().getChildFile ("replaced programs"); dir.createDirectory();
                auto f = dir.getChildFile (juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S") + " User " + juce::String (slot + 1) + " " + juce::File::createLegalFileName (juce::String (cleanName (old.name))) + ".syx").getNonexistentSibling();
                const auto d = joinSyx (old.raw); ok = f.replaceWithData (d.data(), d.size());
            }
            if (! ok) { setBusy (false); say ("Not stored: could not keep a copy of the old program. " + juce::String (why), true); return; }
            link.store (0, slot, nm, [this, slot] (bool done, const std::string& r)
            {
                setBusy (false);
                if (done) { { const juce::ScopedLock sl (viewLock); if (view.names[1].size() == (size_t) kPrograms) view.names[1][(size_t) slot] = r; } say ("Stored in User " + juce::String (slot + 1) + " and checked"); }
                else say ("Not stored: " + juce::String (r), true);
            });
        });
    });
}

void Mx400Processor::renameProgram (int program, const juce::String& name)
{
    post ([this, slot = program - 1, nm = cleanName (name.toStdString())]
    {
        MX_NEEDS_LINK
        if (! hasBackup()) { say ("Make a backup first, then renaming is switched on.", true); return; }
        link.rename (0, slot, nm, [this, slot] (bool done, const std::string& r)
        {
            if (done) { { const juce::ScopedLock sl (viewLock); if (view.names[1].size() == (size_t) kPrograms) view.names[1][(size_t) slot] = r; } say ("User " + juce::String (slot + 1) + " renamed and checked"); }
            else say ("Not renamed: " + juce::String (r), true);
        });
    });
}

void Mx400Processor::restoreUnit (const juce::File& f)
{
    bool ok = false; auto msgs = readSyxFile (f, ok); const auto c = checkBackup (msgs);
    if (! ok || ! c.ok) { say (f.getFileName() + " is not a usable MX400 backup: " + juce::String (ok ? c.why : std::string ("no SysEx in it")), true); return; }
    post ([this, msgs, file = f.getFileName()]
    {
        MX_NEEDS_LINK
        runBackup ([this, msgs, file] (bool saved)
        {
            if (! saved) { say ("Not restored: the safety backup of the current contents failed, so nothing was changed.", true); return; }
            setBusy (true);
            link.restore (msgs, [this] (int i, int n) { if (i % 10 == 0 || i == n) say ("Restoring: " + juce::String (i) + " of " + juce::String (n) + ". Do not switch the MX400 off."); },
                [this, file] (bool done, const std::string& why)
                {
                    setBusy (false);
                    { const juce::ScopedLock sl (viewLock); view.names[1].clear(); }
                    say (done ? "Restored " + file : "Restore stopped: " + juce::String (why) + ". Your safety backup is in the backups folder.", ! done);
                    rereadAt = juce::Time::getMillisecondCounterHiRes() + 1000.0; rereadApply = true;
                });
        });
    });
}

void Mx400Processor::setUnitEffect (int e, int typeId)
{
    const int pr = e >= 3 ? 1 : 0; if (! canReach (pr) || manual.load()) return;
    post ([this, pr, e, typeId] { if (! link.online() || exclusive) return; link.setParam (unitFor (pr), 2 + (e - 1) % 2, prm::EffectType, (uint32_t) typeId); rereadAt = juce::Time::getMillisecondCounterHiRes() + 400.0; rereadApply = true; });
}

void Mx400Processor::setUnitRouting (int pr, int routing)
{
    if (! canReach (pr) || manual.load()) return;
    post ([this, pr, routing] { if (! link.online() || exclusive) return; link.setParam (unitFor (pr), 1, prm::Routing, routingValue (routing)); rereadAt = juce::Time::getMillisecondCounterHiRes() + 400.0; rereadApply = true; });
}

juce::String Mx400Processor::unitName (int bank, int program) const
{
    const juce::ScopedLock sl (viewLock);
    const auto& n = view.names[bank ? 1 : 0];
    return program >= 1 && program <= (int) n.size() ? juce::String (n[(size_t) program - 1]) : juce::String();
}

// Message thread. What the unit holds goes onto the controls; nothing of it is sent back.
void Mx400Processor::handleAsyncUpdate()
{
    if (! applyPending.exchange (false)) return;
    const auto v = unitView(); if (! v.online) return;
    apvts.state.setProperty ("config", v.product == 2 ? 1 : v.product == 4 ? 2 : 0, nullptr);
    auto value = [&v] (int u, int pos, int id, uint32_t& out) { auto it = v.params[u].find ({ pos, id }); if (it == v.params[u].end()) return false; out = it->second; return true; };
    uint32_t x = 0;
    for (int u = 0; u < juce::jmin (2, v.units); ++u)
        if (value (u, 1, prm::Routing, x)) if (const int r = routingFromValue (x)) apvts.state.setProperty (u == 0 ? "routingA" : "routingB", r, nullptr);
    refreshAtomics();
    for (int u = 0; u < juce::jmin (2, v.units); ++u)
        for (int k = 0; k < 2; ++k)
        {
            const int e = u * 2 + k + 1; const auto& m = mapForProgram (u);
            if (value (u, 2 + k, prm::EffectType, x)) if (const int i = typeIndexById (m.kind, x); i >= 0) apvts.state.setProperty (viewKey (m, e), juce::String (effectTypes (m.kind)[(size_t) i].name), nullptr);
            if (value (u, 2 + k, prm::Bypass, x))
            {
                const int pi = mxp::indexOf ("e" + std::to_string (e) + "_bypass"), want = x != 0 ? 1 : 0;
                if ((int) (raw[(size_t) pi]->load() + 0.5f) != want) { fromUnit[(size_t) pi].store (want); apvts.getParameter (mxp::table()[(size_t) pi].id)->setValueNotifyingHost ((float) want); }
            }
        }
    ++uiRev;
}

bool Mx400Processor::pickPortsByName()
{
    if (getStr ("outId").isNotEmpty() || getStr ("inId").isNotEmpty()) return false;
    auto mine = [] (const juce::String& n) { return n.containsIgnoreCase ("mx400") || n.containsIgnoreCase ("lexicon"); };
    const auto on = outputNames(), oi = outputIds(), in = inputNames(), ii = inputIds();
    int o = -1, i = -1;
    for (int k = 0; k < on.size(); ++k) if (mine (on[k])) { o = k; break; }
    for (int k = 0; k < in.size(); ++k) if (mine (in[k])) { i = k; break; }
    if (o < 0 || i < 0) return false;
    chooseOutput (oi[o], on[o]); chooseInput (ii[i], in[i]);
    return true;
}

juce::String Mx400Processor::describe (const MidiMsg& m) const
{
    const int ch = (m.b[0] & 0x0F) + 1;
    if ((m.b[0] & 0xF0) == 0xC0) return "ch " + juce::String (ch) + "  program " + juce::String (m.b[1] + 1);
    if (m.b[1] == 32) return "ch " + juce::String (ch) + "  bank " + (m.b[2] ? "User" : "Factory");
    return "ch " + juce::String (ch) + "  CC " + juce::String (m.b[1]) + " = " + juce::String (m.b[2]);
}

void Mx400Processor::emit (const MidiMsg& m)
{
    const int mode = routeMode.load();
    if (mode == Direct || mode == Both)
    {
        const juce::ScopedLock sl (outLock);
        if (midiOut) midiOut->sendMessageNow (juce::MidiMessage (m.b.data(), (int) m.n));
    }
    if (mode == HostOut || mode == Both)
    {
        int s1, n1, s2, n2;
        fifo.prepareToWrite (1, s1, n1, s2, n2);
        if (n1 > 0) { fifoBuf[(size_t) s1] = m; fifo.finishedWrite (1); }
        else if (n2 > 0) { fifoBuf[(size_t) s2] = m; fifo.finishedWrite (1); }
    }
    ++sent;
    const juce::ScopedLock sl (logLock);
    log.push_back (describe (m).toStdString());
    while (log.size() > 40) log.pop_front();
}

std::vector<std::string> Mx400Processor::lastSent() const
{
    const juce::ScopedLock sl (logLock);
    return { log.begin(), log.end() };
}

// ---- MIDI ports ---------------------------------------------------------------------------

juce::StringArray Mx400Processor::outputNames() const { juce::StringArray a; for (auto& d : juce::MidiOutput::getAvailableDevices()) a.add (d.name); return a; }
juce::StringArray Mx400Processor::outputIds() const   { juce::StringArray a; for (auto& d : juce::MidiOutput::getAvailableDevices()) a.add (d.identifier); return a; }
juce::StringArray Mx400Processor::inputNames() const  { juce::StringArray a; for (auto& d : juce::MidiInput::getAvailableDevices()) a.add (d.name); return a; }
juce::StringArray Mx400Processor::inputIds() const    { juce::StringArray a; for (auto& d : juce::MidiInput::getAvailableDevices()) a.add (d.identifier); return a; }

void Mx400Processor::chooseOutput (const juce::String& id, const juce::String& name)
{
    apvts.state.setProperty ("outId", id, nullptr);
    apvts.state.setProperty ("outName", name, nullptr);
    std::unique_ptr<juce::MidiOutput> opened;
    if (id.isNotEmpty()) opened = juce::MidiOutput::openDevice (id);
    const juce::ScopedLock pl (portLock);
    wantOutId = id; wantOutName = name;                  // kept even if the device is absent: it is reopened when it returns
    const juce::ScopedLock sl (outLock);
    midiOut = std::move (opened);
    outOpen = (midiOut != nullptr);
}

void Mx400Processor::chooseInput (const juce::String& id, const juce::String& name)
{
    apvts.state.setProperty ("inId", id, nullptr);
    apvts.state.setProperty ("inName", name, nullptr);
    const juce::ScopedLock pl (portLock);
    wantInId = id; wantInName = name;
    if (midiIn) { midiIn->stop(); midiIn.reset(); }
    inOpen = false;
    if (id.isEmpty()) return;
    midiIn = juce::MidiInput::openDevice (id, this);
    if (midiIn) { midiIn->start(); inOpen = true; }
}

// Runs about once a second on the sender thread. Unplugged ports are closed (so the UI shows
// them closed); a chosen port that is present again is reopened. Nothing is sent on reopen.
void Mx400Processor::checkPorts()
{
    const auto outs = juce::MidiOutput::getAvailableDevices();
    const auto ins = juce::MidiInput::getAvailableDevices();
    std::vector<std::string> oi, on, ii, in;
    for (auto& d : outs) { oi.push_back (d.identifier.toStdString()); on.push_back (d.name.toStdString()); }
    for (auto& d : ins)  { ii.push_back (d.identifier.toStdString()); in.push_back (d.name.toStdString()); }

    const juce::ScopedLock pl (portLock);
    {
        const int k = findPort (oi, on, wantOutId.toStdString(), wantOutName.toStdString());
        switch (portAction (wantOutId.isNotEmpty(), outOpen.load(), k >= 0))
        {
            case PortAction::Close: { const juce::ScopedLock sl (outLock); midiOut.reset(); outOpen = false; } break;
            case PortAction::Open:
            {
                auto opened = juce::MidiOutput::openDevice (outs[k].identifier);
                const juce::ScopedLock sl (outLock);
                midiOut = std::move (opened);
                outOpen = (midiOut != nullptr);
            } break;
            case PortAction::None: break;
        }
    }
    {
        const int k = findPort (ii, in, wantInId.toStdString(), wantInName.toStdString());
        switch (portAction (wantInId.isNotEmpty(), inOpen.load(), k >= 0))
        {
            case PortAction::Close: if (midiIn) { midiIn->stop(); midiIn.reset(); } inOpen = false; break;
            case PortAction::Open:
                midiIn = juce::MidiInput::openDevice (ins[k].identifier, this);
                if (midiIn) { midiIn->start(); inOpen = true; }
                break;
            case PortAction::None: break;
        }
    }
}

// ---- SysEx capture ------------------------------------------------------------------------

void Mx400Processor::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    if (! m.isSysEx()) return;
    std::vector<Bytes> out;
    const juce::ScopedLock sl (capLock);
    assembler.feed (m.getRawData(), (size_t) m.getRawDataSize(), out);
    { const juce::ScopedLock il (inLock); incoming.insert (incoming.end(), out.begin(), out.end()); }
    for (auto& b : out)
    {
        if (caps.size() >= 200) caps.erase (caps.begin());
        caps.push_back ({ juce::Time::getCurrentTime(), std::move (b) });
    }
}

std::vector<Mx400Processor::Capture> Mx400Processor::captures() const { const juce::ScopedLock sl (capLock); return caps; }
void Mx400Processor::clearCaptures() { const juce::ScopedLock sl (capLock); caps.clear(); assembler.reset(); }

juce::File Mx400Processor::dataDir()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Studio 87").getChildFile ("MX400");
}

juce::File Mx400Processor::saveCapture (int index)
{
    Capture c;
    { const juce::ScopedLock sl (capLock); if (index < 0 || index >= (int) caps.size()) return {}; c = caps[(size_t) index]; }
    auto dir = dataDir().getChildFile ("captures");
    if (! dir.createDirectory().wasOk()) return {};
    auto f = dir.getChildFile ("mx400-" + c.when.formatted ("%Y%m%d-%H%M%S") + "-" + juce::String (index + 1) + ".syx");
    return f.replaceWithData (c.data.data(), c.data.size()) ? f : juce::File();
}

int Mx400Processor::saveAllCaptures()
{
    int n = 0;
    const int total = (int) captures().size();
    for (int i = 0; i < total; ++i) if (saveCapture (i).exists()) ++n;
    return n;
}

std::vector<Bytes> Mx400Processor::readSyxFile (const juce::File& f, bool& ok)
{
    juce::MemoryBlock mb;
    ok = f.existsAsFile() && f.getSize() < 64 * 1024 * 1024 && f.loadFileAsData (mb);
    if (! ok) return {};
    auto parts = splitSyx (Bytes ((const uint8_t*) mb.getData(), (const uint8_t*) mb.getData() + mb.getSize()));
    ok = ! parts.empty();
    return parts;
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Mx400Processor(); }
