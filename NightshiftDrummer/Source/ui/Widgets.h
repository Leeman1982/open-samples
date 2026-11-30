#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Theme.h"
#include "../Defs.h"

class NightshiftProcessor;

namespace ns::ui
{
//==============================================================================
// One "K1".."K8" encoder cell: label, big value, segmented bar. Drag vertically.
class KSlot : public juce::Component
{
public:
    explicit KSlot (int number);

    void bind (juce::RangedAudioParameter* p, const juce::String& label);
    void bindCustom (const juce::String& label, std::function<float()> getNorm, std::function<void (float)> setNorm,
                     std::function<juce::String()> textFn, int steps, float defaultNorm);
    void unbind();

    std::function<juce::String()> textOverride;
    std::function<void (const juce::String&, const juce::String&)> onTouch;   // toast
    std::function<void()> onClick;                                             // click without drag
    bool bipolar = false;

    juce::String getLabel() const { return label; }
    juce::String getValueText() const;
    void refresh() { repaint(); }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }

private:
    float getNorm() const;
    void setNorm (float, bool gesture);
    int numSteps() const;

    int number;
    juce::String label;
    juce::RangedAudioParameter* param = nullptr;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    std::function<float()> getN;
    std::function<void (float)> setN;
    std::function<juce::String()> textFn;
    int customSteps = 0;
    float defaultNorm = 0.5f;

    float dragStart = 0.0f;
    bool dragging = false;
    bool moved = false;
};

//==============================================================================
class LcdButton : public juce::Button
{
public:
    explicit LcdButton (const juce::String& name, bool isToggle = false);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    float textHeight = 22.0f;
    bool filledWhenOn = false;

private:
    std::unique_ptr<juce::ButtonParameterAttachment> attachment;
public:
    void attach (juce::RangedAudioParameter& p) { attachment = std::make_unique<juce::ButtonParameterAttachment> (p, *this); }
};

//==============================================================================
class LcdList : public juce::Component
{
public:
    std::function<int()> numRows;
    std::function<juce::String (int)> rowText;
    std::function<juce::String (int)> rowRight;
    std::function<void (int, bool)> onClick;   // row, isDoubleClick
    juce::String header;
    float rowHeight = 23.0f;

    void setSelected (int row, bool scrollIntoView);
    int getSelected() const noexcept { return selected; }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseDrag (const juce::MouseEvent&) override;

private:
    int visibleRows() const;
    int rowAt (juce::Point<int>) const;
    juce::Rectangle<float> listArea() const;
    int selected = -1;
    int scroll = 0;
};

//==============================================================================
class PadGrid : public juce::Component, private juce::Timer
{
public:
    explicit PadGrid (NightshiftProcessor&);
    std::function<void (int)> onSelect;
    void setSelected (int s) { selected = s; repaint(); }
    int getSelected() const noexcept { return selected; }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

    static constexpr int cols = 4;

private:
    void timerCallback() override;
    juce::Rectangle<float> padBounds (int slot) const;
    NightshiftProcessor& proc;
    std::array<float, 32> level {};
    int selected = 1;
};

//==============================================================================
class StepRow : public juce::Component
{
public:
    explicit StepRow (NightshiftProcessor&);
    void paint (juce::Graphics&) override;

private:
    NightshiftProcessor& proc;
};

//==============================================================================
class MixStrip : public juce::Component
{
public:
    MixStrip (NightshiftProcessor&, int bus);
    std::function<void (const juce::String&, const juce::String&)> onTouch;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    enum class Zone { none, level, pan, room, out };
    Zone zoneAt (juce::Point<float>) const;
    juce::RangedAudioParameter* prm (const char* what) const;

    NightshiftProcessor& proc;
    int bus;
    LcdButton mute { "M", true }, solo { "S", true };
    std::vector<std::unique_ptr<juce::ParameterAttachment>> attachments;
    juce::Rectangle<float> meterArea, panArea, roomArea, outArea;
    Zone dragZone = Zone::none;
    float dragStartNorm = 0.0f;
    float peakHold = 0.0f;
    int peakAge = 0;
};

//==============================================================================
class DragBox : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit DragBox (NightshiftProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }
    std::function<void (const juce::String&)> onStatus;

private:
    NightshiftProcessor& proc;
    bool dragging = false;
};
} // namespace ns::ui
