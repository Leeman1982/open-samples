# Nightshift 84 Drummer

A drum sampler and groove-player plugin (VST3, AU, Standalone) in the Nightshift 84 look:
a red/orange pixel LCD, K1–K8 encoder slots and a step row. Version 0.2 includes **every drum
and percussion source in the [Open Samples](../README.MD) library** (199 sounds) and loads
**SoundFont 2 (.sf2) drum kits**. Its groove library has 695 MIDI files across 21 alternative
and underground styles.

![Groove page](docs/screenshots/ui_03_groove.png)

| Kit | SF2 kit | Mix | FX | System | Boot |
|---|---|---|---|---|---|
| ![](docs/screenshots/ui_01_kit.png) | ![](docs/screenshots/ui_06_kit_sf2.png) | ![](docs/screenshots/ui_02_mix.png) | ![](docs/screenshots/ui_04_fx.png) | ![](docs/screenshots/ui_05_sys.png) | ![](docs/screenshots/ui_00_splash.png) |

There are rendered audio demos in [`Demos/`](Demos). The plugin's own engine made them offline.

## Features

- **24 pads.** Kick, snare, rimshot, cross-stick, clap, 3 hi-hat articulations, 3 toms,
  3 crashes, ride, bell, china, splash, cowbell, shaker, 2 congas, sticks and a cymbal swell.
- **199 sounds from every drum source in the repo.** You can put any compatible sound on any pad
  to build a hybrid kit. Click the SOUND slot (K1) to open a menu grouped by source.
  - **Catalina**: a Gretsch Catalina Maple kit recorded with **8 mics** (kick, snare, 3 toms,
    hat, overhead pair). Each hit plays all 8 mics, so you get real bleed and a real mixer.
  - **Marching**: snare center, edge, rimshot, click, flam, buzz, backstick and sticks, with
    **6 velocity layers × 4 round robins**. Decoded from the repo's Kontakt `.ncw` files.
  - **Tenors**: 5 marching tenor drums with 6 velocity layers × 3 round robins.
  - **Linn**: LinnDrum hits, pulled out of the repo's Battery kit.
  - **Drum-machine and rompler patches**: the Korg X5DR kits (Wild Drums, Rap Tool Kit,
    Ultra Perc, Stick Split), Korg M1 (Drum 3, Block, Metal Hit), Kawai K1R (Kick Bass,
    Heavy Hitter) and the Roland JV-2080 drum patches (synth drum, taiko, toms, 808 cowbell,
    agogo, woodblock, gong, cymbals and more).
  - **Bonkers**: one-shots sliced from the BonkersBeat drum-machine stems.
  - **Tuned toms and taiko**: one-shots sliced from the loops.
  - **Bucket, adufe, rototoms, cymbal swell, cuica, cardboard whacker, glass bowl and metronome click.**
- **SoundFont 2 support.** Press **SF2** on the KIT page to load a `.sf2`. Drum banks are listed
  first. Each pad plays the matching General MIDI note from the font. Notes that no pad uses
  still play through the font (**SF2 THRU**). The plugin supports:
  - velocity layers, stereo L/R zones, exclusive-class choke and looped samples
  - the volume envelope and 24-bit (`sm24`) samples
  - **SF2 KIT** as an option in every pad's sound list, so you can mix SF2 and built-in sounds

  Your project remembers the file and the preset.
- **14 kit presets.** Catalina, Catalina Dead, Linn 84, Hybrid, Trash Can, Frame & Roto,
  Lo-Fi Linn, Marching, X5 Machine, Rompler 90, Bonkers, Taiko, Junkyard and SF2 Kit.
- **On-demand loading.** Only the sounds on your pads are decoded. The default kit uses about
  120 MB of RAM; all 199 sounds would use about 280 MB.
- **Per-pad controls.** Sound, level, pan, tune (±12 semitones), decay, velocity sensitivity,
  variation, and the MIDI note (learnable).
- **9-bus mixer.** Kick, snare, 3 toms, hat, overheads, percussion and room. Each bus has level, pan,
  mute, solo and room send. Each bus can also go to its own **stereo aux output (Out 2–9)** for
  multitrack mixing in your DAW.
- **Master FX.** Glue compressor, drive, "age" (a tape-style darkening filter), stereo width,
  an algorithmic room and output gain.
- **Groove player.**
  - It follows the DAW's tempo and transport, or runs at the groove's own tempo (FREE).
  - Groove controls: swing, humanize, dynamics, ghost-note level, push/lay-back (±30 ms) and half/double feel.
  - **DRAG MIDI** exports the groove as you hear it (including swing, feel and dynamics) to your DAW.
  - **SYS → EXPORT ALL MIDI** writes the whole library to `Documents/Nightshift 84 Drummer/Grooves`.
- **Velocity curve and MIDI map.** The MIDI map uses General MIDI by default, with learn and reset.

### Groove library

There are 21 styles, each with about 33 grooves:

| | | |
|---|---|---|
| Grunge (92) | Alt Rock (118) | Indie Rock (126) |
| Post-Punk (148) | Punk (182) | Garage (138) |
| Surf (160) | Dream Pop (84) | Shoegaze (104) |
| Psych Rock (112) | Stoner / Doom (72) | Motorik (136) |
| Dance Punk (124) | Funk Rock (100) | Math Rock 7/8 (140) |
| Math Rock 5/4 (120) | 6/8 Ballad | Shuffle Rock (128) |
| Hardcore (176) | Slowcore (70) | Noise Rock (116) |

Each style is a song kit:
- **Intros:** count-in, toms and build.
- **Verses:** 3 grooves, each with a variation and a "+ fill" version, plus a cross-stick verse.
- **Pre-choruses:** build and toms.
- **Choruses:** 3 grooves, each with a variation and a "+ fill" version.
- **Bridges:** half-time and toms.
- **Fills:** 5.
- **Endings:** 2.

The plain `.mid` files are in [`Content/grooves/`](Content/grooves). They use the GM drum map on channel 10.

## Install

Builds come from GitHub Actions. Open the **Actions** tab, choose **Nightshift Drummer**, pick the
latest run, and download the artifact for your OS.

| OS | Where to put it |
|---|---|
| Windows | `Nightshift 84 Drummer.vst3` → `C:\Program Files\Common Files\VST3\` |
| macOS | `.vst3` → `~/Library/Audio/Plug-Ins/VST3/`, `.component` → `~/Library/Audio/Plug-Ins/Components/` |
| Linux | `.vst3` → `~/.vst3/` |

The macOS builds are only ad-hoc signed, so Gatekeeper will block them. To clear the quarantine flag, run:

```
xattr -cr ~/Library/Audio/Plug-Ins/VST3/"Nightshift 84 Drummer.vst3"
xattr -cr ~/Library/Audio/Plug-Ins/Components/"Nightshift 84 Drummer.component"
```

All the samples are compiled into the plugin, so there is no separate content folder to install.
The binary is about 70 MB. SoundFonts are loaded from wherever you keep them.

## Build from source

```
cmake -S NightshiftDrummer -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target NightshiftDrummer_VST3 NightshiftDrummer_Standalone
# macOS also: --target NightshiftDrummer_AU
```

CMake fetches JUCE 8 (tag `8.0.17-security`) itself. On Linux you also need these packages:
`libasound2-dev libxrandr-dev libxinerama-dev libxcursor-dev libfreetype-dev libfontconfig1-dev libgl1-mesa-dev`.

The offline test builds with `-DNS_BUILD_TESTS=ON`. It checks:
- on-demand loading, and that every sample loads
- the demo renders (NaNs, levels, CPU load)
- the MIDI drag export, state save/restore and DAW-transport sync
- SF2 loading against a generated test font with known contents: velocity layers, stereo
  pans, exclusive choke, the loop ending, the pad note map, THRU and restoring the SF2 in a fresh instance

It also saves a screenshot of every page. To run it:

```
python3 NightshiftDrummer/tests/make_test_sf2.py ns_test.sf2
xvfb-run ./build/NsRenderTest_artefacts/Release/NsRenderTest out ns_test.sf2 [any_real_font.sf2]
```

### Regenerating content

```
python3 NightshiftDrummer/tools/build_content.py     # repo WAV/NCW/Battery -> Content/samples/*.flac + library.json (needs numpy, ffmpeg)
python3 NightshiftDrummer/tools/generate_grooves.py  # -> Content/grooves/*.mid, index.json, grooves.zip
```

To add or change grooves, edit the pattern strings in `generate_grooves.py`. Each style is a few
lines of `K=`, `S=` and `H=` step strings.

## Limitations

- **The acoustic kit has one velocity layer and one take for each articulation.** That is all the
  Gretsch recording contains. To make up for it, the plugin shapes dynamics with a velocity-tracked
  gain and low-pass, and varies each hit with small random pitch, level and tone changes. That
  stops the machine-gun effect, but it is not the same as 15+ real layers × 5 round robins.
  Bucket, Adufe, Roto and Swell do have real layers.
- **The room is synthetic.** The source has no room mics, so ROOM is an algorithmic reverb fed by
  a send from each bus.
- **The grooves are programmed, not performed.** They are hand-written patterns. A rule set
  expands them (variations, fills) and humanizes them (limb timing, jitter, velocity). They are
  musical and consistent, but they do not have the feel of a live drummer's MIDI.
- **The LinnDrum labels are a best guess.** The Battery file only stores numbered samples, so the
  pad labels come from spectral analysis. They might not match the original panel names.
- **Rompler and loop slices are sorted into families by a guess.** The X5DR, M1, JV-2080 and loop
  files have no note or instrument metadata. The importer slices them by their recording grid or by
  onsets, then guesses kick/snare/tom/hat/cymbal/percussion from the audio. Their names are numbers
  (`X5 WILD 03`), and some guesses will be wrong: a long boomy kick filed as a tom, for example.
  All of them are still available to every pad of the guessed family.
- **The marching sounds use one mic (the top close mic).** The library has 4 mic perspectives, but I
  couldn't prove that the files with the same number on different mics are the same stroke.
  Layering different strokes would flam, so only one perspective is used.
- **There are few taiko slices.** The taiko loops are dense ensemble playing, so only one clean hit
  could be sliced out. The JV-2080 taiko patch adds three more.
- **Not imported:** the orchestra hits, pads and drones in the synth folders, the RunicRiser FX,
  and the full-mix 2beat loop. They aren't drum hits, or they duplicate the Catalina kit.
- **SF2 support is a drum player, not a full SoundFont synth.** It skips modulators, the filter,
  LFOs, the modulation envelope, chorus and reverb sends. Note-offs are ignored, as drums usually are.
  Zones that sustain until a note-off get a fixed gate of at least 250 ms, then their release.
  Attenuation uses the common EMU 0.4 scaling. Each loaded kit is levelled so its loudest zone
  peaks at −10 dBFS.
- **Older projects:** v0.1 projects saved pad sounds by list position, and those lists grew in v0.2,
  so a v0.1 project may reopen with different sounds on some pads. From v0.2 on, sounds are also
  saved by ID.
- **Not yet tested in a DAW.** The test only proves that the engine, the UI and the VST3 build work
  on Linux. Run [pluginval](https://github.com/Tracktion/pluginval) on your own machine and try the
  plugin in your DAW before you rely on it.

## Licences

- **Samples:** Open Samples Permissive Use Public License. You may use them in music, but you may
  **not resell them, either as they are or repackaged as a sampler instrument.** This plugin is for
  personal and free use. If you ever want to sell it, re-record the kits first.
- **JUCE 8:** dual licensed under AGPLv3 or the JUCE commercial licence (the Starter tier is free
  under its revenue cap). If you distribute builds, follow one of the two.
- **Fonts:** VT323 and Jersey 10, under the SIL Open Font License 1.1 (see `Resources/fonts/`).
- **Code and grooves in this folder:** there is no licence file yet. Add one before you share them.
