#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace ns;

//==============================================================================
NightshiftProcessor::BusesProperties NightshiftProcessor::makeBuses()
{
    auto props = BusesProperties().withOutput ("Main", juce::AudioChannelSet::stereo(), true);
    for (int i = 0; i < DrumEngine::numAuxOuts; ++i)
        props = props.withOutput ("Out " + juce::String (i + 2), juce::AudioChannelSet::stereo(), false);
    return props;
}

KitModel NightshiftProcessor::makeKit (const SampleLibrary& lib)
{
    KitModel k;
    k.build (lib);
    return k;
}

juce::AudioProcessorValueTreeState::ParameterLayout NightshiftProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto dB = [] (float v, int) { return v <= -59.9f ? String ("-INF") : String (v, 1) + "DB"; };
    auto pct = [] (float v, int) { return String (roundToInt (v * 100.0f)) + "%"; };
    auto panStr = [] (float v, int)
    {
        const int i = roundToInt (v * 50.0f);
        return i == 0 ? String ("C") : (i < 0 ? "L" + String (-i) : "R" + String (i));
    };
    auto fl = [&] (const String& id, const String& name, NormalisableRange<float> r, float def,
                   std::function<String (float, int)> toStr)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction (toStr)));
    };
    auto levelRange = [] { NormalisableRange<float> r (-60.0f, 6.0f, 0.1f); r.setSkewForCentre (-12.0f); return r; };

    for (int s = 0; s < numSlots; ++s)
    {
        const String n = slotDefs[s].name;
        StringArray choices;
        for (int si : kit.candidates[(size_t) s])
            choices.add (library.getSource (si).name);
        choices.add ("SF2 KIT");
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { slotParam (s, "src"), 1 }, n + " Sound",
                                                            choices, kit.defaultChoice[(size_t) s]));
        fl (slotParam (s, "lvl"), n + " Level", levelRange(), 0.0f, dB);
        fl (slotParam (s, "pan"), n + " Pan", { -1.0f, 1.0f, 0.01f }, 0.0f, panStr);
        fl (slotParam (s, "tune"), n + " Tune", { -12.0f, 12.0f, 0.1f }, 0.0f,
            [] (float v, int) { return (v > 0.04f ? "+" : "") + String (v, 1); });
        fl (slotParam (s, "dcy"), n + " Decay", { 0.05f, 1.0f, 0.01f }, 1.0f,
            [] (float v, int) { return v >= 0.995f ? String ("FULL") : String (roundToInt (v * 100.0f)) + "%"; });
        fl (slotParam (s, "vel"), n + " Vel Sens", { 0.0f, 1.0f, 0.01f }, 0.75f, pct);
        fl (slotParam (s, "vary"), n + " Variation", { 0.0f, 1.0f, 0.01f }, 0.4f, pct);
    }

    const float roomSends[numBuses] = { 0.12f, 0.32f, 0.25f, 0.25f, 0.28f, 0.06f, 0.18f, 0.22f, 0.0f };
    const float busLevels[numBuses] = { -2.0f, 0.0f, -2.0f, -2.0f, -2.0f, 0.0f, 0.0f, -3.0f, -9.0f };
    StringArray outs { "MAIN" };
    for (int i = 0; i < DrumEngine::numAuxOuts; ++i)
        outs.add ("OUT " + String (i + 2));
    for (int b = 0; b < numBuses; ++b)
    {
        const String n = busNames[b];
        fl (busParam (b, "lvl"), n + " Bus Level", levelRange(), busLevels[b], dB);
        fl (busParam (b, "pan"), n + " Bus Pan", { -1.0f, 1.0f, 0.01f }, 0.0f, panStr);
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { busParam (b, "mute"), 1 }, n + " Mute", false));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { busParam (b, "solo"), 1 }, n + " Solo", false));
        fl (busParam (b, "room"), n + " Room Send", { 0.0f, 1.0f, 0.01f }, roomSends[b], pct);
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { busParam (b, "out"), 1 }, n + " Output", outs, 0));
    }

    fl ("fx_drive", "Drive", { 0.0f, 1.0f, 0.01f }, 0.0f, pct);
    fl ("fx_age", "Age", { 0.0f, 1.0f, 0.01f }, 0.0f, pct);
    fl ("fx_comp", "Glue", { 0.0f, 1.0f, 0.01f }, 0.15f, pct);
    fl ("fx_width", "Width", { 0.0f, 2.0f, 0.01f }, 1.0f, pct);
    fl ("fx_rsize", "Room Size", { 0.0f, 1.0f, 0.01f }, 0.3f, pct);
    fl ("fx_rdamp", "Room Tone", { 0.0f, 1.0f, 0.01f }, 0.55f, pct);
    fl ("fx_out", "Output", { -24.0f, 6.0f, 0.1f }, -2.0f, dB);

    fl ("g_swing", "Swing", { 0.0f, 1.0f, 0.01f }, 0.0f, pct);
    fl ("g_human", "Humanize", { 0.0f, 1.0f, 0.01f }, 0.15f, pct);
    fl ("g_dyn", "Dynamics", { 0.5f, 1.5f, 0.01f }, 1.0f, pct);
    fl ("g_ghost", "Ghost Notes", { 0.0f, 1.5f, 0.01f }, 1.0f, pct);
    fl ("g_push", "Push", { -30.0f, 30.0f, 0.5f }, 0.0f,
        [] (float v, int) { return (v > 0.2f ? "+" : "") + String (roundToInt (v)) + "MS"; });
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "g_feel", 1 }, "Feel", StringArray { "HALF", "NORMAL", "DOUBLE" }, 1));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "g_sync", 1 }, "Sync", StringArray { "HOST", "FREE" }, 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "g_loop", 1 }, "Loop", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "g_play", 1 }, "Groove Play", false));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "g_index", 1 }, "Groove",
                                                     0, juce::jmax (0, grooves.getNumGrooves() - 1), 0));

    fl ("sys_velcurve", "Velocity Curve", { 0.4f, 2.5f, 0.01f }, 1.0f,
        [] (float v, int) { return v < 0.97f ? "SOFT " + String (v, 2) : (v > 1.03f ? "HARD " + String (v, 2) : String ("LINEAR")); });
    fl ("sys_vary", "Global Variation", { 0.0f, 2.0f, 0.01f }, 1.0f, pct);
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "sf2_thru", 1 }, "SF2 Thru", true));
    return layout;
}

NightshiftProcessor::NightshiftProcessor()
    : AudioProcessor (makeBuses()),
      kit (makeKit (library)),
      state (*this, nullptr, "NS84", createLayout()),
      engine (library, kit, state),
      player (grooves, state)
{
    gmSlot.fill (-1);
    for (int s = 0; s < numSlots; ++s)
    {
        gmSlot[(size_t) slotDefs[s].note] = s;
        if (slotDefs[s].altNote >= 0)
            gmSlot[(size_t) slotDefs[s].altNote] = s;
    }
    resetNoteMap();
    triggers.reserve (2048);
    sf2Thru = state.getRawParameterValue ("sf2_thru");
    library.start();
    wantPadSounds();
    startTimerHz (2);
}

void NightshiftProcessor::wantPadSounds()
{
    for (int sl = 0; sl < numSlots; ++sl)
        if (! slotUsesSf2 (sl))
            library.want (kit.sourceFor (sl, (int) getParam (slotParam (sl, "src"))));
}

NightshiftProcessor::~NightshiftProcessor()
{
    stopTimer();
}

void NightshiftProcessor::timerCallback()
{
    wantPadSounds();   // also covers "editor open, no audio running"

    // free SoundFont kits once neither the audio thread nor any voice still uses them
    const juce::SpinLock::ScopedLockType sl (sf2Lock);
    sf2Retired.erase (std::remove_if (sf2Retired.begin(), sf2Retired.end(),
                                      [] (const std::shared_ptr<const ns::Sf2Kit>& k) { return k == nullptr || k.use_count() == 1; }),
                      sf2Retired.end());
}

void NightshiftProcessor::resetNoteMap()
{
    for (int n = 0; n < 128; ++n)
        noteMap[(size_t) n] = gmSlot[(size_t) n];
}

int NightshiftProcessor::noteForSlot (int slot) const
{
    const int def = slotDefs[slot].note;
    if (noteMap[(size_t) def].load() == slot)
        return def;
    for (int n = 0; n < 128; ++n)
        if (noteMap[(size_t) n].load() == slot)
            return n;
    return -1;
}

bool NightshiftProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    for (int i = 1; i < layouts.outputBuses.size(); ++i)
    {
        const auto& set = layouts.outputBuses.getReference (i);
        if (! set.isDisabled() && set != juce::AudioChannelSet::stereo())
            return false;
    }
    return layouts.inputBuses.isEmpty();
}

void NightshiftProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, juce::jmax (16, samplesPerBlock));
    player.prepare (sampleRate);
}

//==============================================================================
void NightshiftProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();

    {
        const juce::SpinLock::ScopedTryLockType sl (sf2Lock);
        if (sl.isLocked() && audioKit != sf2Current)
            audioKit = sf2Current;
    }
    engine.setSf2Kit (audioKit);

    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        if (! msg.isNoteOn())
            continue;
        const int note = msg.getNoteNumber();
        const int learn = learnSlot.load();
        if (learn >= 0)
        {
            noteMap[(size_t) note] = learn;
            lastLearnedNote = note;
            learnSlot = -1;
        }
        const int slot = noteMap[(size_t) note].load();
        if (slot >= 0)
        {
            engine.trigger (slot, msg.getVelocity(), juce::jlimit (0, n - 1, meta.samplePosition));
            padFlash[(size_t) slot] = msg.getFloatVelocity();
        }
        else if (sf2Thru->load() > 0.5f)
        {
            engine.triggerSf2Note (note, msg.getVelocity(), juce::jlimit (0, n - 1, meta.samplePosition));
        }
    }

    {
        const auto scope = uiFifo.read (uiFifo.getNumReady());
        for (int i = 0; i < scope.blockSize1; ++i)
            engine.trigger (uiEvents[(size_t) (scope.startIndex1 + i)].first, uiEvents[(size_t) (scope.startIndex1 + i)].second, 0);
        for (int i = 0; i < scope.blockSize2; ++i)
            engine.trigger (uiEvents[(size_t) (scope.startIndex2 + i)].first, uiEvents[(size_t) (scope.startIndex2 + i)].second, 0);
    }

    juce::Optional<juce::AudioPlayHead::PositionInfo> pos;
    if (auto* ph = getPlayHead())
        pos = ph->getPosition();
    if (pos.hasValue() && pos->getBpm().hasValue())
        hostBpm = *pos->getBpm();

    triggers.clear();
    player.process (n, pos, triggers);
    for (const auto& t : triggers)
    {
        const int slot = gmSlot[(size_t) juce::jlimit (0, 127, t.note)];
        if (slot >= 0)
        {
            engine.trigger (slot, t.vel, t.offset);
            padFlash[(size_t) slot] = (float) t.vel / 127.0f;
        }
    }

    auto main = getBusBuffer (buffer, false, 0);
    std::array<juce::AudioBuffer<float>, DrumEngine::numAuxOuts> auxBufs;
    std::array<juce::AudioBuffer<float>*, DrumEngine::numAuxOuts> aux {};
    for (int i = 0; i < DrumEngine::numAuxOuts; ++i)
    {
        if (i + 1 < getBusCount (false) && getBus (false, i + 1) != nullptr && getBus (false, i + 1)->isEnabled())
        {
            auxBufs[(size_t) i] = getBusBuffer (buffer, false, i + 1);
            if (auxBufs[(size_t) i].getNumChannels() >= 2)
                aux[(size_t) i] = &auxBufs[(size_t) i];
        }
    }
    engine.render (main, aux, n);
}

//==============================================================================
void NightshiftProcessor::auditionPad (int slot, int velocity)
{
    const auto scope = uiFifo.write (1);
    if (scope.blockSize1 > 0)
        uiEvents[(size_t) scope.startIndex1] = { slot, velocity };
    else if (scope.blockSize2 > 0)
        uiEvents[(size_t) scope.startIndex2] = { slot, velocity };
    padFlash[(size_t) slot] = (float) velocity / 127.0f;
}

void NightshiftProcessor::setParam (const juce::String& id, float value)
{
    if (auto* prm = state.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (value));
        prm->endChangeGesture();
    }
}

bool NightshiftProcessor::slotUsesSf2 (int slot) const
{
    return kit.isSf2 (slot, (int) getParam (slotParam (slot, "src")));
}

const Source* NightshiftProcessor::sourceFor (int slot) const
{
    if (slotUsesSf2 (slot))
    {
        auto k = getSf2Kit();
        return k != nullptr ? k->sourceForSlot (slot) : nullptr;   // kit stays alive in sf2Current/retired
    }
    const int si = kit.sourceFor (slot, (int) getParam (slotParam (slot, "src")));
    return si >= 0 ? &library.getSource (si) : nullptr;
}

juce::String NightshiftProcessor::sourceNameFor (int slot) const
{
    if (slotUsesSf2 (slot))
    {
        auto k = getSf2Kit();
        if (k == nullptr) return "SF2 NONE";
        const int note = k->slotNote[(size_t) slot];
        return note < 0 ? juce::String ("SF2 --") : "SF2 " + juce::String (note);
    }
    const auto* s = sourceFor (slot);
    if (s == nullptr) return "--";
    return s->ready.load() ? s->name : s->name.substring (0, 9) + "..";
}

int NightshiftProcessor::resolveSource (const juce::String& spec) const
{
    if (! spec.startsWithChar ('@'))
        return library.indexOf (spec);
    const auto parts = juce::StringArray::fromTokens (spec.substring (1), ":", {});
    if (parts.size() != 3)
        return -1;
    int count = parts[2].getIntValue();
    for (int i = 0; i < library.getNumSources(); ++i)
    {
        const auto& s = library.getSource (i);
        if (s.kit == parts[0] && s.family == parts[1] && count-- == 0)
            return i;
    }
    return -1;
}

//==============================================================================
bool NightshiftProcessor::openSf2 (const juce::File& f, juce::String& error)
{
    auto file = std::make_shared<Sf2File>();
    if (! file->open (f, error))
    {
        setSf2Status ("SF2 ERROR: " + error);
        return false;
    }
    sf2File = std::move (file);
    sf2PresetIndex = -1;
    setSf2Status (f.getFileName().toUpperCase() + "  " + juce::String ((int) sf2File->getPresets().size()) + " PRESETS");
    return true;
}

std::shared_ptr<const Sf2Kit> NightshiftProcessor::getSf2Kit() const
{
    const juce::SpinLock::ScopedLockType sl (sf2Lock);
    return sf2Current;
}

void NightshiftProcessor::installSf2Kit (std::shared_ptr<const Sf2Kit> k, bool applyToAllPads)
{
    {
        const juce::SpinLock::ScopedLockType sl (sf2Lock);
        if (sf2Current != nullptr)
            sf2Retired.push_back (sf2Current);
        sf2Current = std::move (k);
    }
    if (applyToAllPads)
        applySf2ToAllPads();
}

void NightshiftProcessor::selectSf2Preset (int presetListIndex, bool applyToAllPads, bool async)
{
    auto file = sf2File;
    if (file == nullptr)
        return;
    sf2PresetIndex = presetListIndex;
    const auto name = presetListIndex >= 0 && presetListIndex < (int) file->getPresets().size()
                          ? file->getPresets()[(size_t) presetListIndex].name : juce::String();
    setSf2Status ("LOADING " + name.toUpperCase() + "..");

    auto build = [file, presetListIndex] (juce::String& err) { return file->buildKit (presetListIndex, err); };
    auto finish = [this, applyToAllPads] (std::shared_ptr<Sf2Kit> k, const juce::String& err)
    {
        if (k == nullptr)
        {
            setSf2Status ("SF2 ERROR: " + err);
            return;
        }
        setSf2Status (k->displayName().toUpperCase() + "  " + juce::String (k->zoneCount) + " ZONES");
        installSf2Kit (std::move (k), applyToAllPads);
    };

    if (! async)
    {
        juce::String err;
        auto k = build (err);
        finish (std::move (k), err);
        return;
    }

    juce::WeakReference<NightshiftProcessor> weak (this);
    juce::Thread::launch ([build, finish, weak]
    {
        juce::String err;
        auto k = build (err);
        juce::MessageManager::callAsync ([weak, finish, k, err]() mutable
        {
            if (weak != nullptr)
                finish (std::move (k), err);
        });
    });
}

void NightshiftProcessor::applySf2ToAllPads()
{
    for (int s = 0; s < numSlots; ++s)
        setParam (slotParam (s, "src"), (float) kit.sf2Choice (s));
    kitPresetIndex = (int) kitPresets().size() - 1;   // "SF2 KIT"
}

const std::vector<NightshiftProcessor::KitPreset>& NightshiftProcessor::kitPresets()
{
    static const std::vector<KitPreset> presets = {
        { "CATALINA", {}, {} },
        { "CATALINA DEAD",
          { { "snare", "cat_snare_off" }, { "rim", "cat_rim_off" }, { "xstick", "cat_xstick_off" } },
          { { "kick", 0.0f, 0.55f }, { "snare", -1.0f, 0.7f }, { "tom1", 0.0f, 0.5f }, { "tom2", 0.0f, 0.5f },
            { "tom3", 0.0f, 0.55f }, { "crash1", 0.0f, 0.7f }, { "crash2", 0.0f, 0.7f }, { "ride", 0.0f, 0.8f } } },
        { "LINN 84",
          { { "kick", "linn_kick" }, { "snare", "linn_snare" }, { "rim", "linn_rim" }, { "xstick", "linn_xstick" },
            { "clap", "linn_clap" }, { "hatcl", "linn_hat_cl" }, { "hatpd", "linn_hat_cl" }, { "hatop", "linn_hat_op" },
            { "tom1", "linn_tom_hi" }, { "tom2", "linn_tom_mid" }, { "tom3", "linn_tom_flr" }, { "crash1", "linn_crash" },
            { "ride", "linn_ride" }, { "cowbell", "linn_cowbell" }, { "tamb", "linn_cabasa" } },
          { { "hatpd", -2.0f, 0.45f } } },
        { "HYBRID",
          { { "snare", "linn_snare" }, { "clap", "linn_clap" }, { "tom1", "linn_tom_hi" }, { "tom2", "linn_tom_mid" },
            { "tom3", "linn_tom_flr" } },
          { { "snare", -1.0f, 1.0f } } },
        { "TRASH CAN",
          { { "kick", "bucket_kick" }, { "snare", "bucket_snare" }, { "rim", "bucket_rim" }, { "xstick", "bucket_side" },
            { "tom1", "bucket_tom" }, { "tom2", "bucket_tom" }, { "tom3", "bucket_tom" } },
          { { "tom1", 3.0f, 1.0f }, { "tom3", -4.0f, 1.0f }, { "crash1", 0.0f, 0.55f }, { "crash2", 0.0f, 0.55f },
            { "ride", 0.0f, 0.65f } } },
        { "FRAME & ROTO",
          { { "kick", "adufe_ag_open" }, { "snare", "adufe_am_slap" }, { "rim", "adufe_af_slap" },
            { "xstick", "adufe_af_mute" }, { "tom1", "roto_1" }, { "tom2", "roto_2" }, { "tom3", "roto_3" } },
          { { "kick", -5.0f, 0.8f } } },
        { "LO-FI LINN",
          { { "kick", "linn_kick" }, { "snare", "linn_snare" }, { "rim", "linn_rim" }, { "xstick", "linn_xstick" },
            { "clap", "linn_clap" }, { "hatcl", "linn_hat_cl" }, { "hatpd", "linn_hat_cl" }, { "hatop", "linn_hat_op" },
            { "tom1", "linn_tom_hi" }, { "tom2", "linn_tom_mid" }, { "tom3", "linn_tom_flr" }, { "crash1", "linn_crash" },
            { "ride", "linn_ride" } },
          { { "kick", -3.0f, 1.0f }, { "snare", -3.0f, 1.0f }, { "tom1", -3.0f, 1.0f }, { "tom2", -3.0f, 1.0f },
            { "tom3", -3.0f, 1.0f }, { "hatop", -2.0f, 0.6f }, { "hatpd", -4.0f, 0.45f } } },
        { "MARCHING",
          { { "snare", "march_center" }, { "rim", "march_rim" }, { "xstick", "march_click" }, { "tom1", "tenor_1" },
            { "tom2", "tenor_3" }, { "tom3", "tenor_4" }, { "sticks", "march_sticks" }, { "clap", "march_flam" } },
          {} },
        { "X5 MACHINE",
          { { "kick", "@X5DR:kick:0" }, { "snare", "@X5DR:snare:0" }, { "rim", "@X5DR:snare:1" }, { "clap", "@X5DR:snare:2" },
            { "hatcl", "@X5DR:hat:0" }, { "hatpd", "@X5DR:hat:0" }, { "hatop", "@X5DR:cymbal:0" }, { "tom1", "@X5DR:tom:4" },
            { "tom2", "@X5DR:tom:2" }, { "tom3", "@X5DR:tom:0" }, { "crash1", "@X5DR:cymbal:1" }, { "crash2", "@X5DR:cymbal:2" },
            { "ride", "@X5DR:cymbal:3" }, { "cowbell", "@X5DR:perc:0" }, { "tamb", "@X5DR:perc:1" } },
          { { "hatpd", 0.0f, 0.4f } } },
        { "ROMPLER 90",
          { { "kick", "k1_kickbass" }, { "snare", "@M1:snare:0" }, { "rim", "@M1:snare:1" }, { "hatcl", "@JV-2080:hat:0" },
            { "hatpd", "@JV-2080:hat:0" }, { "hatop", "@JV-2080:hat:1" }, { "tom1", "jv_dynotom_h" }, { "tom2", "jv_dynotom_m" },
            { "tom3", "jv_dynotom_l" }, { "crash1", "jv_rama_m" }, { "china", "jv_gong_h" }, { "cowbell", "jv_808_cow_m" },
            { "tamb", "jv_rain_m" }, { "congahi", "jv_nomad_m" }, { "congalo", "jv_nomad_l" }, { "sticks", "jv_block_m" },
            { "swell", "jv_rev_cym_m" } },
          { { "hatpd", 0.0f, 0.35f } } },
        { "BONKERS",
          { { "kick", "bonk_kick_1" }, { "snare", "bonk_snare_1" }, { "rim", "bonk_snare_2" }, { "clap", "bonk_snare_3" },
            { "hatcl", "@BONKERS:hat:0" }, { "hatpd", "@BONKERS:hat:0" }, { "hatop", "@BONKERS:hat:0" }, { "tom1", "tuned_tom_1" },
            { "tom2", "tuned_tom_2" }, { "tom3", "tuned_tom_3" }, { "cowbell", "bonk_acc_1" } },
          { { "hatpd", -2.0f, 0.3f }, { "hatcl", 0.0f, 0.5f } } },
        { "TAIKO",
          { { "kick", "taiko_1" }, { "tom1", "jv_taiko_h" }, { "tom2", "jv_taiko_m" }, { "tom3", "jv_taiko_l" },
            { "crash1", "jv_gong_m" }, { "swell", "jv_rev_cym_m" }, { "snare", "march_center" } },
          {} },
        { "JUNKYARD",
          { { "kick", "bucket_kick" }, { "snare", "bucket_snare" }, { "rim", "bucket_rim" }, { "xstick", "bowl_chopsti" },
            { "clap", "whacker" }, { "tom1", "adufe_af_open" }, { "tom2", "adufe_am_open" }, { "tom3", "adufe_ag_open" },
            { "cowbell", "bowl_superba" }, { "tamb", "cuica_hi" }, { "congahi", "cuica_lo1" }, { "congalo", "cuica_lo2" },
            { "sticks", "click" } },
          {} },
        { "SF2 KIT", { { "*", "sf2" } }, {} },
    };
    return presets;
}

void NightshiftProcessor::applyKitPreset (int index)
{
    const auto& presets = kitPresets();
    index = (index % (int) presets.size() + (int) presets.size()) % (int) presets.size();
    const auto& pr = presets[(size_t) index];
    kitPresetIndex = index;

    for (int s = 0; s < numSlots; ++s)
    {
        int choice = kit.defaultChoice[(size_t) s];
        for (const auto& [slotId, srcId] : pr.sources)
            if (juce::String (slotId) == slotDefs[s].id || juce::String (slotId) == "*")
            {
                if (juce::String (srcId) == "sf2")
                    choice = kit.sf2Choice (s);
                else if (const int c = kit.choiceFor (s, resolveSource (srcId)); c >= 0)
                    choice = c;
            }
        float tune = 0.0f, decay = 1.0f;
        for (const auto& [slotId, t, d] : pr.shaping)
            if (juce::String (slotId) == slotDefs[s].id)
            {
                tune = t;
                decay = d;
            }
        setParam (slotParam (s, "src"), (float) choice);
        setParam (slotParam (s, "tune"), tune);
        setParam (slotParam (s, "dcy"), decay);
    }
}

void NightshiftProcessor::selectGroove (int grooveIndex, bool play)
{
    setParam ("g_index", (float) grooveIndex);
    if (play)
    {
        setParam ("g_play", 1.0f);
        player.restart();
    }
}

juce::File NightshiftProcessor::writeGrooveForDrag (int grooveIndex) const
{
    if (grooveIndex < 0 || grooveIndex >= grooves.getNumGrooves())
        return {};
    const auto& g = grooves.getGrooves()[(size_t) grooveIndex];
    const double bpm = hostBpm.load() > 1.0 ? hostBpm.load() : g.bpm;
    std::vector<GrooveEvent> ev;
    const double len = GroovePlayer::shapeGroove (g, player.currentShape(), bpm, ev);

    // export with the user's note map so it plays back correctly in this plugin
    for (auto& e : ev)
    {
        const int slot = gmSlot[(size_t) juce::jlimit (0, 127, e.note)];
        if (slot >= 0)
        {
            const int n = noteForSlot (slot);
            if (n >= 0)
                e.note = n;
        }
    }

    auto mf = GrooveLibrary::makeMidiFile (ev, len, bpm, g.num, g.den, g.styleName + " " + g.name);
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Nightshift84");
    dir.createDirectory();
    auto file = dir.getChildFile (juce::File::createLegalFileName ("NS84 " + g.styleName + " - " + g.name + ".mid"));
    file.deleteFile();
    juce::FileOutputStream out (file);
    if (out.openedOk())
        mf.writeTo (out, 0);
    return file;
}

int NightshiftProcessor::exportAllGrooves (juce::File& folderOut) const
{
    folderOut = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                    .getChildFile ("Nightshift 84 Drummer").getChildFile ("Grooves");
    folderOut.createDirectory();
    return grooves.exportAll (folderOut);
}

//==============================================================================
void NightshiftProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto tree = state.copyState();
    juce::StringArray map;
    for (int n = 0; n < 128; ++n)
        map.add (juce::String (noteMap[(size_t) n].load()));
    tree.setProperty ("notemap", map.joinIntoString (","), nullptr);
    tree.setProperty ("kitpreset", kitPresetIndex, nullptr);
    juce::StringArray ids;
    for (int sl = 0; sl < numSlots; ++sl)
    {
        if (slotUsesSf2 (sl)) ids.add ("sf2");
        else if (const auto* src = sourceFor (sl)) ids.add (src->id);
        else ids.add ({});
    }
    tree.setProperty ("srcids", ids.joinIntoString (","), nullptr);
    if (sf2File != nullptr)
    {
        tree.setProperty ("sf2path", sf2File->getFile().getFullPathName(), nullptr);
        if (sf2PresetIndex >= 0 && sf2PresetIndex < (int) sf2File->getPresets().size())
        {
            tree.setProperty ("sf2bank", sf2File->getPresets()[(size_t) sf2PresetIndex].bank, nullptr);
            tree.setProperty ("sf2prog", sf2File->getPresets()[(size_t) sf2PresetIndex].program, nullptr);
        }
    }
    tree.setProperty ("version", ns::versionString, nullptr);
    if (auto xml = tree.createXml())
        copyXmlToBinary (*xml, dest);
}

void NightshiftProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        auto tree = juce::ValueTree::fromXml (*xml);
        if (! tree.isValid() || ! tree.hasType (state.state.getType()))
            return;
        const auto map = juce::StringArray::fromTokens (tree.getProperty ("notemap").toString(), ",", {});
        if (map.size() == 128)
            for (int n = 0; n < 128; ++n)
                noteMap[(size_t) n] = juce::jlimit (-1, numSlots - 1, map[n].getIntValue());
        kitPresetIndex = (int) tree.getProperty ("kitpreset", 0);
        const auto ids = juce::StringArray::fromTokens (tree.getProperty ("srcids").toString(), ",", {});
        const auto sf2Path = tree.getProperty ("sf2path").toString();
        const int sf2Bank = (int) tree.getProperty ("sf2bank", -1), sf2Prog = (int) tree.getProperty ("sf2prog", -1);
        for (const char* p : { "notemap", "srcids", "sf2path", "sf2bank", "sf2prog", "version" })
            tree.removeProperty (p, nullptr);
        state.replaceState (tree);

        // sounds are stored by id too, so projects survive the library growing between versions
        if (ids.size() == numSlots)
            for (int sl = 0; sl < numSlots; ++sl)
            {
                if (ids[sl] == "sf2")
                    setParam (slotParam (sl, "src"), (float) kit.sf2Choice (sl));
                else if (const int c = kit.choiceFor (sl, library.indexOf (ids[sl])); c >= 0)
                    setParam (slotParam (sl, "src"), (float) c);
            }

        if (sf2Path.isNotEmpty())
        {
            juce::String err;
            if (openSf2 (juce::File (sf2Path), err))
            {
                const int idx = sf2File->findPreset (sf2Bank, sf2Prog);
                selectSf2Preset (idx >= 0 ? idx : 0, false, juce::MessageManager::getInstanceWithoutCreating() != nullptr);
            }
        }
    }
}

juce::AudioProcessorEditor* NightshiftProcessor::createEditor()
{
    return new NightshiftEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NightshiftProcessor();
}
