#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include "Defs.h"

namespace ns
{
// One mic channel / zone of one hit. Library sounds: a mono close mic, a stereo
// overhead pair or a stereo one-shot. SF2 sounds: one sample zone (own rate, tuning, pan, loop).
struct MicData
{
    juce::String mic;                                         // "KICK", ..., "OH" or "SELF" (= the pad's bus)
    std::shared_ptr<const juce::AudioBuffer<float>> audio;
    double sampleRate = 48000.0;
    float gain = 1.0f;
    float pan = 0.0f;
    bool hasPan = false;
    float tune = 0.0f;                                        // semitones
    int loopStart = -1, loopEnd = -1;                         // sample loop (SF2), in samples

    double pitchedRate() const noexcept { return sampleRate * std::pow (2.0, (double) tune / 12.0); }
};

struct Hit
{
    std::vector<MicData> mics;
    double lengthSec = 0.0;    // playback length at unity pitch
    bool looped = false;       // SF2 looped zone (length comes from the envelope)

    // SF2 volume envelope (seconds / dB). Drums ignore note-off, so release starts
    // once the decay has reached the sustain level.
    bool hasEnv = false;
    float envA = 0.0f, envH = 0.0f, envD = 0.0f, envSusDb = 0.0f, envR = 0.0f, envRelAt = 0.0f;

    float envelope (double t) const noexcept
    {
        if (t < envA) return (float) (t / juce::jmax (1.0e-4f, envA));
        t -= envA;
        if (t < envH) return 1.0f;
        t -= envH;
        const double decayDb = juce::jmax ((double) envSusDb, -96.0 * t / juce::jmax (1.0e-4, (double) envD));
        double db = decayDb;
        const double sinceRel = t + envA + envH - envRelAt;
        if (envRelAt < 1.0e8f && sinceRel > 0.0)
            db = juce::jmax (-100.0, (double) envSusDb - 96.0 * sinceRel / juce::jmax (1.0e-3, (double) envR));
        return db <= -96.0 ? 0.0f : (float) std::exp (db * 0.11512925464970228);   // 10^(db/20)
    }
};

struct Layer
{
    int velHi = 127;
    std::vector<Hit> rr;
};

struct Source
{
    juce::String id, name, family, kit, desc;
    bool multimic = false;
    float gain = 1.0f;          // linear trim
    float tune = 0.0f;          // default tune offset (semitones)
    int exclusiveClass = 0;     // SF2 choke group
    int index = -1;             // position in the library (-1 for SF2 sounds)
    int note = -1;              // SF2 note
    std::vector<Layer> layers;
    std::atomic<bool> ready { false };

    struct FileRef { int layer, rr; juce::String mic, file; };
    std::vector<FileRef> files;
    std::vector<int> layerVel;
    std::vector<int> layerRRCount;

    int totalHits() const
    {
        int n = 0;
        for (auto c : layerRRCount) n += c;
        return n;
    }
};

// Every embedded sound. The JSON is parsed immediately (parameter lists need it);
// audio is decoded on demand on a background thread, so RAM only holds sounds in use.
class SampleLibrary : private juce::Thread
{
public:
    SampleLibrary();
    ~SampleLibrary() override;

    void start();
    void want (int index) noexcept;              // lock-free, callable from the audio thread
    void loadAllNow();                           // synchronous (tests)
    void loadNow (int index);                    // synchronous single source (tests / previews)

    int getNumSources() const noexcept          { return (int) sources.size(); }
    const Source& getSource (int i) const       { return *sources[(size_t) i]; }
    int indexOf (const juce::String& id) const;
    juce::StringArray getKits() const;          // kit groups in library order

    int getPendingCount() const noexcept        { return pending.load(); }
    int getLoadedCount() const noexcept         { return loadedCount.load(); }
    juce::int64 getLoadedBytes() const noexcept { return loadedBytes.load(); }

private:
    void run() override;
    void loadSource (Source&);

    std::vector<std::unique_ptr<Source>> sources;
    std::unique_ptr<std::atomic<bool>[]> wanted;
    std::map<juce::String, std::pair<const char*, int>> resources;
    std::atomic<int> pending { 0 }, loadedCount { 0 };
    std::atomic<juce::int64> loadedBytes { 0 };
    double nativeRate = 48000.0;
    juce::FlacAudioFormat flac;
    juce::CriticalSection loadLock;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SampleLibrary)
};
} // namespace ns
