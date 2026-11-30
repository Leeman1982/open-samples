#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include "Defs.h"

namespace ns
{
// One mic channel of one hit (mono close mic, stereo overhead, or a stereo one-shot).
struct MicData
{
    juce::String mic;               // "KICK", "SNARE", ..., "OH" or "SELF"
    juce::AudioBuffer<float> audio; // native 48 kHz
};

struct Hit
{
    std::vector<MicData> mics;
    int length = 0;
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
    float gain = 1.0f;     // linear trim from library.json
    float tune = 0.0f;     // default tune offset in semitones
    std::vector<Layer> layers;
    std::atomic<bool> ready { false };

    struct FileRef { int layer, rr; juce::String mic, file; };
    std::vector<FileRef> files;
    std::vector<int> layerVel;
    std::vector<int> layerRRCount;
};

// Holds every embedded sample. The JSON is parsed immediately (so parameter
// lists can be built); audio is decoded on a background thread.
class SampleLibrary : private juce::Thread
{
public:
    SampleLibrary();
    ~SampleLibrary() override;

    void startLoading();
    void loadAllNow();                       // synchronous (tests / offline render)

    int getNumSources() const noexcept       { return (int) sources.size(); }
    const Source& getSource (int i) const    { return *sources[(size_t) i]; }
    int indexOf (const juce::String& id) const;

    float getProgress() const noexcept       { return progress.load(); }
    bool isFullyLoaded() const noexcept      { return loaded.load(); }
    juce::int64 getLoadedBytes() const noexcept { return loadedBytes.load(); }
    double getNativeRate() const noexcept    { return nativeRate; }

private:
    void run() override;
    void loadSource (Source&);

    std::vector<std::unique_ptr<Source>> sources;
    std::map<juce::String, std::pair<const char*, int>> resources;
    std::atomic<float> progress { 0.0f };
    std::atomic<bool> loaded { false };
    std::atomic<juce::int64> loadedBytes { 0 };
    double nativeRate = 48000.0;
    juce::FlacAudioFormat flac;
    juce::CriticalSection loadLock;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SampleLibrary)
};
} // namespace ns
