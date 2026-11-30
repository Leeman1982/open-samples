#pragma once
#include "Widgets.h"

namespace ns::ui
{
using Touch = std::function<void (const juce::String&, const juce::String&)>;

class Page : public juce::Component
{
public:
    Page (NightshiftProcessor&, juce::String title, juce::String tag, int dotIndex);
    void paint (juce::Graphics&) override;
    virtual void refresh() {}

    Touch onTouch;
    std::function<void (const juce::String&)> onStatus;

protected:
    juce::Rectangle<int> content() const { return getLocalBounds().withTrimmedTop (116).reduced (12, 0).withTrimmedBottom (10); }
    void layoutKGrid (juce::Rectangle<int> area, int rows);
    void makeKSlots();
    virtual juce::String promptText() const = 0;

    NightshiftProcessor& proc;
    juce::String title, tagText;
    int dotIndex;
    std::array<std::unique_ptr<KSlot>, 8> k;
};

//==============================================================================
class KitPage : public Page
{
public:
    explicit KitPage (NightshiftProcessor&);
    void setSlot (int slot);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh() override;

private:
    juce::String promptText() const override;
    void showSoundMenu();
    void showSf2Menu();
    void loadSf2File();
    int slot = 1;
    LcdButton prevKit { "<" }, nextKit { ">" }, sf2Button { "SF2" };
    juce::Rectangle<int> kitRow, info;
    std::unique_ptr<juce::FileChooser> chooser;
    int refreshTick = 0;
};

class GroovePage : public Page
{
public:
    explicit GroovePage (NightshiftProcessor&);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh() override;
    void syncToSelection();

private:
    juce::String promptText() const override;
    const std::vector<int>& currentStyleGrooves() const;
    LcdList styles, grooves;
    LcdButton play { "PLAY", true }, restart { "|<" }, prevGroove { "<" }, nextGroove { ">" };
    juce::Rectangle<int> infoArea;
    int style = 0;
    int lastIndex = -1;
};

class MixPage : public Page
{
public:
    explicit MixPage (NightshiftProcessor&);
    void resized() override;
    void refresh() override;

private:
    juce::String promptText() const override { return "MIXER  9 BUSES"; }
    std::vector<std::unique_ptr<MixStrip>> strips;
};

class FxPage : public Page
{
public:
    explicit FxPage (NightshiftProcessor&);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh() override { repaint (meterArea); }

private:
    juce::String promptText() const override { return "MASTER FX"; }
    juce::Rectangle<int> meterArea, notes;
};

class SysPage : public Page
{
public:
    explicit SysPage (NightshiftProcessor&);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh() override;

private:
    juce::String promptText() const override { return juce::String ("SYSTEM  V") + versionString; }
    LcdList map;
    LcdButton learn { "LEARN", true }, resetMap { "RESET MAP" }, exportAll { "EXPORT ALL MIDI" };
    juce::Rectangle<int> infoArea;
    int lastLearned = -1;
};
} // namespace ns::ui
