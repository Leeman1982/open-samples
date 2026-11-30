// Offline test: loads every sample, renders grooves through the real processor to WAV,
// checks levels / NaNs / CPU, and snapshots each editor page to PNG.
//
//   NsRenderTest <outDir>
#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
constexpr double sr = 48000.0;
constexpr int block = 256;

struct Stats { float peak = 0.0f; bool nan = false; double cpuRatio = 0.0; };

Stats renderToFile (NightshiftProcessor& proc, double seconds, const juce::File& file,
                    std::function<void (juce::MidiBuffer&, int64_t)> midiFn = {})
{
    proc.engine.reset();
    const int total = (int) (seconds * sr);
    juce::AudioBuffer<float> out (2, total);
    out.clear();
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    Stats st;
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = juce::jmin (block, total - pos);
        buf.setSize (2, n, false, false, true);
        buf.clear();
        midi.clear();
        if (midiFn) midiFn (midi, pos);
        proc.processBlock (buf, midi);
        for (int ch = 0; ch < 2; ++ch)
        {
            out.copyFrom (ch, pos, buf, ch, 0, n);
            for (int i = 0; i < n; ++i)
                if (! std::isfinite (buf.getSample (ch, i))) st.nan = true;
        }
    }
    const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
    st.cpuRatio = ms / (seconds * 1000.0);
    st.peak = out.getMagnitude (0, total);

    file.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os (file.createOutputStream().release());
    if (auto* w = wav.createWriterFor (os.get(), sr, 2, 24, {}, 0))
    {
        os.release();
        std::unique_ptr<juce::AudioFormatWriter> writer (w);
        writer->writeFromAudioSampleBuffer (out, 0, total);
    }
    return st;
}

int findGroove (NightshiftProcessor& proc, const juce::String& style, const juce::String& name)
{
    const auto& gs = proc.grooves.getGrooves();
    for (size_t i = 0; i < gs.size(); ++i)
        if (gs[i].styleId == style && gs[i].name == name)
            return (int) i;
    return -1;
}

struct FakeHost : juce::AudioPlayHead
{
    bool playing = true;
    double ppq = 0.0, bpm = 100.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setIsPlaying (playing);
        p.setBpm (bpm);
        p.setPpqPosition (ppq);
        return p;
    }
};

int countHits (NightshiftProcessor& proc, FakeHost& host, int blocks)
{
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    int hits = 0;
    for (int i = 0; i < blocks; ++i)
    {
        buf.clear();
        proc.processBlock (buf, midi);
        for (auto& f : proc.padFlash)
            if (f.exchange (0.0f) > 0.0f) ++hits;
        if (host.playing)
            host.ppq += block / sr * host.bpm / 60.0;
    }
    return hits;
}

void snapshot (juce::Component& c, const juce::File& f)
{
    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat png;
    png.writeImageToStream (img, os);
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File outDir (argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1])
                                      : juce::File::getCurrentWorkingDirectory().getChildFile ("render-out"));
    outDir.createDirectory();

    auto proc = std::make_unique<NightshiftProcessor>();
    const auto tLoad = juce::Time::getMillisecondCounterHiRes();
    proc->library.loadAllNow();
    std::cout << "samples loaded: " << proc->library.getNumSources() << " sources, "
              << proc->library.getLoadedBytes() / 1048576 << " MB RAM, "
              << (int) (juce::Time::getMillisecondCounterHiRes() - tLoad) << " ms\n";
    std::cout << "grooves: " << proc->grooves.getNumGrooves() << " in " << proc->grooves.getStyles().size() << " styles\n";

    int failures = 0;
    for (int i = 0; i < proc->library.getNumSources(); ++i)
    {
        const auto& s = proc->library.getSource (i);
        if (! s.ready.load() || s.layers.empty() || s.layers[0].rr.empty() || s.layers[0].rr[0].mics.empty())
        {
            std::cout << "  SOURCE FAILED: " << s.id << "\n";
            ++failures;
        }
    }

    proc->setRateAndBufferSizeDetails (sr, block);
    proc->prepareToPlay (sr, block);

    // 1) every pad, loud then soft
    {
        auto st = renderToFile (*proc, ns::numSlots * 0.9 + 2.0, outDir.getChildFile ("pads_all.wav"),
                                [] (juce::MidiBuffer& m, int64_t pos)
                                {
                                    for (int s = 0; s < ns::numSlots; ++s)
                                    {
                                        const int64_t t1 = (int64_t) (s * 0.9 * sr), t2 = t1 + (int64_t) (0.45 * sr);
                                        if (t1 >= pos && t1 < pos + block)
                                            m.addEvent (juce::MidiMessage::noteOn (10, ns::slotDefs[s].note, (juce::uint8) 120), (int) (t1 - pos));
                                        if (t2 >= pos && t2 < pos + block)
                                            m.addEvent (juce::MidiMessage::noteOn (10, ns::slotDefs[s].note, (juce::uint8) 45), (int) (t2 - pos));
                                    }
                                });
        std::cout << "pads_all.wav peak " << juce::Decibels::gainToDecibels (st.peak) << " dB" << (st.nan ? " NAN!" : "") << "\n";
        if (st.nan || st.peak < 0.01f) ++failures;
    }

    // 2) grooves through different kits
    struct Job { const char* style; const char* groove; int kit; const char* file; double bars; };
    const Job jobs[] = {
        { "grunge",    "VERSE A + FILL",  0, "demo_grunge_catalina.wav",   4 },
        { "grunge",    "CHORUS A + FILL", 1, "demo_grunge_dead.wav",       4 },
        { "postpunk",  "VERSE B + FILL",  0, "demo_postpunk_toms.wav",     4 },
        { "dancepunk", "CHORUS A",        2, "demo_dancepunk_linn.wav",    4 },
        { "garage",    "CHORUS B + FILL", 4, "demo_garage_trashcan.wav",   4 },
        { "funkrock",  "VERSE A VAR",     3, "demo_funk_hybrid.wav",       4 },
        { "shuffle",   "CHORUS A + FILL", 0, "demo_shuffle.wav",           4 },
        { "math78",    "VERSE A + FILL",  5, "demo_math78_frame.wav",      4 },
        { "dreampop",  "CHORUS B",        6, "demo_dreampop_lofi.wav",     4 },
        { "punk",      "VERSE B",         0, "demo_punk.wav",              4 },
    };
    proc->setParam ("g_sync", 1.0f);   // FREE: own tempo, no host
    proc->setParam ("g_loop", 1.0f);
    for (const auto& j : jobs)
    {
        const int gi = findGroove (*proc, j.style, j.groove);
        if (gi < 0)
        {
            std::cout << "  missing groove " << j.style << " / " << j.groove << "\n";
            ++failures;
            continue;
        }
        const auto& g = proc->grooves.getGrooves()[(size_t) gi];
        proc->applyKitPreset (j.kit);
        proc->setParam ("fx_age", j.kit == 6 ? 0.45f : 0.0f);
        proc->setParam ("fx_drive", j.kit == 6 ? 0.35f : 0.0f);
        proc->selectGroove (gi, true);
        const double secs = (g.lenQn * 60.0 / g.bpm) * std::ceil (j.bars / g.bars) + 2.5;
        auto st = renderToFile (*proc, secs, outDir.getChildFile (j.file));
        std::cout << j.file << "  [" << NightshiftProcessor::kitPresets()[(size_t) j.kit].name << "] peak "
                  << juce::Decibels::gainToDecibels (st.peak) << " dB, cpu " << st.cpuRatio * 100.0 << "% of realtime"
                  << (st.nan ? " NAN!" : "") << "\n";
        if (st.nan || st.peak < 0.01f) ++failures;
        proc->setParam ("g_play", 0.0f);
    }
    proc->applyKitPreset (0);
    proc->setParam ("fx_age", 0.0f);
    proc->setParam ("fx_drive", 0.0f);

    // 3) MIDI export round trip
    {
        const auto f = proc->writeGrooveForDrag (findGroove (*proc, "grunge", "VERSE A"));
        juce::MidiFile mf;
        juce::FileInputStream in (f);
        const bool ok = in.openedOk() && mf.readFrom (in) && mf.getNumTracks() == 1 && mf.getTrack (0)->getNumEvents() > 10;
        std::cout << "drag export: " << f.getFileName() << (ok ? " OK" : " FAILED") << "\n";
        if (! ok) ++failures;
    }

    // 4) state round trip
    {
        proc->setParam ("fx_drive", 0.42f);
        juce::MemoryBlock mb;
        proc->getStateInformation (mb);
        proc->setParam ("fx_drive", 0.0f);
        proc->setStateInformation (mb.getData(), (int) mb.getSize());
        const bool ok = std::abs (proc->getParam ("fx_drive") - 0.42f) < 0.01f;
        std::cout << "state round trip: " << (ok ? "OK" : "FAILED") << "\n";
        if (! ok) ++failures;
        proc->setParam ("fx_drive", 0.0f);
    }

    // 5) host transport: follows DAW play, goes quiet on DAW stop, previews again on PLAY
    {
        FakeHost host;
        proc->setPlayHead (&host);
        proc->setParam ("g_sync", 0.0f);
        proc->selectGroove (findGroove (*proc, "altrock", "VERSE A"), true);
        for (auto& f : proc->padFlash)
            f = 0.0f;
        const int playingHits = countHits (*proc, host, 400);
        host.playing = false;
        countHits (*proc, host, 2);
        const int stoppedHits = countHits (*proc, host, 400);
        proc->player.restart();
        const int previewHits = countHits (*proc, host, 400);
        const bool ok = playingHits > 10 && stoppedHits == 0 && previewHits > 10;
        std::cout << "host sync: playing " << playingHits << " hits, stopped " << stoppedHits << ", preview "
                  << previewHits << (ok ? " OK" : " FAILED") << "\n";
        if (! ok) ++failures;
        proc->setParam ("g_play", 0.0f);
        proc->setPlayHead (nullptr);
    }

    // 6) UI snapshots
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc->createEditorAndMakeActive());
        auto* e = dynamic_cast<NightshiftEditor*> (ed.get());
        e->setSize (NightshiftEditor::baseW, NightshiftEditor::baseH);
        snapshot (*e, outDir.getChildFile ("ui_00_splash.png"));
        e->dismissSplash();

        // play a groove so pads, meters and the step row are alive
        proc->selectGroove (findGroove (*proc, "grunge", "CHORUS A"), true);
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        auto pump = [&] (int blocks)
        {
            for (int i = 0; i < blocks; ++i)
            {
                buf.clear();
                proc->processBlock (buf, midi);
            }
        };
        const char* names[] = { "kit", "mix", "groove", "fx", "sys" };
        for (int p = 0; p < 5; ++p)
        {
            e->showPage (p);
            if (p == 0) e->selectPad (1);
            pump (190 + p * 7);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (120);
            snapshot (*e, outDir.getChildFile ("ui_0" + juce::String (p + 1) + "_" + names[p] + ".png"));
        }
        proc->setParam ("g_play", 0.0f);
        ed.reset();
    }

    std::cout << (failures == 0 ? "ALL OK" : "FAILURES: " + std::to_string (failures)) << "\n";
    proc.reset();
    return failures == 0 ? 0 : 1;
}
