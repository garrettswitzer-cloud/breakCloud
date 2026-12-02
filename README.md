# breakCloud

A break-slicing instrument with a point cloud and physics. Each grain of the break is a point in 3D (time × brightness × loudness). Physics moves the points. Orbiting probes catch them, and the caught points tell 4 playheads where to jump on the grid. About 140 controls are host parameters, and a 16-slot mod matrix connects LFOs, MIDI and physics sources to all of them.

Personal research project. Inspired by the Infinite Digits AMENBREAK VST.

![breakCloud UI](docs/screenshot.png)

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the design.

## Build on Windows

You need:

- Visual Studio 2022 with the **Desktop development with C++** workload
- CMake 3.22 or later (Visual Studio includes it)
- Git

Do these steps in a "Developer PowerShell for VS 2022":

```powershell
cd C:\Users\garre\Documents\breakCloud
cmake -B build -G "Visual Studio 17 2022"
cmake --build build --config Release
```

The first configure downloads JUCE 8.0.9. If you have JUCE already, add `-DBREAKCLOUD_JUCE_DIR=C:/path/to/JUCE`.

The build makes:

- `build\breakCloud_artefacts\Release\VST3\breakCloud.vst3`
- `build\breakCloud_artefacts\Release\Standalone\breakCloud.exe`

## Install in Ableton Live 12

1. Copy `breakCloud.vst3` to `C:\Program Files\Common Files\VST3\`. This needs an administrator prompt.
2. In Live, open **Settings > Plug-Ins**. Set **Use VST3 Plug-In System Folders** to on, and click **Rescan**.
3. Find breakCloud under **Plug-Ins** in the browser. Put it on a MIDI track.

## Quick start

1. Drag a break (WAV, AIFF or FLAC) onto the cloud.
2. Press play in Live, or leave **Run Mode** on **Free**.
3. Turn **AMEN** up for more jumps through the cloud. Turn **BREAK** up for more reverse, stutter and octave jumps.
4. Drag a coloured cross to move a probe. Drag the white ring to move the attractor. Drag empty space to rotate the view. Double-click to reset the view.
5. Turn up **PH2 Level** in the **Playheads** tab to add a second playhead.
6. Play MIDI notes from C1 up to play slices directly.

## Test

A headless test renders a synthetic break and checks the output:

```powershell
cmake -B build -DBREAKCLOUD_TESTS=ON
cmake --build build --config Release --target breakCloudTest
.\build\breakCloudTest_artefacts\Release\breakCloudTest.exe            # synthetic break
.\build\breakCloudTest_artefacts\Release\breakCloudTest.exe mybreak.wav # your own break
```

It writes `breakCloud_test.wav` (8 bars of output) and `breakCloud_ui.png` (a picture of the UI).

## Layout

```
Source/
  PluginProcessor.*      host glue, sample loading, state
  PluginEditor.*         window layout
  engine/
    Params.h             the parameter pool and matrix sources
    ModMatrix.h          16-slot source -> destination matrix
    BreakEngine.*        clock, physics, probes, ticks, rendering
    SampleAnalysis.cpp   onset detection and point-cloud features
    Playhead.h           clickless multi-tap sample playback
    Lfo.h  Tunnel.h  VisualState.h
  ui/
    Style.h              minimal look and feel
    CloudView.h          3D cloud and waveform strip
    Panels.h             matrix, parameter lists, knobs
tests/EngineTest.cpp
docs/ARCHITECTURE.md
```
