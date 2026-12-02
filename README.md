# breakCloud

A break-slicing instrument with a point cloud and physics. Each grain of a sample is a point in 3D (time × brightness × loudness). Physics moves the points. Orbiting probes catch them, and the caught points tell 4 playheads where to jump on the grid. Each playhead can play up to 8 grains at the same time, from up to 8 samples. When physics moves a point, its grain plays with a different pitch, pan and level. A built-in effect chain (filter, drive, crush, tunnel, delay, reverb) follows. It has 8 routings, and the routing can be modulated. 230 controls are host parameters, and a 16-slot mod matrix connects LFOs, MIDI and physics sources to 132 of them.

Personal research project. Inspired by the Infinite Digits AMENBREAK VST.

![breakCloud UI](docs/screenshot.png)

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the design.

## Build on Windows

### What you need

- Visual Studio 2026 Build Tools (or Visual Studio 2022/2026) with the **Desktop development with C++** workload
- **C++ CMake tools for Windows** (a Build Tools component; it includes CMake and Ninja)
- Git

### Build (recommended)

Double-click **`build-x64.bat`** in the repo folder.

The script does these steps:

1. It finds Visual Studio with `vswhere`.
2. It sets up the **64-bit** compiler (`VsDevCmd -arch=amd64`).
3. It configures and builds in `build-x64\` with Ninja.
4. It checks that the result is a 64-bit plugin.

Logs go to `build-x64-logs\`. Each run has a main log, a configure log and a build log. If the build fails, the window shows the last 30 lines of the log that failed.

The first build downloads JUCE 8.0.9 (if it is not already in `build\_deps`) and takes 5–10 minutes. Later builds are faster.

The output is:

- `build-x64\breakCloud_artefacts\Release\VST3\breakCloud.vst3`
- `build-x64\breakCloud_artefacts\Release\Standalone\breakCloud.exe`

**Warning:** do not build from the plain "Developer PowerShell" shortcut. It sets up the **32-bit** compiler by default. A 32-bit plugin (`Contents\x86-win` in the bundle) builds without errors, but Ableton Live 12 is 64-bit and does not show it. A correct build has `Contents\x86_64-win`.

### Build by hand

Open "x64 Native Tools Command Prompt" (not the plain Developer PowerShell), then:

```bat
cd C:\Users\garre\Documents\breakCloud
cmake -B build-x64 -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-x64 --target breakCloud_VST3 breakCloud_Standalone
```

If you have JUCE already, add `-DBREAKCLOUD_JUCE_DIR=C:/path/to/JUCE` to the first command.

## Install in Ableton Live 12

1. Close Live, or remove breakCloud from all open sets. Windows locks a plugin that Live has loaded.
2. Double-click **`install-vst3.bat`**. Click **Yes** in the Windows administrator prompt. The script copies the plugin to `C:\Program Files\Common Files\VST3\`.
3. In Live, open **Settings > Plug-Ins**. Set **Use VST3 Plug-In System Folders** to on, and click **Rescan**.
4. Find breakCloud under **Plug-Ins** in the browser. Put it on a MIDI track.

A VST3 plugin on Windows is a folder (`breakCloud.vst3\Contents\x86_64-win\breakCloud.vst3`), not one `.dll` file like a VST2 plugin. Copy the whole `breakCloud.vst3` folder.

## Quick start

1. Drag one or more breaks (WAV, AIFF or FLAC) onto the cloud, or click **+ ADD**.
2. Press play in Live, or leave **RUN** on **Free**.
3. Turn **AMEN** up for more jumps through the cloud. Turn **BREAK** up for more reverse, stutter and octave jumps.
4. Drag a coloured cross to move a probe. Drag the white ring to move the attractor. Drag empty space to rotate the view. Double-click to reset the view.
5. Open **Playhead 2** and turn up **Level** to add a second playhead.
6. Turn up a playhead's **Voices** to layer more caught grains on each tick.
7. Play MIDI notes from C1 up to play slices directly.

## What is a point?

A point is **one place in a sample** where a grain can start. When you load a sample, breakCloud cuts it into short, equal steps and makes one point for each step. Each point stores:

- its **start** in the sample (where its grain begins),
- its **slice** (the drum hit it belongs to),
- its **home** in the cube: time (x), brightness (y) and loudness (z), measured from the audio at that place.

So the point count is the number of places in your samples that the probes can choose from. It is **not** the number of samples. One sample has up to 1024 points (a minimum spacing of 256 samples, about 6 ms). The whole cloud has up to 2048 points, shared equally between the loaded samples. The Samples section shows each sample's count and the spacing (for example "1024 pts 6.9 ms").

**To learn the cloud:** hover a dot to see which sample, time and slice it is, where its home is and how far physics moved it. Click a dot to hear its grain.

## How the cloud drives the sound

Each point is one short grain of a sample. A point plays **its own grain**, wherever physics moves it.

On each grid tick, each playhead plays one of two things:

1. **A caught point.** If its probe holds a point, the playhead jumps to that point's grain. The chance is **Jump × Amen × 2**. With the defaults (Jump 0.75, Amen 0.75) this is 100 %: when the probe holds a point, the cloud decides.
2. **The next part of the break.** If the probe holds no point (or the jump roll fails), the playhead plays the break in order.

Physics changes the sound in three ways:

- **Which grain plays.** Physics moves points into and out of the probes, so the probes catch different grains.
- **How it plays (Warp).** The distance of a point from its home changes its sound. **Warp Pitch**: up = higher, down = lower. **Warp Pan**: left or right of home = panned that way. **Warp Level**: towards the front = louder. Kicked points fly away from home, so you hear the kicks.
- **Modulation.** Cloud Energy, Centroid, Collisions and the cloud-driven S&H LFOs are matrix sources.

**Probe depth.** Each probe also has **Probe Z** (depth) and **Z Weight**. Depth is loudness: front = loud grains, back = quiet grains. With Z Weight 0 the probe ignores depth and catches by time and brightness only. With 1 it catches by full 3D distance. Shift-drag a probe's cross to move it in depth.

**What you see.** A ring marks the point that each voice is playing now. Voice 1 also leaves a fading trail. In sequence mode the trail walks along the time axis. When the cloud drives, the ring jumps into the probe. The faint line from a probe goes to the nearest point it holds.

**Snap** is off by default, so each point plays its own grain. With Snap on, a jump plays from the start of that grain's slice. That is tighter in time, but many points then share one sound.

## Effects

There are five effect blocks: **F** = Filter, **D** = Drive / crush, **T** = Tunnel, **Y** = Delay, **R** = Reverb. Every float control can be modulated by the matrix.

| Section | Controls |
|---|---|
| Filter | Type (Off, Low-pass, Band-pass, High-pass), Cutoff, Resonance, Drive (pre-filter saturation), Mix, Spread (stereo cutoff offset) |
| Drive / crush | Type (Soft, Hard, Fold, Tube), Drive, Tone, Bias (asymmetry), Mix, Out; Crush Bits (16 = clean), Crush Rate (0 = off), Crush Mix |
| Stutter / tape / tunnel | Stutter, Tapestop, Tape Length, Tunnel, Tunnel Freq, Tunnel FB, Tunnel Damp, Tunnel Spread |
| Delay | Time (1/16 to 1 bar, synced), Mix, Feedback, Tone, Width (ping-pong), Low Cut, Wobble, Duck |
| Reverb | Mix, Size, Damping, Width, Predelay, Low Cut, Freeze |

### FX chain algorithms

**FX Algo** (section "FX chain") selects the routing. Rows separated by `|` run in parallel and are mixed at the end. "dry" is the unprocessed signal.

| Algo | Routing | Use |
|---|---|---|
| 1 | F > D > T > Y > R | Classic order |
| 2 | D > F > T > Y > R | Drive first, the filter tames the distortion |
| 3 | Y > R > F > D > T | Space first, then filter and drive the echoes and tail |
| 4 | F > D > Y > R > T | Tunnel last: the whole space rings at the tunnel pitch |
| 5 | R > Y > T > D > F | Reverse order |
| 6 | F > D > T &#124; Y > R | Dry-ish break beside a pure space lane |
| 7 | dry &#124; F > D &#124; T > Y > R | Parallel processing, the dry hit stays |
| 8 | F &#124; D &#124; T &#124; Y &#124; R | Every effect in parallel |

FX Algo is a float parameter, so the matrix, an Ableton LFO or automation can change it. On each change the chain fades out for about 3 ms, switches, and fades in. The diagram in the FX chain section shows the routing in use; bright boxes are effects that are on.

## Solo and mute

- **Samples.** Each row in the Samples section has **M** (mute) and **S** (solo). A muted sample is silent, and the probes do not catch its points, so the playheads play the other samples. When any sample is soloed, only soloed samples are caught and heard. Muted samples are dim in the cloud and the waveform lanes.
- **Playheads.** Each playhead header has **M** and **S**. A muted playhead is silent, but its probe still moves and kicks points. When any playhead is soloed, only soloed playheads are heard.

Solo and mute are host parameters, so you can automate them. They fade over about 3 ms, so they do not click.

## LFOs and cloud sample and hold

Each LFO has **Rate**, **Shape**, **Sync**, **S&H Source** and **S&H Probe**. The **S&H** and **Smooth** shapes hold one value per cycle. **Smooth** glides between the values. **S&H Source** sets where the value comes from:

| S&H Source | Value |
|---|---|
| Random | A random value |
| Caught X (time) | Where in the sample the probe's nearest point is |
| Caught Y (bright) | How bright that point is (its current height) |
| Caught Z (loud) | How loud that point is (its current depth) |
| Caught speed | How fast that point moves |
| Probe X / Probe Y | Where the probe is now |
| Cloud energy | How much the whole cloud moves |

**S&H Probe** selects which playhead's probe to read. If the probe holds no point, the LFO keeps its last value.

By default, **LFO 4** is an S&H on 1/8 notes that reads the brightness of the point PH1 holds. Matrix slot 5 sends it to Filter Cutoff. Set the filter type to Low-pass to hear it.

## Typing exact values

**Right-click** any knob or slider (on macOS: Ctrl-click) to type a value. Press Enter to set it, or Escape to cancel. Units are optional: "1000", "1000 Hz" and "-6" work. For FX Algo, type 1–8.

If typing does not reach the plugin in Ableton, click once in the plugin window first so it has keyboard focus.

## Using the interface

| Area | What it does |
|---|---|
| Top bar | **+ ADD** loads samples. **QUANT**, **RUN** and **SNAP** set the grid. **INIT** resets all parameters (click twice within 3 s; samples stay loaded). |
| Cloud | The point cloud, probes (coloured circles) and attractor (white ring). Points are tinted by sample when there is more than one. Small rings mark the points that are sounding now. Hover a point for its details. Click a point to hear it. |
| Waveform lanes | One lane per sample, with slice ticks and one line per playing grain. |
| Controls panel | Collapsible sections: Samples, Global, Physics, Cloud > sound, FX chain, Filter, Drive / crush, Stutter / tape / tunnel, Delay, Reverb, Playhead 1–4, LFO 1–4, Macros, Mod matrix. Click a header to open or close it. **reset** sets that section to its defaults. **open all** / **close all** are at the top. The panel remembers which sections are open. |
| Info bar | Shows the control under the mouse: name, value, live modulated value, range, what it does, and which matrix slots move it. |
| Performance strip | The main controls and the 8 macros, always visible. |

**Modulation display.** A control that the matrix moves has an amber band and an amber dot. The band shows the range the matrix can reach from the current setting. The dot shows the live value. Matrix rows have a meter that shows each source's live value.

**Ableton's Info View.** Live's Info View only shows help text for Live's own devices and Max for Live devices. A VST3 plugin cannot send it help text, so breakCloud has its own info bar.

## Multisampling

There are two kinds:

- **Several grains at once.** Each playhead has **Voices** (1–8). Voice 1 plays the normal target. The other voices play the other points that the probe holds. One tick can then layer a kick and a snare from different places, or from different samples. **Spray** offsets each grain start at random. **Width** spreads the voices in stereo. Turn up **Catch** so the probe holds more points.
- **Several samples in a group.** The **Samples** section has 8 slots. All samples share one cloud (up to 2048 points). Each playhead has **Source**. **All** catches points from every sample, and plays S1 when it plays in sequence. **S1–S8** catches and plays only that sample. Each slot has its own **Beats** value, so breaks at different tempos stay in time.

## Test

A headless test renders two synthetic breaks and checks the output:

```bat
cmake -B build-x64 -DBREAKCLOUD_TESTS=ON
cmake --build build-x64 --target breakCloudTest
build-x64\breakCloudTest_artefacts\Release\breakCloudTest.exe            & rem synthetic breaks
build-x64\breakCloudTest_artefacts\Release\breakCloudTest.exe mybreak.wav & rem your own break
```

It checks that the audio is valid, the probes catch points, two samples load, a playhead plays several voices and both samples, the live LFO value reaches the UI, every voice reports the point it plays, the cloud S&H LFO changes value, the full effects chain stays below clipping, a muted sample stops being played, all 8 FX algorithms run without errors, and a click on a point auditions it. It writes `breakCloud_test.wav` (8 bars of output) and `breakCloud_ui.png` (a picture of the UI). Set the environment variable `BC_OPEN` (for example `physics,ph2,matrix`) to choose which sections are open in the picture.

## Layout

```
build-x64.bat            64-bit build script (double-click)
install-vst3.bat         copies the plugin to the VST3 folder (asks for admin)
Source/
  PluginProcessor.*      host glue, sample pool, state, resets
  PluginEditor.*         window layout, hover tracking for the info bar
  engine/
    Params.h             the parameter pool, groups, help text, matrix sources
    ModMatrix.h          16-slot source -> destination matrix
    BreakEngine.*        clock, physics, probes, ticks, voices, rendering
    SampleData.h         sample data, the sample pool (SampleSet), cloud points
    SampleAnalysis.cpp   onset detection, point-cloud features, beat guess
    Playhead.h           multi-voice, multi-tap clickless sample playback
    Effects.h            filter, drive/crush, synced delay, reverb, FxChain (8 routings)
    Lfo.h  Tunnel.h  VisualState.h
  ui/
    Style.h              look and feel, ModSlider (modulation drawing)
    Controls.h           ModKnob, ParamChoice, ToggleChip (M/S), ModRegistry
    Sections.h           accordion, sections, samples panel, FX chain panel, mod matrix panel
    InfoBar.h            hover help
    CloudView.h          3D cloud, point inspector, audition, waveform lanes
    Panels.h             (removed in 0.2, can be deleted)
tests/EngineTest.cpp
docs/ARCHITECTURE.md
```

## Changelog

### 0.4.0 (2026-12-02)

- **Solo and mute** for each sample (M/S in the Samples rows) and each playhead (M/S in the headers). They are host parameters and fade without clicks. Probes do not catch muted samples.
- **FX algorithms.** FX Algo selects 8 serial and parallel routings of Filter, Drive, Tunnel, Delay and Reverb. It can be modulated and switches with a short fade. The FX chain section shows a live routing diagram.
- **More effect controls.**
  - Filter: Drive, Mix, Spread.
  - Drive: Type (Soft/Hard/Fold/Tube), Bias, Mix, Out. Crush: Mix.
  - Tunnel: Damp, Spread. Tape: Length.
  - Delay: Low Cut, Wobble, Duck.
  - Reverb: Predelay, Low Cut, Freeze.
- **Type a value.** Right-click any knob or slider (also the matrix amounts) to type an exact value.
- **Probe Z and Z Weight** for each playhead. The probe catches in 3D (depth = loudness). Shift-drag to move a probe in depth.
- **Point inspector.** Hover a point to see its sample, time, slice, home and displacement (with the Warp pitch). Click a point to hear its grain.
- The Samples rows show the point count and spacing of each sample.
- The README explains what a point is.

### 0.3.0 (2026-12-02)

- **The cloud drives the sound.**
  - New defaults: Amen 0.75, Jump 0.75 and Snap off. When a probe holds a point, the playhead plays that point's own grain.
  - **Warp Pitch, Warp Pan and Warp Level** (section "Cloud > sound"). A point's displacement from home changes its pitch, pan and level. This also works in sequence mode.
  - The cloud shows a ring on each sounding point and a trail for voice 1.
- **Effects.** Filter (LP/BP/HP), Drive, Crush (bits and rate), tempo-synced ping-pong Delay and Reverb. Each has its own section, and all float controls can be modulated. DRIVE, DELAY, VERB and WARP are in the performance strip.
- **Cloud sample and hold.** Each LFO has an S&H Source (caught point X/Y/Z/speed, probe X/Y, cloud energy, random) and an S&H Probe. LFO 4 defaults to S&H on the brightness that PH1 catches. A new default matrix slot sends it to Filter Cutoff.
- **Fixed** the Reverb level: JUCE's reverb scales its dry and wet signals inside, and breakCloud now compensates for this.
- Saved sessions keep their own values. Only new instances get the new defaults.

### 0.2.0 (2026-12-02)

- **Multisampling.** A sample pool with 8 slots, one shared cloud, and a per-slot Beats value. Each playhead has a Source (All or S1–S8).
- **Grain voices.** Each playhead has Voices (1–8), Spray and Width. Extra voices play the other caught points.
- **Modulation display.** Amber range band and live dot on every modulated knob and slider. Live source meters in the matrix and live LFO values in the LFO headers.
- **Info bar.** Hover help for every control: value, live value, range, description and active modulation.
- **Collapsible sections.** The tabs are replaced by an accordion with per-section **reset**, **open all** / **close all**, and a two-click **INIT**. The open sections are saved with the plugin state.
- **Windows build scripts.** `build-x64.bat` forces the 64-bit compiler and writes logs per run. `install-vst3.bat` installs the plugin.
- **Removed** the global **Beats** parameter (now per sample slot). Sessions from 0.1 load their sample into slot 1.
- **Fixed** the 32-bit build problem (the plugin did not show in Live).

### 0.1.0 (2026-12-02)

- First version: point cloud from slice features, physics, 4 probes and playheads, 16-slot mod matrix, LFOs, Tunnel, Tapestop, Stutter, VST3 and Standalone.
