#pragma once
#include "PluginProcessor.h"
#include "ui/Pages.h"

class NightshiftEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int baseW = 1120, baseH = 720;

    explicit NightshiftEditor (NightshiftProcessor&);
    ~NightshiftEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    void showPage (int index);
    void selectPad (int slot);
    void dismissSplash();
    juce::Component& getContent();

private:
    void timerCallback() override;

    struct Content;
    NightshiftProcessor& proc;
    ns::ui::LookAndFeel lnf;
    std::unique_ptr<Content> content;
    std::unique_ptr<juce::TooltipWindow> tooltips;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NightshiftEditor)
};
