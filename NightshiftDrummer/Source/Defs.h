#pragma once
#include <juce_audio_basics/juce_audio_basics.h>

// Shared constants: kit slots (pads), mixer buses, parameter IDs.
namespace ns
{
inline constexpr const char* productName = "Nightshift 84 Drummer";
inline constexpr const char* versionString = "0.2.0";

enum Bus
{
    busKick, busSnare, busTom1, busTom2, busTom3, busHat, busOH, busPerc, busRoom, numBuses
};

inline constexpr const char* busNames[numBuses] = { "KICK", "SNARE", "TOM 1", "TOM 2", "TOM 3",
                                                    "HAT", "OH", "PERC", "ROOM" };

// Mic names used in library.json -> bus. "SELF" means "the slot's own bus".
inline int busForMic (const juce::String& mic, int slotBus)
{
    if (mic == "KICK")  return busKick;
    if (mic == "SNARE") return busSnare;
    if (mic == "TOM1")  return busTom1;
    if (mic == "TOM2")  return busTom2;
    if (mic == "TOM3")  return busTom3;
    if (mic == "HAT")   return busHat;
    if (mic == "OH")    return busOH;
    return slotBus;
}

struct SlotDef
{
    const char* id;
    const char* name;
    int note, altNote;          // default General MIDI mapping
    Bus bus;                    // bus for single-mic sources
    const char* families;       // comma list of source families this pad can use
    const char* defaultSource;  // library source id
    int hatRole;                // 0 none, 1 closed, 2 pedal, 3 open (choke logic)
    const char* sf2Notes;       // SF2 kit note for this pad, then fallbacks
};

inline constexpr SlotDef slotDefs[] = {
    { "kick",    "KICK",     36, 35, busKick,  "kick,tom",       "cat_kick",      0, "36,35" },
    { "snare",   "SNARE",    38, -1, busSnare, "snare,perc",     "cat_snare",     0, "38,40" },
    { "rim",     "RIMSHOT",  40, -1, busSnare, "snare,perc",     "cat_rim",       0, "40,38" },
    { "xstick",  "XSTICK",   37, -1, busSnare, "snare,perc",     "cat_xstick",    0, "37" },
    { "clap",    "CLAP",     39, -1, busPerc,  "perc,snare",     "cat_clap",      0, "39" },
    { "hatcl",   "HAT CL",   42, -1, busHat,   "hat",            "cat_hat_cl",    1, "42" },
    { "hatpd",   "HAT PD",   44, -1, busHat,   "hat",            "cat_hat_pd",    2, "44,42" },
    { "hatop",   "HAT OP",   46, -1, busHat,   "hat",            "cat_hat_op",    3, "46" },
    { "tom1",    "TOM 1",    48, 50, busTom1,  "tom,perc,kick",  "cat_tom1",      0, "48,50,47" },
    { "tom2",    "TOM 2",    45, 47, busTom2,  "tom,perc,kick",  "cat_tom2",      0, "45,47" },
    { "tom3",    "TOM 3",    41, 43, busTom3,  "tom,perc,kick",  "cat_tom3",      0, "41,43" },
    { "crash1",  "CRASH 1",  49, -1, busOH,    "cymbal",         "cat_crash1",    0, "49,57" },
    { "crash2",  "CRASH 2",  57, -1, busOH,    "cymbal",         "cat_crash2",    0, "57,49" },
    { "ride",    "RIDE",     51, 59, busOH,    "cymbal",         "cat_ride",      0, "51,59" },
    { "bell",    "BELL",     53, -1, busOH,    "cymbal",         "cat_bell",      0, "53,51" },
    { "china",   "CHINA",    52, -1, busOH,    "cymbal",         "cat_china",     0, "52,49" },
    { "splash",  "SPLASH",   55, -1, busOH,    "cymbal",         "cat_splash",    0, "55,49" },
    { "crash3",  "CRASH 3",  28, -1, busOH,    "cymbal",         "cat_crash3",    0, "57,49" },
    { "cowbell", "COWBELL",  56, -1, busPerc,  "perc",           "linn_cowbell",  0, "56" },
    { "tamb",    "SHAKER",   54, -1, busPerc,  "perc",           "linn_cabasa",   0, "54,69,70" },
    { "congahi", "CONGA HI", 62, 63, busPerc,  "perc,tom",       "linn_conga_hi", 0, "63,62" },
    { "congalo", "CONGA LO", 64, -1, busPerc,  "perc,tom",       "linn_conga_lo", 0, "64" },
    { "sticks",  "STICKS",   31, -1, busPerc,  "perc",           "cat_sticks",    0, "31,75,37" },
    { "swell",   "SWELL",    27, -1, busOH,    "cymbal",         "swell",         0, "59,49" },
};
inline constexpr int numSlots = (int) (sizeof (slotDefs) / sizeof (slotDefs[0]));

inline juce::String slotParam (int slot, const char* what) { return "s" + juce::String (slot) + "_" + what; }
inline juce::String busParam  (int bus,  const char* what) { return "b" + juce::String (bus)  + "_" + what; }

inline juce::String noteName (int note)
{
    return juce::MidiMessage::getMidiNoteName (note, true, true, 3);
}
} // namespace ns
