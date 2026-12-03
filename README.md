# breakCloud

A break-slicing instrument with a point cloud and physics. Each grain of a sample is a point in 3D (time × brightness × loudness). Physics moves the points. Orbiting probes catch them, and the caught points tell 4 playheads where to jump on the grid. Each playhead can play up to 8 grains at the same time, from up to 8 samples. When physics moves a point, its grain plays with a different pitch, pan and level. A built-in effect chain (filter, drive, crush, tunnel, delay, reverb) follows. It has 8 routings, and the routing can be modulated. Each sample has its own Pre and Post level, trim and pitch, and each sample or playhead can skip any effect. 387 controls are host parameters, and a 32-slot mod matrix connects LFOs, MIDI and physics sources to 172 of them.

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

**The default sound is the plain sample.** With the default settings, playhead 1 plays sample 1 in order, looped and in time with Live. The cloud, physics, matrix and effects add nothing until you turn them up. Then you can add one thing at a time and hear what it does.

1. Drag one or more breaks (WAV, AIFF or FLAC) onto the cloud, or click **+ ADD**.
2. Press play in Live. (**RUN** is **Transport**: breakCloud runs while Live plays and locks to its bars. In the standalone app it runs freely.)
3. Turn **AMEN** up. The playhead now jumps to the grains its probe catches. At 1 it jumps on every tick when the probe holds a point.
4. Drag a coloured cross to move a probe, and hear the jumps move to that part of the sample. Drag the white ring to move the attractor. Drag empty space to rotate the view. Double-click to reset the view.
5. Turn up **TURB**, **GRAV** or **KICK** to move the points. The probes then catch different grains. Turn up **WARP** to also hear the movement as pitch.
6. Turn **BREAK** up for reverse, stutter and octave jumps.
7. Open **Playhead 2** and turn up **Level** to add a second playhead. Turn up a playhead's **Voices** to layer more caught grains on each tick.
8. Play MIDI notes from C1 up to jump to slices (see **Note Mode**).

**Old sessions and instances keep their old settings.** An instance made before 0.4.1 keeps its old values (for example Amen 0.75 and the old matrix slots). Click **INIT** twice to load the new defaults (the samples stay loaded), or insert a new instance.

## Loading samples

You can load samples in four ways:

- Drop files on breakCloud, from Explorer or from Live (the browser or a clip). You can drop several files, or a **folder**, which loads the audio files inside it.
- Drop a file on a row of the Samples section to replace that slot.
- Click **+ ADD** and pick one or more files.
- Drop text that contains file paths (one per line, also `file://` URLs).

Formats: WAV, AIFF, FLAC, Ogg, MP3. The first 60 seconds of a file load. If you drop one of Live's `.asd` analysis files, the audio file next to it loads.

After each drop or load, the top bar shows the result for 8 seconds: what loaded into which slot, or **why a file could not load**. Every result is also written to a log file. On Windows it is `%APPDATA%\breakCloud\breakCloud.log` (hover the status text to see the exact path).

### Samples you just recorded in Live

Live keeps a WAV file that it has just recorded open, and the header of that file may not be final yet. Other plugins (and Live's own Wavetable) cannot read these files until you close and reopen the set. breakCloud reads such a file in three steps:

1. It tries the normal reader.
2. It reads the raw bytes with full file sharing and tries again.
3. For a WAV file, it reads the audio data itself and repairs the size from the real file size.

The status then says "repaired WAV header". If Windows still does not let any program open the file, the status says so. Then use one of these workarounds:

- **Consolidate** the clip in Live (select it, then Ctrl+J), and drop the new clip. Live writes a new, closed file.
- In Live, open **Settings > Record, Warp & Launch** and set **File Type** to **AIFF**. New recordings can then be dropped at once.
- Save the set, close it and open it again.

### Saved sessions

breakCloud saves the path and the Beats value of each sample in the Live set, together with all parameter values. Sessions saved with older versions (0.1 to 0.4) load: their samples load, their saved values stay, and parameters they did not have get the defaults.

If a sample file is not there any more, its slot shows **missing** (in red) with the old path. The session keeps the path when you save again. To relink, drop the file on that row of the Samples section.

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

1. **A caught point.** If its probe holds a point, the playhead jumps to that point's grain. The chance is **Amen × Jump**. Amen is the master (default 0 = never). Jump sets how much each playhead follows (default 1). At Amen 1 and Jump 1, the cloud decides on every tick when the probe holds a point.
2. **The next part of the break.** If the probe holds no point (or the jump roll fails), the playhead plays the break in order.

Physics changes the sound in three ways:

- **Which grain plays.** Physics moves points into and out of the probes, so the probes catch different grains.
- **How it plays (Warp).** The distance of a point from its home changes its sound. **Warp Pitch**: up = higher, down = lower. **Warp Pan**: left or right of home = panned that way. **Warp Level**: towards the front = louder. Kicked points fly away from home, so you hear the kicks.
- **Modulation.** Cloud Energy, Centroid, Collisions and the cloud-driven S&H LFOs are matrix sources.

**Probe depth.** Each probe also has **Probe Z** (depth) and **Z Weight**. Depth is loudness: front = loud grains, back = quiet grains. With Z Weight 0 the probe ignores depth and catches by time and brightness only. With 1 it catches by full 3D distance. Shift-drag a probe's cross to move it in depth.

**What you see.** A ring marks the point that each voice is playing now. Voice 1 also leaves a fading trail. In sequence mode the trail walks along the time axis. When the cloud drives, the ring jumps into the probe. The faint line from a probe goes to the nearest point it holds.

**A probe that does not move loops one grain.** With Amen at 1 and a still probe (Orbit 0, no physics), the probe holds the same point, so the playhead jumps to the same grain on every tick. That sounds like a stuck slice. Give the probe an Orbit, or move the points with physics, or lower Amen or Jump.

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

## Sample levels and effect switches

Each sample row in the Samples section has three more lines. The second line holds the levels and the effect switches:

```
PRE  ───────|──  0.0 dB   POST ───────|──  0.0 dB   [F][D][T][Y][R]
```

| Control | What it does |
|---|---|
| **PRE** | Level of the sample **before** the effects, −36 to +12 dB. It also changes how hard the sample drives Drive, Tunnel and the filter drive. At −36 dB the sample is off and the probes do not catch it. |
| **POST** | Level of the sample **after** its effects, tails included, −36 to +12 dB. Use it to balance samples without changing how the effects sound. At −36 dB the sample and its tails are silent. |
| **F D T Y R** | Effect switches. Lit = the sample goes through that block. Dark = it skips the block. The other blocks and the FX Algo order do not change. |

Each playhead header also has **F D T Y R** switches. A grain skips a block when its sample **or** its playhead skips it. Example: S1 has R dark and PH2 has D dark. Grains of S1 played by PH2 skip Reverb and Drive. Grains of S2 played by PH2 skip only Drive.

PRE and POST are float parameters: you can modulate them in the matrix, automate them, and right-click them to type a value. Double-click sets 0 dB. The switches are host parameters, so Ableton can automate them.

**How it works.** Each pair (sample, set of active effects) gets its own copy of the effect chain, so a reverb tail of S1 never mixes with the drive of S2. There are up to 10 copies. They are made when the plugin starts, not while it plays. Effects that are switched off cost no CPU. A copy that gets no input is kept until its tails are silent for 2 seconds. If more than 10 combinations play at the same time, the extra grains share a route of the same sample (they can then go through effects they skip).

## Trim and pitch

Lines 3 and 4 of each sample row hold the trim and the pitch. None of them changes the file: you can change them back at any time.

```
START ─|──────── 20.0%    END ──────|── 70.0%
PITCH ───|────── -5.0 st  [VARISPEED  v]
```

| Control | What it does |
|---|---|
| **START**, **END** | The playable part of the sample, in % of the file. The playheads play only this part, the sequence loops in it, and the probes do not catch points outside it (they are dim in the cloud). A grain that reaches END starts again at START. |
| **PITCH** | Playback pitch, −24 to +24 semitones. |
| **VARISPEED** | Pitch changes the speed, as on tape or with Live's Re-Pitch. −12 st = half speed = the sample lasts twice as long. +12 st = half as long. |
| **KEEP LENGTH** | The sample keeps its length in beats. Only the grains change pitch (granular pitch shift). Short grains sound cleaner. At large shifts you can hear the grain rate. |

**Length.** **Beats** is the length of the whole file. A trim keeps the tempo, so the trimmed part plays for its share of the beats: 16 beats trimmed to 25–50 % plays for 4 beats. With VARISPEED the pitch then scales this: at −12 st the 4 beats become 8. The Focus view shows the result, for example `16 beats, plays 8.00   -12.0 st vari`.

**Trim in the sample view.** Drag the left or right edge of the bright part in a lane or in the Focus waveform (the cursor changes over an edge). Double-click an edge to reset it. The parts outside the trim are dark.

START, END and PITCH are matrix destinations. For example, an LFO on START scans through the break, and a Macro on PITCH works like a tape-speed fader. Right-click a fader to type a value. Double-click resets it.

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

## MIDI notes and run modes

| Setting | Options |
|---|---|
| **Run Mode** | **Transport** (default): runs while the host plays, locked to its bars. Without a host transport (standalone) it runs freely. **Free**: always runs. **Gate**: runs while you hold a note; the first note starts at beat 0. |
| **Note Mode** | **Trigger** (default): a note from C1 up makes the next playhead jump to slice `(note − 36)` once, then the playhead follows the grid again. **Hold**: the playhead stays on that slice and ignores the grid and the cloud while you hold the key. **Off**: notes only feed the Velocity and Note matrix sources. |

In **Hold** mode, a long note in a MIDI clip keeps the playhead on one slice, and the cloud and playhead controls have no effect while the note is held. Use Trigger if you want a clip note to start the break and let the cloud work.

## Mod matrix

The **Mod matrix** section has 32 slots. Each slot has a source, a destination and an amount. The list shows the slots in use and 2 empty slots (at least 8 rows). When you fill the last row, the next row appears. All 32 slots are host parameters (`Mod n Src`, `Mod n Dst`, `Mod n Amount`), so Ableton can automate them.

## Typing exact values

**Right-click** any knob or slider (on macOS: Ctrl-click) to type a value. Press Enter to set it, or Escape to cancel. Units are optional: "1000", "1000 Hz" and "-6" work. For FX Algo, type 1–8.

If typing does not reach the plugin in Ableton, click once in the plugin window first so it has keyboard focus.

## Using the interface

| Area | What it does |
|---|---|
| Top bar | **+ ADD** loads samples. **CLOUD ON / OFF** shows or hides the cloud. The status text shows the samples, or the result of the last load. **QUANT**, **RUN** and **SNAP** set the grid. **INIT** resets all parameters (click twice within 3 s; samples stay loaded). |
| Cloud | The point cloud, probes (coloured circles) and attractor (white ring). Points are tinted by sample when there is more than one. Small rings mark the points that are sounding now. Hover a point for its details. Click a point to hear it. |
| Sample view | See "Sample view" below. Drag the bar between the cloud and the sample view to give either one more space. |
| Controls panel | Collapsible sections: Samples, Global, Physics, Cloud > sound, FX chain, Filter, Drive / crush, Stutter / tape / tunnel, Delay, Reverb, Playhead 1–4, LFO 1–4, Macros, Mod matrix. Click a header to open or close it. **reset** sets that section to its defaults. **open all** / **close all** are at the top. The panel remembers which sections are open. |
| Info bar | Shows the control under the mouse: name, value, live modulated value, range, what it does, and which matrix slots move it. |
| Performance strip | The main controls and the 8 macros, always visible. |

**Modulation display.** A control that the matrix moves has an amber band and an amber dot. The band shows the range the matrix can reach from the current setting. The dot shows the live value. Matrix rows have a meter that shows each source's live value.

**Ableton's Info View.** Live's Info View only shows help text for Live's own devices and Max for Live devices. A VST3 plugin cannot send it help text, so breakCloud has its own info bar.

## Cloud on or off

**CLOUD ON / OFF** in the top bar shows or hides the 3D cloud. With the cloud hidden:

- breakCloud does not draw the cloud, so it uses less CPU,
- the sample view gets the whole left side,
- the cloud, the physics and the probes still run, so the sound does not change.

The setting is saved with the set.

## Sample view

The sample view shows the loaded samples and what plays in them. It has three modes (buttons at its top right):

| Mode | What it shows |
|---|---|
| **LANES** | One lane per sample, each at least 40 px high, with its name and how many voices play in it. With many samples, scroll with the mouse wheel. Click a lane to select it. Double-click a lane to open it in Focus. |
| **FOCUS** | A list of all samples on the left: colour, name, mute state, and one dot per playing voice. On the right, one big waveform of the selected sample, with numbered slices, a beat ruler, and a line for each playing grain in the colour of its playhead. **Click the waveform to hear the grain at that place.** |
| **AUTO** (default) | Lanes for up to 3 samples, Focus for 4 or more. |

In both modes the part outside the trim is dark. Drag its edges to trim (see "Trim and pitch").

The mode and the selected sample are saved with the set.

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

It also runs a **loading and session test** (`breakCloudTest.exe --load`). It checks that:

- normal, 32-bit float and upper-case-extension WAV files load,
- WAV files with an unfinished header (data size 0 or 0xFFFFFFFF, as Live leaves them) load,
- `.asd` files, folders and text drops load,
- missing files, non-audio files and a full pool give a clear message,
- a v0.1 session loads its sample and keeps its saved values,
- a session round trip restores all 387 parameters, the samples and the per-slot beats,
- a missing file stays in the session as "missing", and relinking it works.

It also runs a **routing test** (`breakCloudTest.exe --route`). It checks that:

- PRE and POST at −12 dB give a level × 0.25 with no effects,
- with hard drive, PRE changes the drive and POST is a clean level change,
- POST at −36 dB silences the sample and its reverb tail,
- a sample or playhead that skips Drive, Reverb or all five blocks sounds identical to the same render with those effects off,
- with two samples, the output equals the sum of each sample alone, and S2 can skip Reverb while S1 keeps it,
- 4 routes with all effects render faster than real time.

It also runs a **trim and pitch test** (`breakCloudTest.exe --play`). It follows the position of playhead 1 and checks that:

- with no trim the whole file plays, at the file speed,
- with a trim of 25–50 %, every position is inside the trim (also with probe jumps), and the loop is 2 of the 8 beats,
- Varispeed −12 st doubles the loop length and halves the grain speed, and +12 st halves the loop,
- Keep length −12 st keeps the loop length and halves the grain speed,
- matrix slot 32 works.

It also runs a **control sensitivity test**: each scenario makes a fresh instance, sets some controls, renders 8 bars, and checks that what plays changes as expected. Run only this part with `breakCloudTest.exe --sens`. It checks that:

- the defaults play the sample straight through,
- a held note does not freeze the playhead,
- Amen, Jump, Probe X, Gravity, Turbulence, Pitch, Density, Warp Pitch and Level each change the result,
- physics alone does not change the plain playback.

The main test checks that the audio is valid, the probes catch points, two samples load, a playhead plays several voices and both samples, the live LFO value reaches the UI, every voice reports the point it plays, the cloud S&H LFO changes value, the full effects chain stays below clipping, a muted sample stops being played, all 8 FX algorithms run without errors, and a click on a point auditions it. It writes `breakCloud_test.wav` (8 bars of output) and `breakCloud_ui.png` (a picture of the UI). Set the environment variable `BC_OPEN` (for example `physics,ph2,matrix`) to choose which sections are open in the picture. `BC_CLOUD=0` hides the cloud in the picture, and `BC_EXTRA=6` adds 6 more samples.

## Layout

```
build-x64.bat            64-bit build script (double-click)
install-vst3.bat         copies the plugin to the VST3 folder (asks for admin)
Source/
  PluginProcessor.*      host glue, sample pool, state, resets
  PluginEditor.*         window layout, hover tracking for the info bar
  engine/
    Params.h             the parameter pool, groups, help text, matrix sources
    ModMatrix.h          32-slot source -> destination matrix
    BreakEngine.*        clock, physics, probes, ticks, voices, rendering
    SampleData.h         sample data, the sample pool (SampleSet), cloud points
    SampleAnalysis.cpp   onset detection, point-cloud features, beat guess
    AudioFileReading.h   robust file reading (repairs unfinished WAV headers)
    Playhead.h           multi-voice, multi-tap clickless sample playback
    Effects.h            filter, drive/crush, synced delay, reverb, FxChain (8 routings)
    Lfo.h  Tunnel.h  VisualState.h
  ui/
    Style.h              look and feel, ModSlider (modulation drawing)
    Controls.h           ModKnob, ParamChoice, ToggleChip (M/S), ModRegistry
    Sections.h           accordion, sections, samples panel, FX chain panel, mod matrix panel
    InfoBar.h            hover help
    CloudView.h          3D cloud, point inspector, audition
    SampleView.h         sample view (lanes / focus), split bar
    Panels.h             (removed in 0.2, can be deleted)
tests/EngineTest.cpp         main test (audio, voices, FX, mute, audition, UI picture)
tests/SensitivityTest.cpp    control sensitivity test (--sens)
tests/LoadingTest.cpp        loading and session test (--load)
docs/ARCHITECTURE.md
```

## Changelog

### 0.7.0 (2026-12-02)

- **Fix: sample view did not move.** The lanes and the Focus waveform showed the playing grains only when you clicked a mode button. The view was made before the editor was on screen, and that stopped its refresh timer. It now refreshes at 30 fps. The cloud view had the same weak point and is fixed too.
- **Trim.** Each sample has **START** and **END** (in % of the file, not destructive). Playheads play only that part, the probes skip points outside it, and the cloud and sample view dim them. Drag the trim edges in the sample view.
- **Pitch.** Each sample has **PITCH** (−24 to +24 st) and a mode: **VARISPEED** (the length changes with the pitch) or **KEEP LENGTH** (the length stays, the grains change pitch).
- **32 mod matrix slots** (was 16). The list shows the used slots and 2 empty ones.
- The Samples section is shorter when slots are empty: an empty slot uses one line.
- 387 host parameters (80 new), 172 matrix destinations (24 new). Sessions from 0.1 to 0.6 load; new controls get neutral values (0–100 %, 0 st, Varispeed, empty slots).
- Trim and pitch test added (`--play`). The UI picture accepts `BC_SET="id=value,..."`.

### 0.6.0 (2026-12-02)

- **Sample levels.** Each sample has **PRE** (before the effects) and **POST** (after the effects, tails included) faders, −36 to +12 dB. They are matrix destinations, and you can type a value.
- **Effect switches.** Each sample and each playhead has **F D T Y R** switches. A sample or playhead can skip any of the five effect blocks. The FX Algo order of the other blocks stays.
- **Per-sample effect routes.** Each combination of sample and active effects has its own effect chain (up to 10, made before playback). Reverb and delay tails of one sample do not go through the effects of another.
- **Fix: muted sample blip at load.** A sample that was muted in a saved session played for about 3 ms when the session loaded. Solo, mute and levels now start at their saved values.
- **Fix: Gain, Drive Out and Attract response.** The knob range of these controls had an unwanted skew around −1. They are now linear: 0 dB is where you expect it.
- 307 host parameters (76 new), 148 matrix destinations (16 new). Sessions from 0.1 to 0.5 load; new controls get neutral defaults (0 dB, all effects on).
- Routing test added (`--route`).

### 0.5.0 (2026-12-02)

- **Loading samples recorded in Live.** A robust loader reads files that Live has just recorded. It tries the normal reader, then the raw bytes with full sharing, then repairs an unfinished WAV header.
- **Load messages.** The top bar shows what loaded, or why a file did not load, for 8 seconds. Every result is also written to `%APPDATA%\breakCloud\breakCloud.log`.
- **More ways to load.** breakCloud accepts any dropped file or folder, and text with file paths or `file://` URLs. It also reads MP3 and Ogg, and loads the audio file for a Live `.asd` file.
- **Cloud on / off.** CLOUD OFF hides the 3D cloud: it is not drawn (less CPU), and the sample view gets the space.
- **New sample view.**
  - Lanes have a minimum height and scroll.
  - A new Focus mode shows a sample list and one big waveform, with slices, a beat ruler, the playing grains, and click-to-hear.
  - Auto picks Focus for 4 or more samples.
  - A drag bar sets how much space the cloud and the sample view get.
- **Sessions.**
  - A sample file that is not found stays in its slot as "missing", with its path, and is saved again.
  - Drop the file on the row to relink it.
  - A test checks sessions from v0.1 and from this version.

### 0.4.1 (2026-12-02)

- **Neutral defaults.** The default sound is the plain sample: playhead 1 plays sample 1 in order, in time.
  - Amen, Break, Stutter, Reverse, Turbulence, Kick and Warp are 0.
  - Density and Jump are 1.
  - The mod matrix starts empty.
  - Run Mode is Transport.
- **Fixed: playback stuck on one slice.** The old defaults (Amen 0.75 × Jump 0.75 × 2) made every tick jump to the point the probe held. Now the jump chance is **Amen × Jump**, and Amen starts at 0.
- **Fixed: controls had no effect while a MIDI note was held.** A note locked the playhead to a slice until note-off. New **Note Mode**: Trigger (default, jumps once), Hold (the old behaviour) or Off.
- **Fixed:** a playhead with Density 0 never started. Now a silent playhead always starts on the next tick.
- **Fixed:** Transport mode now runs freely when there is no host transport (standalone).
- **New test:** a control sensitivity test (`breakCloudTest --sens`) checks that the defaults play straight and that each main control changes the result.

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
