#pragma once
#include "SampleLibrary.h"

namespace ns
{
// A drum kit built from one SF2 preset: one velocity-layered Source per MIDI note.
struct Sf2Kit
{
    juce::String path, fileName, presetName;
    int bank = 0, program = 0;
    std::array<std::unique_ptr<Source>, 128> notes;
    std::array<int, numSlots> slotNote {};   // note each pad plays (after GM fallbacks), -1 = none
    int zoneCount = 0;
    juce::int64 bytes = 0;

    const Source* sourceForNote (int n) const noexcept
    {
        return (n >= 0 && n < 128) ? notes[(size_t) n].get() : nullptr;
    }
    const Source* sourceForSlot (int slot) const noexcept
    {
        return sourceForNote (slotNote[(size_t) slot]);
    }
    juce::String displayName() const { return fileName.upToLastOccurrenceOf (".", false, true) + " / " + presetName; }
};

// SoundFont 2 reader. open() parses the preset/instrument/sample tables;
// buildKit() reads only the sample data the chosen preset uses.
class Sf2File
{
public:
    struct Preset
    {
        juce::String name;
        int bank = 0, program = 0;
        int index = 0;            // index into the phdr table
    };

    bool open (const juce::File&, juce::String& error);
    const std::vector<Preset>& getPresets() const noexcept { return presets; }   // drum banks (128) first
    int findPreset (int bank, int program) const;
    std::shared_ptr<Sf2Kit> buildKit (int presetListIndex, juce::String& error) const;
    const juce::File& getFile() const noexcept { return file; }

private:
    struct Gen  { int oper; int amount; };
    struct Zone { std::vector<Gen> gens; };
    struct PresetHdr { juce::String name; int program, bank, bagIndex; };
    struct InstHdr { juce::String name; int bagIndex; };
    struct SampleHdr { juce::String name; juce::uint32 start, end, loopStart, loopEnd, rate; int pitch, correction, link, type; };

    std::vector<Zone> zonesFor (const std::vector<int>& bagGen, const std::vector<Gen>& gens, int bagFrom, int bagTo) const;

    juce::File file;
    std::vector<Preset> presets;
    std::vector<PresetHdr> phdr;
    std::vector<InstHdr> inst;
    std::vector<SampleHdr> shdr;
    std::vector<int> pbagGen, ibagGen;
    std::vector<Gen> pgen, igen;
    juce::int64 smplOffset = -1, smplBytes = 0, sm24Offset = -1, sm24Bytes = 0;
};
} // namespace ns
