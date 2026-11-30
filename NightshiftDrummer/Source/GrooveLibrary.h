#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include "Defs.h"

namespace ns
{
struct GrooveEvent
{
    double qn;   // position in quarter notes from groove start
    int note;    // General MIDI drum note
    int vel;
};

struct Groove
{
    juce::String styleId, styleName, section, name, file;
    double bpm = 120.0;
    int num = 4, den = 4, bars = 1;
    double lenQn = 4.0;
    std::vector<GrooveEvent> events;

    double barQn() const noexcept { return num * 4.0 / den; }
};

struct GrooveStyle
{
    juce::String id, name;
    double bpm = 120.0;
    int num = 4, den = 4;
    std::vector<int> grooves;   // indices into GrooveLibrary::getGrooves()
};

// Parses the embedded grooves.zip (Standard MIDI files + index.json).
class GrooveLibrary
{
public:
    GrooveLibrary();

    const std::vector<Groove>& getGrooves() const noexcept      { return grooves; }
    const std::vector<GrooveStyle>& getStyles() const noexcept  { return styles; }
    int getNumGrooves() const noexcept                           { return (int) grooves.size(); }

    // Builds a Standard MIDI File (type 0, channel 10) from events.
    static juce::MidiFile makeMidiFile (const std::vector<GrooveEvent>& events, double lenQn, double bpm,
                                        int num, int den, const juce::String& trackName);

    // Writes every groove as .mid into folder/<style>/<groove>.mid. Returns number written.
    int exportAll (const juce::File& folder) const;

private:
    std::vector<Groove> grooves;
    std::vector<GrooveStyle> styles;
};
} // namespace ns
