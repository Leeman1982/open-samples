#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "SampleLibrary.h"
#include "GrooveLibrary.h"
#include "DrumEngine.h"
#include "GroovePlayer.h"

class NightshiftProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    struct KitPreset
    {
        const char* name;
        std::vector<std::pair<const char*, const char*>> sources;   // slot id -> source id
        std::vector<std::tuple<const char*, float, float>> shaping;  // slot id, tune, decay
    };

    NightshiftProcessor();
    ~NightshiftProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                       { return true; }

    const juce::String getName() const override           { return ns::productName; }
    bool acceptsMidi() const override                     { return true; }
    bool producesMidi() const override                    { return false; }
    bool isMidiEffect() const override                    { return false; }
    double getTailLengthSeconds() const override          { return 3.0; }

    int getNumPrograms() override                         { return 1; }
    int getCurrentProgram() override                      { return 0; }
    void setCurrentProgram (int) override                 {}
    const juce::String getProgramName (int) override      { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==========================================================================
    // Used by the editor (message thread)
    void auditionPad (int slot, int velocity);
    void applyKitPreset (int index);
    int getKitPreset() const noexcept                     { return kitPresetIndex; }
    static const std::vector<KitPreset>& kitPresets();
    void selectGroove (int grooveIndex, bool play);
    juce::File writeGrooveForDrag (int grooveIndex) const;
    int exportAllGrooves (juce::File& folderOut) const;
    void setParam (const juce::String& id, float value);
    float getParam (const juce::String& id) const         { return state.getRawParameterValue (id)->load(); }
    juce::String sourceNameFor (int slot) const;
    const ns::Source* sourceFor (int slot) const;
    bool slotUsesSf2 (int slot) const;
    int noteForSlot (int slot) const;
    void resetNoteMap();
    int resolveSource (const juce::String& spec) const;   // "id" or "@KIT:family:n"

    // SoundFont 2 (message thread)
    bool openSf2 (const juce::File&, juce::String& error);
    void selectSf2Preset (int presetListIndex, bool applyToAllPads, bool async = true);
    std::shared_ptr<const ns::Sf2Kit> getSf2Kit() const;
    const ns::Sf2File* getSf2File() const noexcept        { return sf2File.get(); }
    int getSf2PresetIndex() const noexcept                { return sf2PresetIndex; }
    juce::String getSf2Status() const                     { const juce::ScopedLock sl (statusLock); return sf2Status; }
    void applySf2ToAllPads();

    ns::SampleLibrary library;
    ns::GrooveLibrary grooves;
    ns::KitModel kit;
    juce::AudioProcessorValueTreeState state;
    ns::DrumEngine engine;
    ns::GroovePlayer player;

    std::array<std::atomic<int>, 128> noteMap;               // MIDI note -> pad (-1 none)
    std::array<std::atomic<float>, ns::numSlots> padFlash {};  // last hit velocity (UI decays)
    std::atomic<int> learnSlot { -1 };
    std::atomic<int> lastLearnedNote { -1 };
    std::atomic<double> hostBpm { 0.0 };

private:
    static BusesProperties makeBuses();
    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static ns::KitModel makeKit (const ns::SampleLibrary&);

    void timerCallback() override;
    void wantPadSounds();
    void installSf2Kit (std::shared_ptr<const ns::Sf2Kit>, bool applyToAllPads);
    void setSf2Status (const juce::String& s)             { const juce::ScopedLock sl (statusLock); sf2Status = s; }

    std::array<int, 128> gmSlot {};                          // fixed GM map used by the grooves
    std::shared_ptr<ns::Sf2File> sf2File;
    std::shared_ptr<const ns::Sf2Kit> sf2Current, audioKit;
    std::vector<std::shared_ptr<const ns::Sf2Kit>> sf2Retired;
    juce::SpinLock sf2Lock;
    juce::CriticalSection statusLock;
    juce::String sf2Status { "NO SF2 LOADED" };
    int sf2PresetIndex = -1;
    std::atomic<float>* sf2Thru = nullptr;
    juce::AbstractFifo uiFifo { 256 };
    std::array<std::pair<int, int>, 256> uiEvents {};
    std::vector<ns::GroovePlayer::Trigger> triggers;
    int kitPresetIndex = 0;

    JUCE_DECLARE_WEAK_REFERENCEABLE (NightshiftProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NightshiftProcessor)
};
