#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "GrooveLibrary.h"

namespace ns
{
// Settings that reshape a groove (GROOVE page K1-K8).
struct GrooveShape
{
    float swing = 0.0f;     // 0..1 (1 = full triplet feel)
    float dynamics = 1.0f;  // velocity scale 0.5..1.5
    float ghosts = 1.0f;    // ghost-note level 0..1.5 (0 removes them)
    float pushMs = 0.0f;    // -30..+30 ms, negative = ahead of the beat
    int feel = 1;           // 0 half-time, 1 normal, 2 double-time

    bool operator!= (const GrooveShape& o) const noexcept
    {
        return ! juce::exactlyEqual (swing, o.swing) || ! juce::exactlyEqual (dynamics, o.dynamics)
            || ! juce::exactlyEqual (ghosts, o.ghosts) || ! juce::exactlyEqual (pushMs, o.pushMs) || feel != o.feel;
    }
};

class GroovePlayer
{
public:
    struct Trigger { int offset, note, vel; };

    GroovePlayer (const GrooveLibrary&, juce::AudioProcessorValueTreeState&);

    void prepare (double sampleRate);

    // Audio thread: appends note triggers for this block.
    void process (int numSamples, const juce::Optional<juce::AudioPlayHead::PositionInfo>& pos, std::vector<Trigger>& out);

    // Message thread
    void restart()                       { restartRequested = true; }
    double getPositionQn() const noexcept { return uiPos.load(); }      // -1 when idle
    double getLengthQn() const noexcept  { return uiLen.load(); }
    bool consumeFinished() noexcept      { return finished.exchange (false); }
    GrooveShape currentShape() const;

    // Applies a shape to a groove (also used to export exactly what you hear).
    static double shapeGroove (const Groove&, const GrooveShape&, double bpm, std::vector<GrooveEvent>& out);

private:
    std::atomic<float> *pSwing, *pDyn, *pGhost, *pPush, *pFeel, *pIndex, *pPlay, *pSync, *pLoop, *pHuman;

    const GrooveLibrary& library;
    juce::AudioProcessorValueTreeState& state;
    double sampleRate = 44100.0;

    std::vector<GrooveEvent> active;
    double activeLen = 4.0;
    int builtIndex = -1;
    double builtBpm = 0.0;
    GrooveShape builtShape;

    double internalQn = 0.0;
    bool wasArmed = false;
    bool previewActive = false;    // internal-clock playback (host stopped / FREE sync)
    bool hostWasPlaying = false;
    juce::Random rng;

    std::atomic<bool> restartRequested { false }, finished { false };
    std::atomic<double> uiPos { -1.0 }, uiLen { 4.0 };
};
} // namespace ns
