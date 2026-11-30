#include "Pages.h"
#include "../PluginProcessor.h"

namespace ns::ui
{
//==============================================================================
Page::Page (NightshiftProcessor& p, juce::String t, juce::String tg, int d)
    : proc (p), title (std::move (t)), tagText (std::move (tg)), dotIndex (d)
{
}

void Page::makeKSlots()
{
    for (int i = 0; i < 8; ++i)
    {
        k[(size_t) i] = std::make_unique<KSlot> (i + 1);
        k[(size_t) i]->onTouch = [this] (const juce::String& l, const juce::String& v) { if (onTouch) onTouch (l, v); };
        addAndMakeVisible (*k[(size_t) i]);
    }
}

void Page::layoutKGrid (juce::Rectangle<int> area, int rows)
{
    const int w = area.getWidth() / 4;
    const int h = area.getHeight() / rows;
    for (int i = 0; i < 8; ++i)
    {
        auto& s = *k[(size_t) i];
        s.setVisible (i < rows * 4);
        s.setBounds (area.getX() + (i % 4) * w, area.getY() + (i / 4) * h, w, h);
    }
}

void Page::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (col::screen);
    g.fillRect (r);
    frame (g, r, col::grid);

    text (g, "> " + promptText(), { 12.0f, 4.0f, r.getWidth() - 24.0f, 26.0f }, col::red, 26.0f);
    g.setColour (col::red);
    g.setFont (pixel (66.0f));
    g.drawFittedText (title.toUpperCase(), juce::Rectangle<int> (12, 26, (int) r.getWidth() - 140, 62),
                      juce::Justification::centredLeft, 1, 0.6f);
    tag (g, tagText, { r.getWidth() - 110.0f, 42.0f, 96.0f, 26.0f });
    dots (g, { 12.0f, 92.0f, r.getWidth() - 24.0f, 12.0f }, dotIndex, 5);
}

//==============================================================================
KitPage::KitPage (NightshiftProcessor& p) : Page (p, "SNARE", "KIT", 0)
{
    makeKSlots();
    addAndMakeVisible (prevKit);
    addAndMakeVisible (nextKit);
    addAndMakeVisible (sf2Button);
    prevKit.textHeight = nextKit.textHeight = sf2Button.textHeight = 26.0f;
    prevKit.onClick = [this] { proc.applyKitPreset (proc.getKitPreset() - 1); repaint(); };
    nextKit.onClick = [this] { proc.applyKitPreset (proc.getKitPreset() + 1); repaint(); };
    sf2Button.onClick = [this] { showSf2Menu(); };
    sf2Button.setTooltip ("Load a SoundFont (.sf2) drum kit");
    setSlot (1);
}

void KitPage::showSoundMenu()
{
    const auto& cands = proc.kit.candidates[(size_t) slot];
    const int current = (int) proc.getParam (slotParam (slot, "src"));
    juce::PopupMenu menu;
    menu.addSectionHeader (juce::String (slotDefs[slot].name) + " SOUND");
    for (const auto& kitName : proc.library.getKits())
    {
        juce::PopupMenu sub;
        bool any = false, ticked = false;
        for (size_t c = 0; c < cands.size(); ++c)
        {
            const auto& src = proc.library.getSource (cands[c]);
            if (src.kit != kitName)
                continue;
            sub.addItem ((int) c + 1, src.name, true, (int) c == current);
            any = true;
            ticked = ticked || (int) c == current;
        }
        if (any)
            menu.addSubMenu (kitName, sub, true, nullptr, ticked);
    }
    menu.addSeparator();
    auto sf2 = proc.getSf2Kit();
    const int sf2Choice = proc.kit.sf2Choice (slot);
    menu.addItem (sf2Choice + 1, sf2 != nullptr ? "SF2: " + sf2->presetName : juce::String ("SF2 KIT (LOAD A FILE FIRST)"),
                  sf2 != nullptr, current == sf2Choice);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (k[0].get()),
                        [this, safe = juce::Component::SafePointer<KitPage> (this)] (int r)
                        {
                            if (safe == nullptr || r <= 0)
                                return;
                            proc.setParam (slotParam (slot, "src"), (float) (r - 1));
                            proc.auditionPad (slot, 110);
                            repaint();
                        });
}

void KitPage::showSf2Menu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("SOUNDFONT");
    menu.addItem (1, "LOAD SF2 FILE...");
    if (const auto* f = proc.getSf2File())
    {
        juce::PopupMenu presets;
        const auto& list = f->getPresets();
        for (size_t i = 0; i < list.size() && i < 500; ++i)
            presets.addItem (100 + (int) i,
                             juce::String (list[i].bank) + ":" + juce::String (list[i].program).paddedLeft ('0', 3) + "  " + list[i].name,
                             true, (int) i == proc.getSf2PresetIndex());
        menu.addSubMenu ("PRESET (" + f->getFile().getFileName() + ")", presets);
        menu.addItem (2, "USE SF2 ON ALL PADS", proc.getSf2Kit() != nullptr);
    }
    menu.addItem (3, "SF2 PLAYS NOTES WITHOUT A PAD", true, proc.getParam ("sf2_thru") > 0.5f);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&sf2Button),
                        [this, safe = juce::Component::SafePointer<KitPage> (this)] (int r)
                        {
                            if (safe == nullptr || r <= 0)
                                return;
                            if (r == 1) loadSf2File();
                            else if (r == 2) proc.applySf2ToAllPads();
                            else if (r == 3) proc.setParam ("sf2_thru", proc.getParam ("sf2_thru") > 0.5f ? 0.0f : 1.0f);
                            else if (r >= 100) proc.selectSf2Preset (r - 100, true);
                            if (onStatus) onStatus (proc.getSf2Status());
                            repaint();
                        });
}

void KitPage::loadSf2File()
{
    chooser = std::make_unique<juce::FileChooser> ("Load a SoundFont drum kit",
                                                   juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.sf2");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, safe = juce::Component::SafePointer<KitPage> (this)] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr)
                                  return;
                              const auto f = fc.getResult();
                              if (! f.existsAsFile())
                                  return;
                              juce::String err;
                              if (proc.openSf2 (f, err))
                                  proc.selectSf2Preset (0, true);   // drum banks are listed first
                              if (onStatus) onStatus (proc.getSf2Status());
                              repaint();
                          });
}

juce::String KitPage::promptText() const
{
    return "DRUMS  " + juce::String (NightshiftProcessor::kitPresets()[(size_t) proc.getKitPreset()].name);
}

void KitPage::setSlot (int s)
{
    slot = juce::jlimit (0, numSlots - 1, s);
    title = slotDefs[slot].name;
    auto prm = [this] (const char* w) { return proc.state.getParameter (slotParam (slot, w)); };
    k[0]->bind (prm ("src"), "SOUND");
    k[0]->onClick = [this] { showSoundMenu(); };
    k[1]->bind (prm ("lvl"), "LEVEL");
    k[2]->bind (prm ("pan"), "PAN");
    k[2]->bipolar = true;
    k[3]->bind (prm ("tune"), "TUNE");
    k[3]->bipolar = true;
    k[4]->bind (prm ("dcy"), "DECAY");
    k[5]->bind (prm ("vel"), "VEL SENS");
    k[6]->bind (prm ("vary"), "VARIATION");

    const int sl = slot;
    k[7]->bindCustom (
        "MIDI NOTE",
        [this, sl] { const int n = proc.noteForSlot (sl); return n < 0 ? 0.0f : (float) n / 127.0f; },
        [this, sl] (float v)
        {
            const int nn = juce::jlimit (0, 127, (int) std::round (v * 127.0f));
            const int old = proc.noteForSlot (sl);
            if (nn == old)
                return;
            if (old >= 0)
                proc.noteMap[(size_t) old] = -1;
            proc.noteMap[(size_t) nn] = sl;
        },
        [this, sl] { const int n = proc.noteForSlot (sl); return n < 0 ? juce::String ("--") : noteName (n) + " " + juce::String (n); },
        128, (float) slotDefs[sl].note / 127.0f);
    repaint();
}

void KitPage::resized()
{
    auto c = content();
    kitRow = c.removeFromTop (34);
    auto br = kitRow;
    nextKit.setBounds (br.removeFromRight (44).reduced (2));
    prevKit.setBounds (br.removeFromRight (44).reduced (2));
    sf2Button.setBounds (br.removeFromRight (64).reduced (2));
    c.removeFromTop (8);
    layoutKGrid (c.removeFromTop (206), 2);
    c.removeFromTop (10);
    info = c;
}

void KitPage::paint (juce::Graphics& g)
{
    Page::paint (g);
    const auto& presets = NightshiftProcessor::kitPresets();
    auto kr = kitRow.toFloat().withTrimmedRight (162.0f);
    frame (g, kitRow.toFloat().withTrimmedRight (158.0f), col::grid);
    text (g, "KIT", kr.reduced (8.0f, 0.0f), col::redDim, 24.0f);
    juce::String kitName = presets[(size_t) proc.getKitPreset()].name;
    if (kitName == "SF2 KIT")
        if (auto sk = proc.getSf2Kit())
            kitName = "SF2 " + sk->presetName.toUpperCase();
    text (g, kitName, kr.withTrimmedLeft (56.0f).withTrimmedRight (50.0f), col::amber, 30.0f);
    text (g, juce::String (proc.getKitPreset() + 1) + "/" + juce::String ((int) presets.size()), kr.reduced (8.0f, 0.0f),
          col::redDim, 22.0f, juce::Justification::centredRight);

    auto r = info.toFloat();
    const auto* src = proc.sourceFor (slot);
    const int note = proc.noteForSlot (slot);
    auto line = [&] (const juce::String& s, juce::Colour c)
    {
        text (g, s, r.removeFromTop (24.0f), c, 24.0f);
    };
    if (proc.slotUsesSf2 (slot) && src == nullptr)
    {
        auto sk = proc.getSf2Kit();
        line (sk == nullptr ? juce::String ("> SF2 KIT - NO SOUNDFONT LOADED (SF2 BUTTON)")
                            : "> " + sk->displayName().toUpperCase() + " HAS NO NOTE FOR THIS PAD", col::red);
        line ("> TRIED NOTES " + juce::String (slotDefs[slot].sf2Notes), col::red);
    }
    else if (src != nullptr)
    {
        line ("> " + src->desc.toUpperCase(), col::red);
        const int rrTotal = src->totalHits();
        line ("> " + juce::String ((int) src->layerVel.size()) + " VEL LAYER" + (src->layerVel.size() > 1 ? "S" : "")
                  + "  " + juce::String (rrTotal) + " HIT" + (rrTotal > 1 ? "S" : "")
                  + (src->multimic ? "  8 MICS > BUSES" : "  > " + juce::String (busNames[slotDefs[slot].bus]) + " BUS")
                  + (src->ready.load() ? "" : "  LOADING.."),
              col::red);
    }
    line ("> MIDI IN " + (note >= 0 ? noteName (note) + " (" + juce::String (note) + ")" : juce::String ("NONE"))
              + "   GM " + juce::String (slotDefs[slot].note),
          col::redDim);
    line ("> CLICK PADS TO PLAY  -  DRAG K SLOTS  -  DBL CLICK RESETS", col::redDim);
}

void KitPage::refresh()
{
    // keep "LOADING.." / SF2 status lines current
    if (++refreshTick % 10 == 0)
        repaint (info);
}

//==============================================================================
GroovePage::GroovePage (NightshiftProcessor& p) : Page (p, "GROOVES", "SEQ", 2)
{
    makeKSlots();
    auto prm = [this] (const char* id) { return proc.state.getParameter (id); };
    k[0]->bind (prm ("g_swing"), "SWING");
    k[1]->bind (prm ("g_human"), "HUMANIZE");
    k[2]->bind (prm ("g_dyn"), "DYNAMICS");
    k[3]->bind (prm ("g_ghost"), "GHOSTS");
    k[4]->bind (prm ("g_push"), "PUSH");
    k[4]->bipolar = true;
    k[5]->bind (prm ("g_feel"), "FEEL");
    k[6]->bind (prm ("g_sync"), "SYNC");
    k[7]->bind (prm ("g_loop"), "LOOP");

    styles.header = "STYLE";
    styles.numRows = [this] { return (int) proc.grooves.getStyles().size(); };
    styles.rowText = [this] (int r) { return proc.grooves.getStyles()[(size_t) r].name; };
    styles.rowRight = [this] (int r) { return juce::String ((int) proc.grooves.getStyles()[(size_t) r].bpm); };
    styles.onClick = [this] (int r, bool)
    {
        style = r;
        const auto& list = currentStyleGrooves();
        const int cur = (int) proc.getParam ("g_index");
        int sel = -1;
        for (size_t i = 0; i < list.size(); ++i)
            if (list[i] == cur) sel = (int) i;
        grooves.setSelected (sel, true);
        grooves.header = proc.grooves.getStyles()[(size_t) style].name;
        repaint();
    };

    grooves.header = "GROOVE";
    grooves.numRows = [this] { return (int) currentStyleGrooves().size(); };
    grooves.rowText = [this] (int r) { return proc.grooves.getGrooves()[(size_t) currentStyleGrooves()[(size_t) r]].name; };
    grooves.rowRight = [this] (int r)
    {
        const auto& g = proc.grooves.getGrooves()[(size_t) currentStyleGrooves()[(size_t) r]];
        return juce::String (g.bars) + " BAR";
    };
    grooves.onClick = [this] (int r, bool)
    {
        const int gi = currentStyleGrooves()[(size_t) r];
        proc.selectGroove (gi, true);
        lastIndex = gi;
        repaint();
    };

    for (auto* b : { &play, &restart, &prevGroove, &nextGroove })
    {
        addAndMakeVisible (*b);
        b->textHeight = 26.0f;
    }
    play.filledWhenOn = true;
    play.attach (*prm ("g_play"));
    restart.onClick = [this] { proc.player.restart(); };
    auto step = [this] (int d)
    {
        const int n = proc.grooves.getNumGrooves();
        const int gi = (((int) proc.getParam ("g_index") + d) % n + n) % n;
        proc.selectGroove (gi, proc.getParam ("g_play") > 0.5f);
        syncToSelection();
    };
    prevGroove.onClick = [step] { step (-1); };
    nextGroove.onClick = [step] { step (1); };

    addAndMakeVisible (styles);
    addAndMakeVisible (grooves);
    syncToSelection();
}

juce::String GroovePage::promptText() const
{
    return "GROOVES  " + juce::String (proc.grooves.getNumGrooves()) + " MIDI  "
           + juce::String ((int) proc.grooves.getStyles().size()) + " STYLES";
}

const std::vector<int>& GroovePage::currentStyleGrooves() const
{
    static const std::vector<int> empty;
    const auto& st = proc.grooves.getStyles();
    return st.empty() ? empty : st[(size_t) juce::jlimit (0, (int) st.size() - 1, style)].grooves;
}

void GroovePage::syncToSelection()
{
    const int gi = (int) proc.getParam ("g_index");
    lastIndex = gi;
    if (gi < 0 || gi >= proc.grooves.getNumGrooves())
        return;
    const auto& g = proc.grooves.getGrooves()[(size_t) gi];
    const auto& st = proc.grooves.getStyles();
    for (size_t s = 0; s < st.size(); ++s)
        if (st[s].id == g.styleId)
            style = (int) s;
    styles.setSelected (style, true);
    grooves.header = st[(size_t) style].name;
    const auto& list = currentStyleGrooves();
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i] == gi)
            grooves.setSelected ((int) i, true);
    repaint();
}

void GroovePage::resized()
{
    auto c = content();
    auto kArea = c.removeFromBottom (184);
    c.removeFromBottom (8);
    styles.setBounds (c.removeFromLeft (196));
    c.removeFromLeft (6);
    grooves.setBounds (c.removeFromLeft (300));
    c.removeFromLeft (6);
    infoArea = c;
    auto b = c.removeFromBottom (36);
    restart.setBounds (b.removeFromLeft (b.getWidth() / 3).reduced (2, 0));
    prevGroove.setBounds (b.removeFromLeft (b.getWidth() / 2).reduced (2, 0));
    nextGroove.setBounds (b.reduced (2, 0));
    c.removeFromBottom (6);
    play.setBounds (c.removeFromBottom (40).reduced (2, 0));
    layoutKGrid (kArea, 2);
}

void GroovePage::paint (juce::Graphics& g)
{
    Page::paint (g);
    const int gi = (int) proc.getParam ("g_index");
    if (gi < 0 || gi >= proc.grooves.getNumGrooves())
        return;
    const auto& gr = proc.grooves.getGrooves()[(size_t) gi];
    auto r = infoArea.toFloat();
    frame (g, r.withTrimmedBottom (88.0f), col::grid);
    r.reduce (8.0f, 4.0f);
    const bool hostSync = (int) proc.getParam ("g_sync") == 0;
    const double host = proc.hostBpm.load();
    const double bpm = hostSync && host > 1.0 ? host : gr.bpm;
    text (g, "TEMPO", r.removeFromTop (22.0f), col::redDim, 22.0f);
    text (g, (std::abs (bpm - std::round (bpm)) < 0.05 ? juce::String (juce::roundToInt (bpm)) : juce::String (bpm, 1)), r.removeFromTop (48.0f), col::orange, 56.0f);
    text (g, hostSync && host > 1.0 ? "HOST  (ORIG " + juce::String ((int) gr.bpm) + ")" : "GROOVE TEMPO",
          r.removeFromTop (20.0f), col::redDim, 20.0f);
    r.removeFromTop (6.0f);
    text (g, juce::String (gr.num) + "/" + juce::String (gr.den) + "  " + juce::String (gr.bars) + " BAR"
              + (gr.bars > 1 ? "S" : ""), r.removeFromTop (26.0f), col::orange, 26.0f);
    text (g, gr.section, r.removeFromTop (26.0f), col::red, 26.0f);
}

void GroovePage::refresh()
{
    if ((int) proc.getParam ("g_index") != lastIndex)
        syncToSelection();
}

//==============================================================================
MixPage::MixPage (NightshiftProcessor& p) : Page (p, "MIX", "MIX", 1)
{
    for (int b = 0; b < numBuses; ++b)
    {
        strips.push_back (std::make_unique<MixStrip> (p, b));
        strips.back()->onTouch = [this] (const juce::String& l, const juce::String& v) { if (onTouch) onTouch (l, v); };
        addAndMakeVisible (*strips.back());
    }
}

void MixPage::resized()
{
    auto c = content();
    const int w = c.getWidth() / numBuses;
    for (int b = 0; b < numBuses; ++b)
        strips[(size_t) b]->setBounds (c.getX() + b * w, c.getY(), w - 3, c.getHeight());
}

void MixPage::refresh()
{
    for (auto& s : strips)
        s->repaint();
}

//==============================================================================
FxPage::FxPage (NightshiftProcessor& p) : Page (p, "FX", "FX", 3)
{
    makeKSlots();
    auto prm = [this] (const juce::String& id) { return proc.state.getParameter (id); };
    k[0]->bind (prm ("fx_drive"), "DRIVE");
    k[1]->bind (prm ("fx_age"), "AGE");
    k[2]->bind (prm ("fx_comp"), "GLUE");
    k[3]->bind (prm ("fx_width"), "WIDTH");
    k[4]->bind (prm ("fx_rsize"), "ROOM SIZE");
    k[5]->bind (prm ("fx_rdamp"), "ROOM TONE");
    k[6]->bind (prm (busParam (busRoom, "lvl")), "ROOM LEVEL");
    k[7]->bind (prm ("fx_out"), "OUTPUT");
}

void FxPage::resized()
{
    auto c = content();
    layoutKGrid (c.removeFromTop (206), 2);
    c.removeFromTop (14);
    meterArea = c.removeFromTop (44);
    c.removeFromTop (10);
    notes = c;
}

void FxPage::paint (juce::Graphics& g)
{
    Page::paint (g);
    auto m = meterArea.toFloat();
    text (g, "OUT", m.removeFromLeft (60.0f), col::red, 30.0f);
    const float db = juce::Decibels::gainToDecibels (proc.engine.getMainMeter(), -60.0f);
    text (g, juce::String (db, 1) + "DB", m.removeFromRight (100.0f), col::amber, 26.0f, juce::Justification::centredRight);
    segBar (g, m.reduced (4.0f, 10.0f), (db + 60.0f) / 60.0f, 40, db > -1.0f ? col::red : col::orange);

    auto r = notes.toFloat();
    for (auto s : { "> CHAIN  BUSES > GLUE > DRIVE > AGE > WIDTH > OUT",
                    "> ROOM IS ALGORITHMIC - SENDS PER BUS ON THE MIX PAGE",
                    "> BUSES ROUTED TO AUX OUTS SKIP THE MASTER FX" })
        text (g, s, r.removeFromTop (24.0f), col::redDim, 24.0f);
}

//==============================================================================
SysPage::SysPage (NightshiftProcessor& p) : Page (p, "SYSTEM", "SYSTEM", 4)
{
    makeKSlots();
    k[0]->bind (proc.state.getParameter ("sys_velcurve"), "VEL CURVE");
    k[1]->bind (proc.state.getParameter ("sys_vary"), "VARIATION");
    k[2]->bind (proc.state.getParameter ("sf2_thru"), "SF2 THRU");

    map.header = "MIDI MAP";
    map.numRows = [] { return numSlots; };
    map.rowText = [] (int r) { return juce::String (slotDefs[r].name); };
    map.rowRight = [this] (int r)
    {
        const int n = proc.noteForSlot (r);
        return n < 0 ? juce::String ("--") : noteName (n) + " " + juce::String (n);
    };
    map.onClick = [this] (int r, bool)
    {
        if (learn.getToggleState())
            proc.learnSlot = r;
    };
    map.setSelected (0, false);
    addAndMakeVisible (map);

    for (auto* b : { &learn, &resetMap, &exportAll })
    {
        addAndMakeVisible (*b);
        b->textHeight = 24.0f;
    }
    learn.filledWhenOn = true;
    learn.onClick = [this]
    {
        proc.learnSlot = learn.getToggleState() ? juce::jmax (0, map.getSelected()) : -1;
        if (onStatus) onStatus (learn.getToggleState() ? "LEARN: HIT A NOTE FOR " + juce::String (slotDefs[juce::jmax (0, map.getSelected())].name)
                                                       : "LEARN OFF");
    };
    resetMap.onClick = [this]
    {
        proc.resetNoteMap();
        map.repaint();
        if (onStatus) onStatus ("MIDI MAP RESET TO GENERAL MIDI");
    };
    exportAll.onClick = [this]
    {
        juce::File folder;
        const int n = proc.exportAllGrooves (folder);
        if (onStatus) onStatus ("EXPORTED " + juce::String (n) + " MIDI FILES");
        folder.revealToUser();
    };
    lastLearned = proc.lastLearnedNote.load();
}

void SysPage::resized()
{
    auto c = content();
    auto top = c.removeFromTop (100);
    layoutKGrid (top, 1);
    c.removeFromTop (10);
    map.setBounds (c.removeFromLeft (300));
    c.removeFromLeft (12);
    auto b = c.removeFromTop (40);
    learn.setBounds (b.removeFromLeft (b.getWidth() / 2).reduced (2, 0));
    resetMap.setBounds (b.reduced (2, 0));
    c.removeFromTop (6);
    exportAll.setBounds (c.removeFromTop (40).reduced (2, 0));
    c.removeFromTop (10);
    infoArea = c;
}

void SysPage::paint (juce::Graphics& g)
{
    Page::paint (g);
    auto r = infoArea.toFloat();
    auto line = [&] (const juce::String& s, juce::Colour c) { text (g, s, r.removeFromTop (23.0f), c, 23.0f); };
    line ("> SOUNDS " + juce::String (proc.library.getNumSources()) + "  GROOVES " + juce::String (proc.grooves.getNumGrooves()), col::red);
    line ("> SAMPLE RAM " + juce::String (juce::roundToInt ((double) proc.library.getLoadedBytes() / 1048576.0)) + " MB  "
              + juce::String (proc.library.getLoadedCount()) + " SOUNDS LOADED"
              + (proc.library.getPendingCount() > 0 ? " (+" + juce::String (proc.library.getPendingCount()) + ")" : juce::String()), col::red);
    line ("> " + proc.getSf2Status().substring (0, 44), col::red);
    line ("> VOICES " + juce::String (proc.engine.getActiveVoices()) + "/" + juce::String (DrumEngine::maxVoices), col::red);
    r.removeFromTop (6.0f);
    line ("> SAMPLES  OPEN SAMPLES LIBRARY", col::redDim);
    line ("  FREE TO USE IN MUSIC - NO RESALE", col::redDim);
    line ("> FONTS  VT323 + JERSEY 10 (SIL OFL)", col::redDim);
    line ("> GROOVES  GENERAL MIDI DRUM MAP", col::redDim);
}

void SysPage::refresh()
{
    const int ln = proc.lastLearnedNote.load();
    if (ln != lastLearned)
    {
        lastLearned = ln;
        if (learn.getToggleState() && proc.learnSlot.load() < 0)
        {
            learn.setToggleState (false, juce::dontSendNotification);
            if (onStatus) onStatus ("MAPPED " + noteName (ln) + " (" + juce::String (ln) + ")");
        }
        map.repaint();
    }
    repaint (infoArea);
}
} // namespace ns::ui
