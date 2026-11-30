#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "SampleLibrary.h"
#include "Sf2.h"

namespace ns
{
// Which library sources each pad may load (filtered by family). The last choice of
// every pad's SOUND list is "SF2 KIT" (the loaded SoundFont's sound for that pad).
struct KitModel
{
    std::array<std::vector<int>, numSlots> candidates;   // library indices per slot
    std::array<int, numSlots> defaultChoice {};

    void build (const SampleLibrary& lib);
    int sf2Choice (int slot) const noexcept { return (int) candidates[(size_t) slot].size(); }
    bool isSf2 (int slot, int choice) const noexcept { return choice >= sf2Choice (slot); }
    int sourceFor (int slot, int choice) const
    {
        const auto& c = candidates[(size_t) slot];
        return (c.empty() || choice >= (int) c.size()) ? -1 : c[(size_t) juce::jmax (0, choice)];
    }
    int choiceFor (int slot, int sourceIndex) const;
};

class DrumEngine
{
public:
    static constexpr int maxVoices = 128;
    static constexpr int maxVoicesPerSlot = 6;
    static constexpr int numAuxOuts = 8;

    DrumEngine (SampleLibrary&, const KitModel&, juce::AudioProcessorValueTreeState&);

    void prepare (double sampleRate, int maxBlockSize);
    void reset();

    // Audio thread.
    void setSf2Kit (const std::shared_ptr<const Sf2Kit>& newKit) { sf2 = newKit; }
    void trigger (int slot, int velocity, int sampleOffset);       // a pad
    void triggerSf2Note (int note, int velocity, int sampleOffset); // SF2 THRU for notes without a pad
    void render (juce::AudioBuffer<float>& main, std::array<juce::AudioBuffer<float>*, numAuxOuts>& aux, int numSamples);

    float getBusMeter (int bus) const noexcept    { return busMeters[(size_t) bus].load(); }
    float getMainMeter() const noexcept           { return mainMeter.load(); }
    int getActiveVoices() const noexcept          { return activeVoices.load(); }

private:
    struct Voice
    {
        bool active = false;
        int slot = -1;                 // -1 = SF2 THRU voice
        int bus = 0;
        const Source* src = nullptr;
        const Hit* hit = nullptr;
        std::shared_ptr<const Sf2Kit> kitRef;   // keeps SF2 data alive while playing
        double pos = 0.0;              // seconds of source time
        double elapsed = 0.0;          // seconds of output time (SF2 envelopes)
        double rate = 0.0;             // source seconds per output sample (pitch / host rate)
        int delay = 0;                 // samples before it starts
        float gain = 1.0f, pan = 0.0f;
        float lpCoef = 1.0f;
        float lpState[32] {};
        double fadeStart = 1.0e12, fadeLen = 1.0;   // seconds
        float choke = 1.0f, chokeStep = 0.0f;
        juce::uint32 order = 0;
    };

    struct Setup
    {
        float levelDb = 0.0f, pan = 0.0f, tune = 0.0f, decay = 1.0f, velSens = 0.75f, vary = 0.3f;
    };

    Voice& allocate (int slot);
    void launch (Voice&, const Source&, std::shared_ptr<const Sf2Kit> kit, int slot, int bus,
                 const Setup&, int velocity, int offset);
    void renderVoice (Voice&, int numSamples);
    void chokeSlot (int slot, float ms);
    float p (std::atomic<float>* a) const noexcept { return a->load (std::memory_order_relaxed); }

    SampleLibrary& library;
    const KitModel& kit;
    juce::AudioProcessorValueTreeState& state;
    std::shared_ptr<const Sf2Kit> sf2;

    std::array<Voice, maxVoices> voices;
    juce::uint32 voiceCounter = 0;
    std::vector<int> rrCounters;
    std::array<int, 128> sf2RR {};
    juce::Random random;
    double sampleRate = 44100.0;

    juce::AudioBuffer<float> busBuffers;   // numBuses * 2 channels
    juce::AudioBuffer<float> roomIn;

    struct SlotParams { std::atomic<float>* src; std::atomic<float>* lvl; std::atomic<float>* pan; std::atomic<float>* tune;
                        std::atomic<float>* dcy; std::atomic<float>* vel; std::atomic<float>* vary; };
    struct BusParams  { std::atomic<float>* lvl; std::atomic<float>* pan; std::atomic<float>* mute; std::atomic<float>* solo;
                        std::atomic<float>* room; std::atomic<float>* out; };
    std::array<SlotParams, numSlots> sp {};
    std::array<BusParams, numBuses> bp {};
    std::atomic<float> *fxDrive, *fxAge, *fxComp, *fxWidth, *fxRoomSize, *fxRoomDamp, *fxOut, *velCurve, *humanSound;

    juce::Reverb room;
    juce::dsp::Compressor<float> comp;
    juce::dsp::StateVariableTPTFilter<float> ageLP, ageHP;
    std::array<juce::LinearSmoothedValue<float>, numBuses> busGainL, busGainR;
    juce::LinearSmoothedValue<float> outGain, driveAmt, widthAmt;

    std::array<std::atomic<float>, numBuses> busMeters {};
    std::atomic<float> mainMeter { 0.0f };
    std::atomic<int> activeVoices { 0 };
};
} // namespace ns
