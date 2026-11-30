# Nightshift 84 Drummer

A drum sampler and groove-player plugin (VST3, AU, Standalone) in the Nightshift 84 look:
a red/orange pixel LCD, K1–K8 encoder slots and a step row. Its kits come from the
[Open Samples](../README.MD) library in this repo. Its groove library has 695 MIDI files
across 21 alternative and underground styles.

![Groove page](docs/screenshots/ui_03_groove.png)

| Kit | Mix | FX | System | Boot |
|---|---|---|---|---|
| ![](docs/screenshots/ui_01_kit.png) | ![](docs/screenshots/ui_02_mix.png) | ![](docs/screenshots/ui_04_fx.png) | ![](docs/screenshots/ui_05_sys.png) | ![](docs/screenshots/ui_00_splash.png) |

There are rendered audio demos in [`Demos/`](Demos). The plugin's own engine made them offline.

## Features

- **24 pads.** Kick, snare, rimshot, cross-stick, clap, 3 hi-hat articulations, 3 toms,
  3 crashes, ride, bell, china, splash, cowbell, shaker, 2 congas, sticks and a cymbal swell.
- **61 sounds from 6 sources.** You can put any compatible sound on any pad to build a hybrid kit:
  - **Catalina**: a Gretsch Catalina Maple kit recorded with **8 mics** (kick, snare, 3 toms,
    hat, overhead pair). Each hit plays all 8 mics, so you get real bleed and a real mixer.
  - **Linn**: LinnDrum hits, pulled out of the repo's Battery kit.
  - **Bucket**: an ABS-bucket trash kit with 3 velocity layers and up to 4 round robins.
  - **Adufe**: Portuguese frame drums in 3 sizes × open/slap/mute, with 5 velocity layers.
  - **Roto**: 3 rototoms with 4–5 round robins each.
  - **Swell**: a mallet cymbal swell with 6 velocity layers × 2 round robins.
- **7 kit presets.** Catalina, Catalina Dead, Linn 84, Hybrid, Trash Can, Frame & Roto and Lo-Fi Linn.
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
The binary is about 50 MB, and the plugin uses about 180 MB of RAM once it has loaded.

## Build from source

```
cmake -S NightshiftDrummer -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target NightshiftDrummer_VST3 NightshiftDrummer_Standalone
# macOS also: --target NightshiftDrummer_AU
```

CMake fetches JUCE 8 (tag `8.0.17-security`) itself. On Linux you also need these packages:
`libasound2-dev libxrandr-dev libxinerama-dev libxcursor-dev libfreetype-dev libfontconfig1-dev libgl1-mesa-dev`.

The offline test builds with `-DNS_BUILD_TESTS=ON`. It checks that every sample loads, renders the demos,
checks for NaNs, levels and CPU load, tests the MIDI drag export, the state save/restore and
DAW-transport sync, and saves a screenshot of every page.
To run it: `xvfb-run ./build/NsRenderTest_artefacts/Release/NsRenderTest out`.

### Regenerating content

```
python3 NightshiftDrummer/tools/build_content.py     # WAVs from this repo -> Content/samples/*.flac + library.json (needs numpy, ffmpeg)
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
