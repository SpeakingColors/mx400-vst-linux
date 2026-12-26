#include "PluginProcessor.h"
#include "PluginEditor.h"
#if JUCE_LINUX
#include "../Studio87Data.h"
#endif

using namespace mx400;

static juce::AudioProcessorValueTreeState::ParameterLayout makeLayout (Mx400Processor& proc)
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    int index = -1;
    for (const auto& p : mxp::table())
    {
        ++index;
        const juce::ParameterID pid { p.id, 1 };
        if (p.kind == mxp::Kind::Toggle)
            l.add (std::make_unique<juce::AudioParameterBool> (pid, p.name, false));
        else if (p.key == "bank")
            l.add (std::make_unique<juce::AudioParameterInt> (pid, p.name, 0, 1, 0));
        else if (p.key == "prog")
            l.add (std::make_unique<juce::AudioParameterInt> (pid, p.name, 1, 99, 1));
        else if (p.fine)
            l.add (std::make_unique<juce::AudioParameterFloat> (pid, p.name, juce::NormalisableRange<float> (0.0f, 127.0f), (float) p.def, juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([&proc, index] (float v, int) { return proc.textFor (index, v); })
                .withValueFromStringFunction ([&proc, index] (const juce::String& t) { return proc.knobFor (index, t, 0.0f); })));
        else
            l.add (std::make_unique<juce::AudioParameterInt> (pid, p.name, 0, 127, p.def));
    }
    // the audio part (new in 0.2): everything is off until you switch it on
    auto num = [&l] (const char* id, const char* name, float lo, float hi, float def, std::function<juce::String (float)> text) { l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (lo, hi), def, juce::AudioParameterFloatAttributes().withStringFromValueFunction ([text] (float v, int) { return text (v); }))); };
    auto pct = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
    auto db = [] (float v) { return v <= -59.9f ? juce::String ("Off") : juce::String (v, 1) + "dB"; };
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "duck_on", 1 }, "Ducker On", false));
    num ("duck_depth", "Ducker Depth", 0, 100, 80, pct);
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "duck_rate", 1 }, "Ducker Rate", juce::StringArray (kDuckRates, 5), 2));
    num ("duck_smooth", "Ducker Smooth", 0, 100, 5, pct);
    juce::StringArray shapes; for (int i = 0; i < Ducker::kShapes; ++i) shapes.add (scaredy::shapeName (i));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "duck_shape", 1 }, "Ducker Curve", shapes, 0));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "sd_on", 1 }, "Surround Depth On", false));
    num ("sd_front", "Front Level", -60, 6, 0, db); num ("sd_rear", "Rear Level", -60, 6, -6, db);
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sd_tone", 1 }, "Rear Tone", juce::NormalisableRange<float> (500.0f, 20000.0f, 0.0f, 0.3f), 3500.0f, juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v >= 19900 ? juce::String ("Open") : v < 1000 ? juce::String (juce::roundToInt (v)) + "Hz" : juce::String (v / 1000, 1) + "kHz"; })));
    num ("sd_width", "Rear Width", 0, 200, 140, pct);
    return l;
}

Mx400Processor::Mx400Processor()
    : juce::AudioProcessor (BusesProperties()
                                .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                                .withInput ("Rear return", juce::AudioChannelSet::stereo(), false)),
      juce::Thread ("MX400 sender"),
      apvts (*this, nullptr, "MX400", makeLayout (*this)),
      touched (mxp::table().size()),
      fromUnit (mxp::table().size()),
      movedAt (mxp::table().size())
{
    const auto& t = mxp::table();
    raw.resize (t.size());
    lastSeen.assign (t.size(), 0.0f);
    for (size_t i = 0; i < t.size(); ++i)
    {
        raw[i] = apvts.getRawParameterValue (t[i].id);
        touched[i].store (false);
        fromUnit[i].store (-1.0f); movedAt[i].store (0);
        lastSeen[i] = raw[i]->load();
        if (t[i].key == "bank") idxBank[t[i].program] = (int) i;
        if (t[i].key == "prog") idxProg[t[i].program] = (int) i;
    }
    duckOn = apvts.getRawParameterValue ("duck_on"); duckDepth = apvts.getRawParameterValue ("duck_depth"); duckRate = apvts.getRawParameterValue ("duck_rate"); duckSmooth = apvts.getRawParameterValue ("duck_smooth"); duckShape = apvts.getRawParameterValue ("duck_shape");
    sdOn = apvts.getRawParameterValue ("sd_on"); sdFront = apvts.getRawParameterValue ("sd_front"); sdRear = apvts.getRawParameterValue ("sd_rear"); sdTone = apvts.getRawParameterValue ("sd_tone"); sdWidth = apvts.getRawParameterValue ("sd_width");
    loadSetup();
    refreshAtomics();
    link.onParam = [this] (int unit, ParamId id, uint32_t v)
    {
        if (unit > 1) return;
        const auto now = juce::Time::getMillisecondCounter();
        for (size_t i = 0; i < movedAt.size(); ++i)                                     // a late report of a knob you are turning right now
            if (now - movedAt[i].load() < 500u) { const auto b = bound ((int) i); if (b.id == id.second && b.pos == id.first && b.unit == unit) return; }
        { const juce::ScopedLock sl (viewLock); view.params[unit][id] = v; }
        if (id.second == prm::EffectType) { rereadAt = juce::Time::getMillisecondCounterHiRes() + 300.0; rereadApply = true; }   // a new effect brings new settings
        else { applyPending = true; triggerAsyncUpdate(); }
    };
    link.onChanged = [this] { rereadAt = juce::Time::getMillisecondCounterHiRes() + 400.0; rereadApply = true; };
    startThread();
}

Mx400Processor::~Mx400Processor()
{
    stopTimer();
    stopThread (3000);
    cancelPendingUpdate();
    io.close();
    const juce::ScopedLock pl (portLock);
    if (midiIn) midiIn->stop();
    midiIn.reset();
    const juce::ScopedLock sl (outLock);
    midiOut.reset();
}

bool Mx400Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto o = l.getMainOutputChannelSet();
    return (o == juce::AudioChannelSet::stereo() || o == juce::AudioChannelSet::mono()) && o == l.getMainInputChannelSet()
        && (l.inputBuses.size() < 2 || l.inputBuses[1].isDisabled() || l.inputBuses[1] == juce::AudioChannelSet::stereo());
}

void Mx400Processor::prepareToPlay (double sampleRate, int block)
{
    if (std::abs (sampleRate - hostRate) > 0.5 || block != hostBlock) needIoOpen = true;
    hostRate = sampleRate > 0 ? sampleRate : 48000.0; hostBlock = juce::jmax (16, block);
    ducker.prepare (hostRate); depth.prepare (hostRate); ioBuf.setSize (DirectIo::kCh, hostBlock);
    pingState = 0; pingTone = pingSound (hostRate); pingHeard.assign ((size_t) hostRate, 0.0f);
    if (directMode()) triggerAsyncUpdate();
}

void Mx400Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c)
        buffer.clear (c, 0, buffer.getNumSamples());      // audio otherwise passes through untouched
    auto main = getBusBuffer (buffer, true, 0);
    const int n = buffer.getNumSamples(), chans = juce::jmin (2, main.getNumChannels());
    const float *rearL = nullptr, *rearR = nullptr;
    if (auto* rb = getBus (true, 1); rb != nullptr && rb->isEnabled()) { auto rear = getBusBuffer (buffer, true, 1); if (rear.getNumChannels() == 2) { rearL = rear.getReadPointer (0); rearR = rear.getReadPointer (1); } }
    auto finish = [&] (float* l, float* r, const float* bl, const float* br, int m, int at)
    {
        if (r != nullptr && bl != nullptr && *sdOn > 0.5f && config() == Config::Surround) depth.process (l, r, bl, br, m, *sdFront, *sdRear, *sdTone, *sdWidth * 0.01f);
        bool playing = false; double ppq = 0, bpm = 120;
        if (*duckOn > 0.5f) if (auto* ph = getPlayHead()) if (const auto pos = ph->getPosition()) { playing = pos->getIsPlaying() && pos->getPpqPosition().hasValue(); ppq = pos->getPpqPosition().orFallback (0.0); bpm = pos->getBpm().orFallback (120.0); }
        float* ch[] { l, r }; ducker.process (ch, r ? 2 : 1, m, *duckOn > 0.5f, playing, ppq + at * bpm / 60.0 / hostRate, bpm, (int) *duckShape, kDuckBeats[juce::jlimit (0, 4, (int) *duckRate)], *duckDepth * 0.01f, *duckSmooth * 0.01f);
    };
    if (chans > 0)
    {
        const bool direct = ioMode.load();
        for (int at = 0; at < n;)
        {
            const int m = direct ? juce::jmin (n - at, ioBuf.getNumSamples()) : n; if (m <= 0) break;
            float *l = main.getWritePointer (0) + at, *r = chans > 1 ? main.getWritePointer (1) + at : nullptr;
            const float *bl = rearL ? rearL + at : nullptr, *br = rearR ? rearR + at : nullptr;
            if (direct)
            {
                auto put = [&] (int c, const float* x) { if (x) ioBuf.copyFrom (c, 0, x, m); else ioBuf.clear (c, 0, m); };
                put (0, l); put (1, r ? r : l); put (2, bl); put (3, br);
                if (pingState.load() == 1) { pingPos = 0; pingState = 2; }
                const bool ping = pingState.load() == 2;
                if (ping) { ioBuf.clear(); for (int i = 0; i < m; ++i) if (pingPos + i < (int) pingTone.size()) for (int c = 0; c < 2; ++c) ioBuf.setSample (c, i, pingTone[(size_t) (pingPos + i)]); }
                io.exchange (ioBuf.getArrayOfWritePointers(), m);
                if (ping)
                {
                    for (int i = 0; i < m && pingPos < (int) pingHeard.size(); ++i, ++pingPos) pingHeard[(size_t) pingPos] = ioBuf.getSample (0, i) + ioBuf.getSample (1, i);
                    ioBuf.clear(); if (pingPos >= (int) pingHeard.size()) pingState = 3;
                }
                juce::FloatVectorOperations::copy (l, ioBuf.getReadPointer (0), m); if (r) juce::FloatVectorOperations::copy (r, ioBuf.getReadPointer (1), m);
                if (io.returnChannels() >= 4) { bl = ioBuf.getReadPointer (2); br = ioBuf.getReadPointer (3); } else { bl = br = nullptr; }
            }
            finish (l, r, bl, br, m, at); at += m;
        }
    }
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
    for (const char* own : { "chA", "chB", "route", "rate", "thru", "hints", "recallOnLoad" }) if (juce::String (k) == own) { saveSetup(); break; }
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
    for (int e = 1; e <= 4; ++e)
    {
        const auto& m = mapForProgram (e >= 3 ? 1 : 0); const auto& t = effectTypes (m.kind);
        const int i = typeIndexByName (m.kind, getStr (viewKey (m, e).toRawUTF8()).toStdString());
        fxType[(size_t) e - 1] = t[(size_t) juce::jmax (0, i)].id;
    }
}

// ---- real values --------------------------------------------------------------------------

bool Mx400Processor::effectExists (int e) const
{
    const auto c = config();
    if (c == Config::Surround) return e == 1;
    if (c == Config::Stereo && e > 2) return false;
    return (e - 1) % 2 == 0 || routingView (e >= 3 ? 1 : 0) != 5;
}

Mx400Processor::Bound Mx400Processor::bound (int i) const
{
    const auto& p = mxp::table()[(size_t) i]; Bound b;
    if (p.effect < 1 || ! effectExists (p.effect) || (! p.fine && p.key != "bypass")) return b;
    b.unit = p.effect >= 3 ? 1 : 0; b.pos = 2 + (p.effect - 1) % 2;
    b.id = paramIdFor (mapForProgram (b.unit).kind, effectTypeId (p.effect), p.key);
    b.scale = b.id != 0 ? scaleOf (b.id) : nullptr;
    if (b.scale == nullptr) b.id = 0;
    return b;
}

Context Mx400Processor::context (int e) const
{
    Context c; const int type = effectTypeId (e); const auto ids = effectParams (type); const auto fit = reverbFit (type);
    c.lo = fit.lo; c.hi = fit.hi; c.size = fit.size;
    for (size_t k = 0; k < ids.size() && k < 12; ++k)
    {
        const bool size = fit.sizeId != 0 && ids[k] == fit.sizeId, tempo = ids[k] == 1868 || ids[k] == 1875;
        if (! size && ! tempo) continue;
        const int pi = mxp::indexOf ("e" + std::to_string (e) + "_" + kKnobKeys[k]); const auto* s = scaleOf (ids[k]); const int step = stepOf (*s, raw[(size_t) pi]->load());
        if (size) c.size = numberAt (*s, step); else c.tempoMs = step;
    }
    return c;
}

juce::String Mx400Processor::textFor (int i, float knob) const
{
    if (raw.empty()) return juce::String (juce::roundToInt (knob));
    const auto b = bound (i); if (b.scale == nullptr) return juce::String (juce::roundToInt (knob));
    return juce::String::fromUTF8 (valueText (*b.scale, stepOf (*b.scale, knob), context (mxp::table()[(size_t) i].effect)).c_str());
}

float Mx400Processor::knobFor (int i, const juce::String& typed, float fallback) const
{
    if (raw.empty()) return typed.getFloatValue();
    const auto b = bound (i); if (b.scale == nullptr) return typed.containsAnyOf ("0123456789") ? juce::jlimit (0.0f, 127.0f, typed.getFloatValue()) : fallback;
    const int s = stepFromText (*b.scale, typed.toStdString(), context (mxp::table()[(size_t) i].effect));
    return s < 0 ? fallback : knobOf (*b.scale, s);
}

// Tap in time: from the second tap on the tempo follows. Without the two-way link the tap itself goes out as MIDI as well.
void Mx400Processor::tapTempo (int e)
{
    const double now = juce::Time::getMillisecondCounterHiRes(), gap = now - tapAt[e - 1]; tapAt[e - 1] = now;
    if (! linkUp.load()) tapCc = e;
    if (gap < 60.0 || gap > 3000.0) { tapGap[e - 1] = 0; return; }
    auto& g = tapGap[e - 1]; g = (g <= 0 || std::abs (gap - g) > g * 0.25) ? gap : g * 0.7 + gap * 0.3;
    const int pi = mxp::indexOf ("e" + std::to_string (e) + "_p1"); const auto b = bound (pi);
    if (b.id != 1868 && b.id != 1875) return;
    const float want = knobOf (*b.scale, juce::roundToInt (g)); auto* prm = apvts.getParameter (mxp::table()[(size_t) pi].id);
    if (! linkUp.load()) fromUnit[(size_t) pi].store (want);                           // the unit got the taps: do not also send a rough CC value
    prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 (want)); prm->endChangeGesture();
}

// ---- your setup: one small file with the ports, channels and wiring, so you only choose them once ----------
static const char* const kSetupKeys[] = { "outId", "outName", "inId", "inName", "chA", "chB", "route", "rate", "thru", "hints", "recallOnLoad", "ioDirect", "ioOut", "ioIn", "ioTrip", "winW" };
void Mx400Processor::saveSetup()
{
    juce::XmlElement x ("MX400SETUP");
    for (auto* k : kSetupKeys) if (apvts.state.hasProperty (k)) x.setAttribute (k, apvts.state.getProperty (k).toString());
    dataDir().createDirectory(); x.writeTo (setupFile());
}
void Mx400Processor::keepWidth (int w) { apvts.state.setProperty ("winW", w, nullptr); saveSetup(); }
void Mx400Processor::loadSetup()
{
    const auto x = juce::parseXML (setupFile()); if (x == nullptr || ! x->hasTagName ("MX400SETUP")) return;
    for (auto* k : kSetupKeys) if (x->hasAttribute (k)) apvts.state.setProperty (k, x->getStringAttribute (k), nullptr);
    if (getStr ("outId").isNotEmpty()) chooseOutput (getStr ("outId"), getStr ("outName"));
    if (getStr ("inId").isNotEmpty()) chooseInput (getStr ("inId"), getStr ("inName"));
    ioMode = getBool ("ioDirect", false); needIoOpen = ioMode.load();          // opened when the DAW starts the audio
}

// ---- finding the pair the MX400 is wired to -------------------------------------------------
// Same pair out and in first, then the rest of the same interface. Never speakers, headphones, screens or virtual devices.
std::vector<std::pair<juce::String, juce::String>> Mx400Processor::huntOrder (const std::vector<DirectIo::Entry>& outs, const std::vector<DirectIo::Entry>& ins)
{
    auto skip = [] (const juce::String& n) { for (auto* w : { "speaker", "phone", "hdmi", "display", "tv ", "virtual", "steam", "ultranova", "microphone", "webcam", "default", "monitor", "realtek" }) if (n.containsIgnoreCase (w)) return true; return false; };
    auto family = [] (const DirectIo::Entry& e) { const auto p = juce::StringArray::fromTokens (e.id, "|", ""); const auto n = p[1]; return p[0] + "|" + (n.contains ("(") && n.trim().endsWith (")") ? n.fromLastOccurrenceOf ("(", false, false) : n); };
    std::vector<std::pair<juce::String, juce::String>> same, rest;
    for (auto& o : outs) for (auto& i : ins) { if (skip (o.label) || skip (i.label) || family (o) != family (i)) continue; (o.label == i.label ? same : rest).push_back ({ o.id, i.id }); }
    same.insert (same.end(), rest.begin(), rest.end()); return same;
}
void Mx400Processor::findIo()
{
    if (finding()) { hunt.clear(); stopTimer(); apvts.state.setProperty ("ioOut", huntOut, nullptr); apvts.state.setProperty ("ioIn", huntIn, nullptr); openIo(); return; }
    if (! directMode() || pinging()) return;
    huntOut = getStr ("ioOut"); huntIn = getStr ("ioIn"); hunt = huntOrder (io.list (true), io.list (false)); huntAt = 0; huntStage = 0;
    if (hunt.empty()) { sayIo ("No interface with matching inputs and outputs was found."); return; }
    startTimer (100);
}
void Mx400Processor::timerCallback()
{
    const double ms = juce::Time::getMillisecondCounterHiRes();
    if (hunt.empty()) { stopTimer(); return; }
    if (huntStage == 0)
    {
        if (huntAt >= hunt.size()) { findIo(); sayIo ("Not found on any pair. Is the MX400 on, and are the pairs routed 1:1 in the mixer of your interface?"); return; }
        const auto& q = hunt[huntAt]; apvts.state.setProperty ("ioOut", q.first, nullptr); apvts.state.setProperty ("ioIn", q.second, nullptr);
        const auto err = testIoOpen ? juce::String (testIoOpen (q.first, q.second) ? "" : "no") : io.open (q.first, q.second, hostRate, hostBlock);
        if (err.isNotEmpty()) { ++huntAt; return; }
        huntUntil = ms + 1900.0; huntStage = 1;                          // the clock bridges need a moment to settle
        sayIo ("trying " + juce::String ((int) huntAt + 1) + " of " + juce::String ((int) hunt.size()) + ": " + DirectIo::labelOf (q.first));
    }
    else if (huntStage == 1 && ms >= huntUntil) { huntStage = 2; pingWait = true; }
}

// ---- Direct I/O (message thread) -----------------------------------------------------------

void Mx400Processor::setDirect (bool on)
{
    apvts.state.setProperty ("ioDirect", on, nullptr); ioMode = on; needIoOpen = on;
    if (on) openIo(); else { hunt.clear(); io.close(); setLatencySamples (0); sayIo ({}); }
    saveSetup();
}
void Mx400Processor::chooseIo (bool output, const juce::String& entry)
{
    apvts.state.setProperty (output ? "ioOut" : "ioIn", entry, nullptr); apvts.state.setProperty ("ioTrip", -1.0, nullptr);
    if (directMode()) openIo();
    saveSetup();
}
void Mx400Processor::openIo()
{
    needIoOpen = false;
    const auto err = io.open (getStr ("ioOut"), getStr ("ioIn"), hostRate, hostBlock);
    const double trip = (double) apvts.state.getProperty ("ioTrip", -1.0);
    if (err.isNotEmpty()) { setLatencySamples (0); sayIo (err); return; }
    setLatencySamples (trip > 0 ? juce::roundToInt (trip * hostRate) : 0);
    sayIo (trip > 0 ? "running, " + juce::String (trip * 1000.0, 1) + " ms, compensated" : juce::String ("running, press Ping latency"));
}
void Mx400Processor::pingIo()
{
    if (! directMode() || ! io.running()) { sayIo ("Switch on Direct I/O and choose both ends first."); return; }
    if (! pinging() && ! finding()) { pingWait = true; sayIo ("listening..."); }
}

// Sender thread. With the link up both effects go to dry for the ping, so the reverb does not blur it, and back after it.
void Mx400Processor::servicePing()
{
    const double ms = juce::Time::getMillisecondCounterHiRes();
    if (pingWait.load() && pingAt <= 0)
    {
        pingAt = ms + 50.0; pingMix.clear(); pingMixWas.clear();
        if (linkUp.load() && ! exclusive)
        {
            const juce::ScopedLock sl (viewLock);
            for (int u = 0; u < reach.load(); ++u) for (auto& q : view.params[u]) if (q.first.second == prm::Mix || q.first.second == 3141 || q.first.second == 3142) { pingMix.push_back ({ u, q.first }); pingMixWas.push_back (q.second); }
            for (auto& q : pingMix) link.setParam (q.first, q.second.first, q.second.second, 0);
            pingAt = ms + 1200.0;                      // old tails fade out first
        }
        return;
    }
    if (pingWait.load() && ms >= pingAt) { pingWait = false; pingAt = ms + 6000.0; pingState = 1; return; }
    if (pingAt > 0 && ! pingWait.load() && (pingState.load() == 3 || ms > pingAt))
    {
        const int at = pingState.load() == 3 ? findPing (pingHeard, pingTone) : -3;
        pingAt = 0; pingState = 0; for (size_t i = 0; i < pingMix.size(); ++i) link.setParam (pingMix[i].first, pingMix[i].second.first, pingMix[i].second.second, pingMixWas[i]);
        pingResult = at; triggerAsyncUpdate();
    }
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
    if (xml == nullptr && size > 8)                       // up to 0.1.2 a Dual Stereo project could hold a name with a space, which no XML reader accepts
        xml = juce::parseXML (juce::String::fromUTF8 ((const char*) data + 8, size - 8).replace ("view_Dual S_", "view_DualS_"));
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    suspendPolling = true;                    // values that come from the saved project are not user moves
    apvts.replaceState (juce::ValueTree::fromXml (*xml));
    refreshAtomics();
    const auto list = juce::StringArray::fromTokens (getStr ("touched"), ",", "");
    for (size_t i = 0; i < touched.size(); ++i)
        touched[i].store (list.contains (juce::String (mxp::table()[i].id)));
    restored = true; ++stateGen; applyPending = false; ioMode = getBool ("ioDirect", false); needIoOpen = true; triggerAsyncUpdate();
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
    for (size_t i = 0; i < raw.size(); ++i) lastSeen[i] = raw[i]->load();
}

// Sender thread. Connected both ways: the exact step goes to the unit. Otherwise the nearest MIDI value.
void Mx400Processor::enqueueParam (int i, float value)
{
    const auto& p = mxp::table()[(size_t) i];
    int ch = 0;
    const int cc = ccFor (i, ch), v = p.kind == mxp::Kind::Toggle ? (value > 0.5f ? 127 : 0) : juce::roundToInt (value);
    if (linkUp.load())
        if (const auto b = bound (i); b.id != 0 && b.unit < reach.load())
        {
            const auto step = (uint32_t) (p.kind == mxp::Kind::Toggle ? (value > 0.5f ? 1 : 0) : stepOf (*b.scale, value));
            { const juce::ScopedLock sl (viewLock); view.params[b.unit][{ b.pos, b.id }] = step; }
            link.setParam (b.unit, b.pos, b.id, step);
            if (cc >= 0 && routeMode.load() == Both) toHost (makeCC (ch, cc, v));
            return;
        }
    if (cc >= 0) queue.push (makeCC (ch, cc, v));
}

void Mx400Processor::sendProgramNow (int pr)
{
    if (pr == 1 && config() != Config::DualStereo) return;
    const int ch = (pr == 0 ? chA.load() : chB.load()) - 1, bank = lastSeen[(size_t) idxBank[pr]] > 0.5f ? 1 : 0, prog = juce::roundToInt (lastSeen[(size_t) idxProg[pr]]);
    if (canReach (pr) && ! exclusive)
    {
        link.load (unitFor (pr), bank, prog - 1, [this] (bool ok, const std::string& why)
        {
            if (! ok) say ("Program not loaded: " + juce::String (why), true);
            rereadAt = juce::Time::getMillisecondCounterHiRes() + 100.0; rereadApply = true;
        });
        if (routeMode.load() == Both) { toHost (makeBankSelect (ch, bank != 0)); toHost (makeProgramChange (ch, prog)); }
        return;
    }
    queue.push (makeBankSelect (ch, bank != 0));
    queue.push (makeProgramChange (ch, prog));
}

// Puts the whole sound of the project on the unit: routing and effects first, then every knob (they reset when an effect loads).
void Mx400Processor::recallToUnit()
{
    for (int u = 0; u < reach.load(); ++u)
    {
        if (config() != Config::Surround) link.setParam (u, 1, prm::Routing, routingValue (routingView (u)));
        for (int k = 0; k < 2; ++k) if (effectExists (u * 2 + k + 1) && config() != Config::Surround) link.setParam (u, 2 + k, prm::EffectType, (uint32_t) effectTypeId (u * 2 + k + 1));
    }
    pushKnobsAt = juce::Time::getMillisecondCounterHiRes() + 700.0; rereadAt = 0;
    say ("Sending the project's sound to the MX400...");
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

    auto sendAllNow = [this]
    {
        const auto& t = mxp::table();
        for (size_t i = 0; i < t.size(); ++i)
            if (t[i].kind != mxp::Kind::Program && touched[i].load()) enqueueParam ((int) i, lastSeen[i]);
        for (int pr = 0; pr < 2; ++pr)
            if (touched[(size_t) idxProg[pr]].load() || touched[(size_t) idxBank[pr]].load()) sendProgramNow (pr);
    };

    if (needResync.exchange (false))
    {
        snapshotValues();                              // loading a project is not a move
        const bool twoWay = testLink.load() || (routeMode.load() != HostOut && outOpen.load() && inOpen.load());
        if (recallOnLoad.load() && restored.load()) { if (twoWay || linkUp.load()) recallPending = true; else sendAllNow(); }         // unless total recall is switched on
    }
    if (needSendAll.exchange (false)) sendAllNow();
    if (needPrograms.exchange (false)) { sendProgramNow (0); sendProgramNow (1); }
    if (const int e = tapCc.exchange (0); e > 0) { int ch = 0; const int cc = ccFor (mxp::indexOf ("e" + std::to_string (e) + "_tempo"), ch); if (cc >= 0) queue.push (makeCC (ch, cc, 127)); }
    servicePing();

    bool progChanged[2] { false, false };
    const auto& t = mxp::table();
    for (size_t i = 0; i < raw.size(); ++i)
    {
        const float v = raw[i]->load();
        if (std::abs (v - lastSeen[i]) < 1.0e-4f) continue;
        lastSeen[i] = v;
        if (std::abs (fromUnit[i].exchange (-1.0f) - v) < 0.004f) continue;            // this came from the MX400: it already has it
        touched[i].store (true); movedAt[i].store (juce::Time::getMillisecondCounter());
        if (manual.load()) continue;                   // manual mode: only "Send all" sends
        if (t[i].kind == mxp::Kind::Program) progChanged[t[i].program] = true;
        else enqueueParam ((int) i, v);
    }
    for (int pr = 0; pr < 2; ++pr) if (progChanged[pr]) sendProgramNow (pr);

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
    ++sent; note ("to MX400   ", b);
}

void Mx400Processor::note (const char* way, const Bytes& b)
{
    const juce::ScopedLock sl (logLock); log.push_back (way + toHex (b, 40)); while (log.size() > 120) log.pop_front();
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
            if (! ok) return;
            probesLeft = 0;
            for (int u = 0; u < reach.load(); ++u) link.readState (u, {});                      // how it wants to be spoken to
            if (recallPending.exchange (false)) { recallToUnit(); wantNames = true; return; }
            const bool follow = wrapperType == wrapperType_Standalone || ! restored.load();     // a saved project keeps its own settings until you ask
            readCurrentPrograms (follow); wantNames = true;
            if (! follow) say ("Connected. The project's own settings are shown: Read loaded program follows the MX400 instead.");
        });
    }
    if (link.online() && ! exclusive && recallPending.exchange (false)) recallToUnit();
    if (pushKnobsAt > 0 && ms >= pushKnobsAt)
    {
        pushKnobsAt = 0; const auto& t = mxp::table();
        for (size_t i = 0; i < t.size(); ++i) if (bound ((int) i).id != 0) enqueueParam ((int) i, raw[i]->load());
        say ("The project's sound is on the MX400");
    }
    if (rereadAt > 0 && ms >= rereadAt && ! exclusive && pushKnobsAt <= 0) { rereadAt = 0; const bool a = rereadApply; rereadApply = false; if (link.online()) readCurrentPrograms (a); }

    if (wantNames && link.online() && ! exclusive && ! pingWait.load() && pingAt <= 0 && rereadAt <= 0 && pushKnobsAt <= 0) { wantNames = false; fetchNames (true); }          // the names of all programs, once

    const auto t = (uint64_t) ms;
    for (auto& b : in) { note ("from MX400 ", b); link.receive (b, t); }
    link.tick (t);
}

void Mx400Processor::readCurrentPrograms (bool apply)
{
    for (int u = 0; u < reach.load(); ++u)
    {
        link.readState (u, [this, u] (bool ok, const UnitState& st) { if (ok) { const juce::ScopedLock sl (viewLock); view.state[u] = st; } });
        link.readCurrent (u, [this, u, apply, gen = stateGen.load()] (bool ok, const ProgramData& p, const std::string& why)
        {
            if (! ok) { say ("Could not read the loaded program: " + juce::String (why), true); return; }
            { const juce::ScopedLock sl (viewLock); view.current[u] = cleanName (p.name); view.params[u] = p.params; }
            ++uiRev;
            if (apply && gen == stateGen.load()) { applyPending = true; triggerAsyncUpdate(); }
        });
    }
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

void Mx400Processor::fetchNames (bool quiet)
{
    post ([this, quiet]
    {
        if (quiet && (! link.online() || exclusive)) return;
        MX_NEEDS_LINK
        if (! quiet) say ("Reading the program names...");
        for (int u = 0; u < reach.load(); ++u)
            for (int b = 0; b < 2; ++b)
                link.readBankNames (u, b, [this, u, b, quiet] (bool ok, const std::vector<std::string>& n, const std::string& why)
                {
                    if (! ok) { if (quiet) return; say ("Could not read the names: " + juce::String (why), true); return; }
                    { const juce::ScopedLock sl (viewLock); view.names[u][b] = n; }
                    ++uiRev; if (quiet) return;
                    const juce::String who = reach.load() > 1 ? (u == 0 ? " (program A)" : " (program B)") : "";
                    say ((b == 0 ? "Factory names read" : "Factory and user names read") + who);
                });
    });
}

void Mx400Processor::setName (int which, int slot, const std::string& n)
{
    { const juce::ScopedLock sl (viewLock); auto& v = view.names[which][1]; if (v.size() == (size_t) kPrograms) v[(size_t) slot] = n; }
    const int other = 1 - which;                       // both halves may share one memory: look at the same slot from the other side
    if (other < reach.load()) link.readProgram (unitFor (other), kBankUser, slot, [this, other, slot] (bool ok, const ProgramData& p, const std::string&)
    { if (ok) { const juce::ScopedLock sl (viewLock); auto& v = view.names[other][1]; if (v.size() == (size_t) kPrograms) v[(size_t) slot] = cleanName (p.name); } ++uiRev; });
}

// Reads a user program and keeps it as a file before anything replaces it.
void Mx400Processor::keepCopyThen (int which, int slot, std::function<void (const ProgramData&)> then)
{
    setBusy (true); say ("Keeping a copy of the old program first...");
    link.readProgram (unitFor (which), kBankUser, slot, [this, slot, then] (bool ok, const ProgramData& old, const std::string& why)
    {
        if (ok)
        {
            auto dir = replacedDir(); dir.createDirectory();
            auto f = dir.getChildFile (juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S") + " User " + juce::String (slot + 1) + " " + juce::File::createLegalFileName (juce::String (cleanName (old.name))) + ".syx").getNonexistentSibling();
            const auto d = joinSyx (old.raw); bool read = false; ok = f.replaceWithData (d.data(), d.size()) && joinSyx (readSyxFile (f, read)) == d && read;
        }
        if (! ok) { setBusy (false); say ("Nothing changed: could not keep a copy of the old program. " + juce::String (why), true); return; }
        then (old);
    });
}

#define MX_NEEDS_BACKUP if (! hasBackup()) { say ("Make a backup first: it switches on store, rename, delete and import.", true); return; } if (which >= reach.load()) { say ("Program B needs the MX400 in Dual Stereo.", true); return; }
void Mx400Processor::storeProgram (int which, int program, const juce::String& name)
{
    post ([this, which, slot = program - 1, nm = cleanName (name.toStdString())]
    {
        MX_NEEDS_LINK MX_NEEDS_BACKUP
        keepCopyThen (which, slot, [this, which, slot, nm] (const ProgramData&)
        {
            link.store (unitFor (which), slot, nm, [this, which, slot] (bool done, const std::string& r)
            {
                setBusy (false);
                if (done) { setName (which, slot, r); say ("Stored in User " + juce::String (slot + 1) + " and checked"); }
                else say ("Not stored: " + juce::String (r), true);
            });
        });
    });
}

void Mx400Processor::renameProgram (int which, int program, const juce::String& name)
{
    post ([this, which, slot = program - 1, nm = cleanName (name.toStdString())]
    {
        MX_NEEDS_LINK MX_NEEDS_BACKUP
        link.rename (unitFor (which), slot, nm, [this, which, slot] (bool done, const std::string& r)
        {
            if (done) { setName (which, slot, r); say ("User " + juce::String (slot + 1) + " renamed and checked"); }
            else say ("Not renamed: " + juce::String (r), true);
        });
    });
}

void Mx400Processor::deleteProgram (int which, int program)
{
    post ([this, which, slot = program - 1]
    {
        MX_NEEDS_LINK MX_NEEDS_BACKUP
        keepCopyThen (which, slot, [this, which, slot] (const ProgramData& old)
        {
            link.writeProgram (unitFor (which), slot, emptied (old), [this, which, slot] (bool done, const std::string& r)
            {
                setBusy (false);
                if (done) { setName (which, slot, r); say ("User " + juce::String (slot + 1) + " emptied. Its copy is in the replaced programs folder."); }
                else say ("Not deleted: " + juce::String (r), true);
            });
        });
    });
}

void Mx400Processor::importProgram (int which, int program, const juce::File& f)
{
    bool ok = false; ProgramData p; int product = 0; const auto msgs = readSyxFile (f, ok);
    if (! ok || ! readProgramFile (msgs, p, product)) { say (f.getFileName() + " does not hold one MX400 program.", true); return; }
    post ([this, which, slot = program - 1, p, product]
    {
        MX_NEEDS_LINK MX_NEEDS_BACKUP
        if (link.found()[(size_t) unitFor (which)].product != product) { say ("That program was made in another configuration of the MX400 (stereo, dual stereo or surround).", true); return; }
        keepCopyThen (which, slot, [this, which, slot, p] (const ProgramData&)
        {
            link.writeProgram (unitFor (which), slot, p, [this, which, slot] (bool done, const std::string& r)
            {
                setBusy (false);
                if (done) { setName (which, slot, r); say ("\"" + juce::String (r) + "\" is in User " + juce::String (slot + 1) + " and checked"); }
                else say ("Not imported: " + juce::String (r), true);
            });
        });
    });
}

void Mx400Processor::exportProgram (int which, int bank, int program, const juce::File& f)
{
    post ([this, which, bank, slot = program - 1, f]
    {
        MX_NEEDS_LINK if (which >= reach.load()) { say ("Program B needs the MX400 in Dual Stereo.", true); return; }
        link.readProgram (unitFor (which), bank == 0 ? kBankFactory : kBankUser, slot, [this, f] (bool ok, const ProgramData& p, const std::string& why)
        {
            if (! ok) { say ("Could not read that program: " + juce::String (why), true); return; }
            const auto d = joinSyx (p.raw); bool read = false; ProgramData back; int product = 0;
            const bool good = f.replaceWithData (d.data(), d.size()) && readProgramFile (readSyxFile (f, read), back, product) && read && cleanName (back.name) == cleanName (p.name);
            say (good ? "Saved " + f.getFileName() : "Could not save " + f.getFileName(), ! good);
        });
    });
}

void Mx400Processor::copyProgram (int which, int fromBank, int from, int to)
{
    post ([this, which, fromBank, source = from - 1, slot = to - 1]
    {
        MX_NEEDS_LINK MX_NEEDS_BACKUP
        link.readProgram (unitFor (which), fromBank == 0 ? kBankFactory : kBankUser, source, [this, which, slot] (bool ok, const ProgramData& p, const std::string& why)
        {
            if (! ok) { say ("Nothing changed: could not read that program. " + juce::String (why), true); return; }
            keepCopyThen (which, slot, [this, which, slot, p] (const ProgramData&)
            {
                link.writeProgram (unitFor (which), slot, p, [this, which, slot] (bool done, const std::string& r)
                {
                    setBusy (false);
                    if (done) { setName (which, slot, r); say ("\"" + juce::String (r) + "\" is in User " + juce::String (slot + 1) + " and checked"); }
                    else say ("Not copied: " + juce::String (r), true);
                });
            });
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
                    { const juce::ScopedLock sl (viewLock); view.names[0][1].clear(); view.names[1][1].clear(); }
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
    post ([this, pr, routing] { if (! link.online() || exclusive) return; link.setParam (unitFor (pr), 1, prm::Routing, config() == Config::Surround ? (uint32_t) (1540 + routing) : routingValue (routing)); rereadAt = juce::Time::getMillisecondCounterHiRes() + 400.0; rereadApply = true; });
}

juce::String Mx400Processor::unitName (int which, int bank, int program) const
{
    const juce::ScopedLock sl (viewLock);
    const auto& n = view.names[which == 1 ? 1 : 0][bank ? 1 : 0];
    return program >= 1 && program <= (int) n.size() ? juce::String (n[(size_t) program - 1]) : juce::String();
}

// Message thread. What the unit holds goes onto the controls; nothing of it is sent back.
void Mx400Processor::handleAsyncUpdate()
{
    if (const int at = pingResult.exchange (-2); at != -2)
    {
        if (finding() && at <= 0) { huntStage = 0; ++huntAt; if (at == -3) { findIo(); sayIo ("The search needs the DAW to run audio."); } }
        else if (at > 0) { const bool found = finding(); hunt.clear(); apvts.state.setProperty ("ioTrip", at / hostRate, nullptr); setLatencySamples (at); saveSetup(); sayIo ((found ? "found: " + DirectIo::labelOf (getStr ("ioOut")) + ", " : juce::String ("measured ")) + juce::String (at * 1000.0 / hostRate, 1) + " ms, compensated"); }
        else sayIo (at == -3 ? "No answer: the DAW has to be running audio." : "Nothing came back. Check the cables and channels, and set Mix to 0 on the MX400 for the ping.");
    }
    if (needIoOpen.load() && directMode() && ! finding()) openIo();
    if (needIoOpen.load() && ! directMode()) { needIoOpen = false; io.close(); setLatencySamples (0); }
    if (! applyPending.exchange (false)) return;
    const auto v = unitView(); if (! v.online) return;
    apvts.state.setProperty ("config", v.product == 2 ? 1 : v.product == 4 ? 2 : 0, nullptr);
    auto value = [&v] (int u, int pos, int id, uint32_t& out) { auto it = v.params[u].find ({ pos, id }); if (it == v.params[u].end()) return false; out = it->second; return true; };
    uint32_t x = 0;
    for (int u = 0; u < juce::jmin (2, v.units); ++u)
        if (value (u, 1, prm::Routing, x)) { if (x == 1541 || x == 1542) apvts.state.setProperty ("routingS", (int) x - 1540, nullptr); if (const int r = routingFromValue (x)) apvts.state.setProperty (u == 0 ? "routingA" : "routingB", r, nullptr); }
    refreshAtomics();
    const int reachable = juce::jmin (2, v.units);
    for (int u = 0; u < reachable; ++u)
        for (int k = 0; k < 2; ++k)
        {
            const int e = u * 2 + k + 1; const auto& m = mapForProgram (u);
            if (value (u, 2 + k, prm::EffectType, x)) if (const int i = typeIndexById (m.kind, x); i >= 0) apvts.state.setProperty (viewKey (m, e), juce::String (effectTypes (m.kind)[(size_t) i].name), nullptr);
        }
    refreshAtomics();                                   // the knobs mean something else now: first the effects, then their values
    auto put = [this] (size_t i, float want) { fromUnit[i].store (want); auto* q = apvts.getParameter (mxp::table()[i].id); q->setValueNotifyingHost (q->convertTo0to1 (want)); };
    const auto& t = mxp::table(); const auto now = juce::Time::getMillisecondCounter();
    for (size_t i = 0; i < t.size(); ++i)
    {
        if (now - movedAt[i].load() < 500u) continue;    // you are turning it right now
        if (t[i].kind == mxp::Kind::Program)
        {
            const int u = t[i].program; if (u >= reachable || v.state[u].bank < 0 || v.state[u].bank > 1 || v.state[u].index < 0 || v.state[u].index >= kPrograms) continue;
            const float want = (float) (t[i].key == "bank" ? v.state[u].bank : v.state[u].index + 1); if (std::abs (raw[i]->load() - want) > 0.01f) put (i, want);
            continue;
        }
        const auto b = bound ((int) i); if (b.id == 0 || b.unit >= reachable || ! value (b.unit, b.pos, b.id, x)) continue;
        if (t[i].kind == mxp::Kind::Toggle) { const float want = x != 0 ? 1.0f : 0.0f; if (std::abs (raw[i]->load() - want) > 0.5f) put (i, want); }
        else if (stepOf (*b.scale, raw[i]->load()) != (int) x) put (i, knobOf (*b.scale, (int) x));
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
    chooseOutput (oi[o], on[o]); chooseInput (ii[i], in[i]); saveSetup();
    return true;
}

juce::String Mx400Processor::describe (const MidiMsg& m) const
{
    const int ch = (m.b[0] & 0x0F) + 1;
    if ((m.b[0] & 0xF0) == 0xC0) return "ch " + juce::String (ch) + "  program " + juce::String (m.b[1] + 1);
    if (m.b[1] == 32) return "ch " + juce::String (ch) + "  bank " + (m.b[2] ? "User" : "Factory");
    return "ch " + juce::String (ch) + "  CC " + juce::String (m.b[1]) + " = " + juce::String (m.b[2]);
}

void Mx400Processor::toHost (const MidiMsg& m)
{
    int s1, n1, s2, n2;
    fifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 > 0) { fifoBuf[(size_t) s1] = m; fifo.finishedWrite (1); }
    else if (n2 > 0) { fifoBuf[(size_t) s2] = m; fifo.finishedWrite (1); }
}

void Mx400Processor::emit (const MidiMsg& m)
{
    const int mode = routeMode.load();
    if (mode == Direct || mode == Both)
    {
        const juce::ScopedLock sl (outLock);
        if (midiOut) midiOut->sendMessageNow (juce::MidiMessage (m.b.data(), (int) m.n));
    }
    if (mode == HostOut || mode == Both) toHost (m);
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
   #if JUCE_LINUX
    if (const auto p = s87::productDir ("MX400"); ! p.empty()) return juce::File (juce::String (juce::CharPointer_UTF8 (p.u8string().c_str())));   // one folder for every DAW, also Flatpak ones
   #endif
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
