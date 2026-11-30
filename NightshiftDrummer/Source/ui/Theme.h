#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// Nightshift 84 look: black LCD, red/orange pixel type, segmented bars, step rows.
namespace ns::ui
{
namespace col
{
    inline const juce::Colour bg        { 0xff070101 };
    inline const juce::Colour screen    { 0xff0d0302 };
    inline const juce::Colour grid      { 0xff3a0c08 };
    inline const juce::Colour gridHi    { 0xff6e170f };
    inline const juce::Colour redDim    { 0xff8e1c12 };
    inline const juce::Colour red       { 0xffe8281c };
    inline const juce::Colour orange    { 0xffff8a1c };
    inline const juce::Colour amber     { 0xffffb540 };
    inline const juce::Colour white     { 0xfffff0e0 };
    inline const juce::Colour segOff    { 0xff2e0a06 };
}

juce::Font pixel (float height);   // VT323 (OFL) - all UI text
juce::Font block (float height);   // Jersey 10 (OFL) - wordmark / big values

void frame (juce::Graphics&, juce::Rectangle<float>, juce::Colour, float thickness = 1.0f);
void segBar (juce::Graphics&, juce::Rectangle<float>, float value01, int segments,
             juce::Colour on = col::orange, juce::Colour off = col::segOff);
void segBarBipolar (juce::Graphics&, juce::Rectangle<float>, float valueMinus1To1, int segments);
void vSegBar (juce::Graphics&, juce::Rectangle<float>, float value01, int segments, float peak01 = -1.0f);
void dots (juce::Graphics&, juce::Rectangle<float> centreArea, int active, int count);
void stripedText (juce::Graphics&, const juce::String&, juce::Font, juce::Rectangle<float>,
                  juce::Colour top, juce::Colour bottom, juce::Justification = juce::Justification::centredLeft,
                  float stripe = 3.0f);
void text (juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Colour, float height,
           juce::Justification = juce::Justification::centredLeft);
void tag (juce::Graphics&, const juce::String&, juce::Rectangle<float>);   // small boxed label ("PATCH")

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
};
} // namespace ns::ui
