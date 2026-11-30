#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "SampleLibrary.h"

namespace ns
{
// Which library sources each pad may load (filtered by family), shared by processor/UI/engine.
struct KitModel
{
    std::array<std::vector<int>, numSlots> candidates;   // library indices per slot
    std::array<int, numSlots> defaultChoice {};

    void build (const SampleLibrary& lib);
    int sourceFor (int slot, int choice) const
    {
        const auto& c = candidates[(size_t) slot];
        return c.empty() ? -1 : c[(size_t) juce::jlimit (0, (int) c.size() - 1, choice)];
    }
    int choiceFor (int slot, int sourceIndex) const;
};

class DrumEngine
{
public:
    static constexpr int maxVoices = 96;
    static constexpr int maxVoicesPerSlot = 6;
    static constexpr int numAuxOuts = 8;

    DrumEngine (SampleLibrary&, const KitModel&, juce::AudioProcessorValueTreeState&);

    void prepare (double sampleRate, int maxBlockSize);
    void reset();

    // Audio thread. sampleOffset is relative to the start of the next render() block.
    void trigger (int slot, int velocity, int sampleOffset);

    // Renders voices into buses, mixes, applies master FX.
    // main: stereo output. aux[i] may be null (bus disabled) - routed buses then fall back to main.
    void render (juce::AudioBuffer<float>& main, std::array<juce::AudioBuffer<float>*, numAuxOuts>& aux, int numSamples);

    float getBusMeter (int bus) const noexcept    { return busMeters[(size_t) bus].load(); }
    float getMainMeter() const noexcept           { return mainMeter.load(); }
    int getActiveVoices() const noexcept          { return activeVoices.load(); }

private:
    struct Voice
    {
        bool active = false;
        int slot = -1;
        const Source* src = nullptr;
        const Hit* hit = nullptr;
        double pos = 0.0, inc = 1.0;
        int delay = 0;                 // samples before it starts (sample-accurate triggering)
        float gain = 1.0f, panL = 1.0f, panR = 1.0f;
        float lpCoef = 1.0f;
        float lpState[24] {};
        double fadeStart = 1.0e12, fadeLen = 1.0;   // decay envelope in source samples
        float choke = 1.0f, chokeStep = 0.0f;
        juce::uint32 order = 0;
    };

    void startVoice (Voice&, int slot, int velocity, int offset);
    void renderVoice (Voice&, int numSamples);
    void chokeSlot (int slot, float ms);
    float p (std::atomic<float>* a) const noexcept { return a->load (std::memory_order_relaxed); }

    SampleLibrary& library;
    const KitModel& kit;
    juce::AudioProcessorValueTreeState& state;

    std::array<Voice, maxVoices> voices;
    juce::uint32 voiceCounter = 0;
    std::vector<int> rrCounters;
    juce::Random random;
    double sampleRate = 44100.0;

    juce::AudioBuffer<float> busBuffers;   // numBuses * 2 channels
    juce::AudioBuffer<float> roomIn;

    // parameter caches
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
