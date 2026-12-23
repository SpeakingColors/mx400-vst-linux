#pragma once
// Direct I/O: the plugin opens the audio interface itself, sends its input to the MX400 and brings the return back.
// Your DAW and the plugin then use the interface side by side, which the driver has to allow (PipeWire, JACK, RME, Core Audio do).
#include <juce_audio_devices/juce_audio_devices.h>
#include "../core/Mx400Audio.h"

class DirectIo : private juce::AudioIODeviceCallback
{
public:
    static constexpr int kCh = 4;                                   // front pair, rear pair (surround)
    ~DirectIo() override { close(); }

    // One entry per stereo pair: "type|device|first channel", with a name for people. Asks every driver, so only on request.
    struct Entry { juce::String id, label; };
    std::vector<Entry> list (bool output)
    {
        std::vector<Entry> v;
        for (auto* t : types())
        {
            t->scanForDevices();
            for (auto& n : t->getDeviceNames (! output))
            {
                int ch = 2;
                if (std::unique_ptr<juce::AudioIODevice> d { output ? t->createDevice (n, {}) : t->createDevice ({}, n) }) ch = (output ? d->getOutputChannelNames() : d->getInputChannelNames()).size();
                for (int c = 0; c < juce::jmax (1, ch) && c < 64; c += 2)
                    v.push_back ({ t->getTypeName() + "|" + n + "|" + juce::String (c), (ch > 2 ? n + "  " + juce::String (c + 1) + "/" + juce::String (c + 2) : n) + (types().size() > 1 ? "  [" + t->getTypeName() + "]" : juce::String()) });
            }
        }
        return v;
    }
    static juce::String labelOf (const juce::String& id) { const auto p = juce::StringArray::fromTokens (id, "|", ""); return p.size() < 3 ? juce::String() : p[1] + "  " + juce::String (p[2].getIntValue() + 1) + "/" + juce::String (p[2].getIntValue() + 2); }

    // message thread. Returns an empty text when it runs.
    juce::String open (const juce::String& outId, const juce::String& inId, double hostRate, int hostBlock)
    {
        close();
        const auto o = juce::StringArray::fromTokens (outId, "|", ""), i = juce::StringArray::fromTokens (inId, "|", "");
        if (o.size() < 3 || i.size() < 3) return "Choose where to send and where it returns.";
        if (o[0] != i[0]) return "Send and return must use the same driver type.";
        for (auto* t : types())
        {
            if (t->getTypeName() != o[0]) continue;
            t->scanForDevices(); device.reset (t->createDevice (o[1], i[1]));
            if (device == nullptr) return "That device is not there.";
            juce::BigInteger ob, ib; const int oc = o[2].getIntValue(), ic = i[2].getIntValue();
            ob.setRange (oc, juce::jlimit (1, kCh, device->getOutputChannelNames().size() - oc), true); ib.setRange (ic, juce::jlimit (1, kCh, device->getInputChannelNames().size() - ic), true);
            double rate = device->getCurrentSampleRate(); const auto rates = device->getAvailableSampleRates();
            if (rates.contains (hostRate) && (rate <= 0 || o[0] == "ALSA")) rate = hostRate;       // never change the clock of a shared interface
            if (rate <= 0) rate = rates.isEmpty() ? 48000.0 : rates.getLast();
            const auto err = device->open (ib, ob, rate, device->getDefaultBufferSize());
            if (err.isNotEmpty() || ! device->isOpen()) { device.reset(); return err.isNotEmpty() ? err : juce::String ("The driver would not open it."); }
            prepareBridges (device->getCurrentSampleRate(), device->getCurrentBufferSizeSamples(), hostRate, hostBlock);
            returns = ib.countNumberOfSetBits(); active = true; failed = false;
            device->start (this);
            return {};
        }
        return "That driver is not on this computer.";
    }
    void close()
    {
        active = false;
        if (device) { device->stop(); device->close(); device.reset(); }
    }
    bool running() const { return active.load(); }
    bool lost() const { return failed.load(); }
    int  returnChannels() const { return returns.load(); }
    double deviceRate() const { return device ? device->getCurrentSampleRate() : 0; }

    // audio thread of the DAW: b holds kCh channels, the send going in and the return coming out
    void exchange (float* const* b, int n)
    {
        const juce::SpinLock::ScopedTryLockType l (lock);
        if (! active.load() || ! l.isLocked()) { for (int c = 0; c < kCh; ++c) juce::FloatVectorOperations::clear (b[c], n); return; }
        out.write (b, n); in.read (b, n);
    }

    // tests: a make-believe interface calls these
    void testStart (double devRate, int devBlock, double hostRate, int hostBlock) { prepareBridges (devRate, devBlock, hostRate, hostBlock); returns = 4; active = true; }
    void testCallback (const float* const* i, int ni, float* const* o, int no, int n) { audioDeviceIOCallbackWithContext (i, ni, o, no, n, {}); }
private:
    juce::OwnedArray<juce::AudioIODeviceType>& types()                // made on first use, message thread
    {
        if (allTypes.isEmpty())
        {
            auto& a = allTypes;
            auto add = [&a] (juce::AudioIODeviceType* x) { if (x != nullptr) a.add (x); };
           #if JUCE_WINDOWS
            add (juce::AudioIODeviceType::createAudioIODeviceType_WASAPI (juce::WASAPIDeviceMode::shared));
           #elif JUCE_MAC
            add (juce::AudioIODeviceType::createAudioIODeviceType_CoreAudio());
           #else
            add (juce::AudioIODeviceType::createAudioIODeviceType_JACK()); add (juce::AudioIODeviceType::createAudioIODeviceType_ALSA());
           #endif
        }
        return allTypes;
    }
    void prepareBridges (double devRate, int devBlock, double hostRate, int hostBlock)
    {
        const juce::SpinLock::ScopedLockType l (lock);
        out.prepare (hostRate, devRate, hostBlock, devBlock); in.prepare (devRate, hostRate, devBlock, hostBlock);
        scratch.setSize (kCh, juce::jmax (8192, devBlock)); 
    }
    void audioDeviceIOCallbackWithContext (const float* const* i, int ni, float* const* o, int no, int n, const juce::AudioIODeviceCallbackContext&) override
    {
        const float* r[kCh] { ni > 0 ? i[0] : nullptr, ni > 1 ? i[1] : ni > 0 ? i[0] : nullptr, ni > 2 ? i[2] : nullptr, ni > 3 ? i[3] : nullptr };
        for (int c = 0; c < no; ++c) if (o[c] != nullptr) juce::FloatVectorOperations::clear (o[c], n);
        if (! active.load()) return;
        for (int at = 0; at < n;)
        {
            const int m = juce::jmin (n - at, scratch.getNumSamples()); const float* q[kCh]; for (int c = 0; c < kCh; ++c) q[c] = r[c] ? r[c] + at : nullptr;
            in.write (q, m); out.read (scratch.getArrayOfWritePointers(), m);
            for (int c = 0; c < juce::jmin (no, kCh); ++c) if (o[c] != nullptr) juce::FloatVectorOperations::copy (o[c] + at, scratch.getReadPointer (c), m);
            at += m;
        }
    }
    void audioDeviceAboutToStart (juce::AudioIODevice*) override { failed = false; }
    void audioDeviceStopped() override {}
    void audioDeviceError (const juce::String&) override { failed = true; }

    juce::OwnedArray<juce::AudioIODeviceType> allTypes;
    std::unique_ptr<juce::AudioIODevice> device;
    mx400::ClockBridge<kCh> out, in;
    juce::AudioBuffer<float> scratch;
    juce::SpinLock lock;
    std::atomic<bool> active { false }, failed { false };
    std::atomic<int> returns { 0 };
};
