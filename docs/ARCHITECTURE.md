# breakCloud architecture

breakCloud is a research instrument. It slices drum breaks, puts each grain of each break into one 3D point cloud, and moves the points with physics. Probes catch points, and the caught points tell the playheads where to jump. All controls are host parameters. A mod matrix connects internal sources (LFOs, MIDI, physics) to all of them.

The reference is the Infinite Digits AMENBREAK VST (auto-slice, multi-playhead, probabilistic re-triggers, reverse / stutter / tapestop / tunnel). breakCloud keeps that idea and adds two layers: the point cloud with physics, and a matrix-based modulation pool.

## 1. Signal flow

The engine runs on the audio thread. It works in chunks of 32 samples (about 0.7 ms at 48 kHz). Each chunk does these steps in this order:

```
MIDI in ──► sources ──► mod matrix ──► physics step ──► probes / collisions
                                                            │
host clock ──► grid tick? ──► choose target (sequence or caught point) ──► voices (warp) ──► filter ──► drive/crush ──► tunnel ──► delay ──► reverb ──► gain ──► out
                                                                                             │
                                                                     env follower ◄──────────┘ (feeds back as a source)
```

Code: `Source/engine/BreakEngine.cpp`, function `process()`.

## 2. The point cloud

When you load a sample, `SampleAnalysis.cpp` does three things:

1. **Onset detection.** It finds hits with log-energy flux and an adaptive threshold. These onsets are the slices. If it finds fewer than 4 hits, it uses 16 equal slices.
2. **Point sampling.** It cuts the sample into grains (up to 1024 points, a minimum of 256 samples apart). For each grain it calculates features:

| Axis | Feature | Meaning |
|---|---|---|
| x | position in the sample | time, left to right |
| y | spectral centroid (log, normalised) | dark at the bottom, bright at the top |
| z | RMS loudness | quiet at the back, loud at the front |

3. **Beat guess.** It assumes 4/4 and picks the beat count that gives a tempo between 90 and 180 bpm. You can change it per slot.

This feature position is the **home** of the point. Each point also keeps its sample start, its slice index and its sample slot.

### 2.1 The sample pool

There are 8 sample slots. `SampleData` holds one analysed sample and does not change after analysis. `SampleSet` holds the 8 slots and the **combined cloud**:

- All samples share one cube. Each sample fills the whole cube, so similar sounds from different samples sit close together.
- The combined cloud has at most 2048 points. Each loaded sample gets an equal share (one sample = 1024 points, two = 1024 each, four = 512 each).
- Each slot has its own **Beats** value. The playback rate for a grain comes from its own sample's length and beats, so samples at different tempos stay in time.

## 3. Physics

Each point is a particle with a position and a velocity. `stepPhysics()` applies these forces in each chunk:

| Force | Parameter | Effect |
|---|---|---|
| Spring to home | `Spring` | Pulls points back to their feature position |
| Gravity | `Gravity` | Pushes points down (dark) or up (bright) |
| Attractor | `Attract`, `Attract X`, `Attract Y` | Pulls (+) or pushes (−) points around one location |
| Turbulence | `Turbulence` | A moving sine flow field |
| Damping | `Damping` | Removes energy |
| Spread | `Spread` | Scales the home positions around the centre |
| Kick | `Kick` | The impulse a probe gives to a point when it catches it |

**Why physics matters:** the probes catch points **by position**, but each point plays **its own grain**. Physics also changes how a grain plays (see Warp in section 4). When physics moves points away from home, the map from space to sound changes. A probe at the "start of bar 2" location can catch a snare from bar 4. The springs pull everything back, so the pattern changes over time and does not stay random.

Physics also feeds the matrix. Four sources come from it:

- **Cloud Energy:** RMS velocity of all points
- **Centroid X / Y:** the centre of mass of the cloud
- **Collisions:** catches per second (60 per second = 1.0)

## 4. Probes and playheads

There are 4 playheads. Each playhead has one probe in the cloud.

- The probe moves on an orbit: `Probe X/Y` is the centre, `Orbit` is the radius, `Orbit Rate` is the speed.
- `Catch` is the catch radius. In each chunk, the probe finds the nearest point in the x/y plane.
- When the probe catches a new, calm point, it kicks the point away and the point glows. A point that glows cannot be kicked again until it calms down (about 0.35 s).

Each probe keeps the **8 nearest points** inside its catch radius, nearest first. The distance is `dx² + dy² + (Z Weight × dz)²`, where `dz` is the difference from **Probe Z**. So Z Weight 0 catches in the x/y plane (all loudness levels), and Z Weight 1 catches in a sphere. Each playhead has a **Source**: All, or one slot (S1–S8). With a slot selected, the probe only catches points from that sample.

On each grid tick (`Quantize`: 1/4 to 1/32), each active playhead does this:

1. Roll `Density`. If the roll fails, keep playing. (A playhead that plays nothing always starts.)
2. Roll `Amen × Jump`. If the roll succeeds and the probe holds a point, jump to that point. With `Snap` on, jump to the start of that point's slice.
3. If not, jump to the correct position in the sequence sample for this beat. This keeps the break in time with the host. The sequence sample is the Source slot, or the first loaded slot when Source is All.
4. Start `Voices` grains (1–8). Voice 1 plays the target from step 2 or 3. Voice k plays the next caught point. If the probe holds too few points, the voice doubles the target. `Spray` offsets each start by up to ±2 ticks. `Width` spreads the voices in stereo around `Pan`. Each voice gets 1/√N of the level, so more voices do not get much louder.
5. Apply `Break` effects to each voice: octave jumps, reverse, and stutter loops (1/2, 1/3, 1/4 or 1/8 of a tick).

Each voice has a pool of 4 taps, so a playhead has up to 32 taps. Each tap stores its own sample, gain and stereo position.

### 4.1 Warp: displacement changes the sound

When a voice starts, the engine finds its point. For a caught point it uses that point. For a sequence position it uses `SampleSet::pointAt()`, a binary search for the grain that contains that position. The distance of the point from its home (with Spread applied) then sets:

| Displacement | Effect | Scale |
|---|---|---|
| Up / down (y) | Pitch | `Warp Pitch × dy × 48` semitones |
| Left / right (x) | Pan offset | `Warp Pan × dx × 4`, clamped to ±1 |
| Front / back (z) | Level | `1 + Warp Level × dz × 4`, clamped to 0..2 |

### 4.2 What the UI shows

After each block the engine publishes, for every voice, the point that contains the current playback position (`VisualState::playPt`). The cloud view draws a ring on it, and a trail of the last 24 points for voice 1. In sequence mode the ring moves along the time axis. When the cloud drives, it jumps to caught points.

### 4.3 Defaults

The defaults add nothing to the sample: Amen 0 (no jumps), Break 0, Stutter 0, Reverse 0, Turbulence 0, Kick 0, Warp 0, Density 1, Jump 1, an empty matrix, and Run Mode Transport. So playhead 1 retriggers on each tick at the correct position of sample 1. The 4 ms crossfade between identical audio is transparent, and the result is the plain sample in time with the host.

Amen is the master amount of cloud control, and Jump sets it per playhead. Snap is off, so a jump plays the caught grain and not the start of its slice.

The control sensitivity test (`tests/SensitivityTest.cpp`) checks these defaults, and checks that each main control changes what plays. A re-trigger starts a new tap and fades the old tap out over 4 ms. This prevents clicks. `Grain` sets a gate, so short values give a granular sound.

**Tapestop** can start on beat 4 of a bar. It slows all playheads to zero over one beat. It always ends at the next bar.

**Tunnel** is a tuned feedback comb with a low-pass filter in the loop. The left and right delays are slightly different for stereo width.

## 5. Effects

`Effects.h`. The chain runs on each 32-sample chunk after the voices are summed. `FxChain` holds one instance of each block and runs them in the order that **FX Algo** selects:

- An algorithm is a list of **lanes**. Each lane is a list of blocks in series.
- With more than one lane, each lane gets a copy of the input. The outputs are averaged, so lanes of bypassed effects give unity gain. An empty lane is the dry signal.
- FX Algo is a stepped float (0–7), so the matrix can modulate it. When the rounded value changes, the chain ramps its output to 0 over 128 samples, switches the routing, and ramps back up. Delay and reverb tails keep their state during the switch.

| Algo | Lanes |
|---|---|
| 1 | F D T Y R |
| 2 | D F T Y R |
| 3 | Y R F D T |
| 4 | F D Y R T |
| 5 | R Y T D F |
| 6 | F D T / Y R |
| 7 | (dry) / F D / T Y R |
| 8 | F / D / T / Y / R |

Blocks:

| Stage | Implementation |
|---|---|
| Filter | Stereo TPT state-variable filter (LP / BP / HP), smoothed cutoff, `tanh` pre-drive, dry/wet mix, ± 1 octave stereo cutoff spread |
| Drive | Four curves (soft `tanh`, hard clip, sine fold, asymmetric tube) with up to 40× gain, bias, level normalisation, DC blocker, one-pole tone low-pass, mix, output gain |
| Crush | Bit quantisation (2–16 bit), sample-and-hold rate reduction (1–64×), mix |
| Tunnel | Tuned feedback comb with an adjustable low-pass in the loop and up to one semitone of stereo detune (`Tunnel.h`) |
| Delay | Stereo delay synced to the host tempo, ping-pong crossfeed, high cut and low cut in the feedback, 0.7 Hz wobble (up to 4 ms), ducking by the dry level, `tanh` in the loop, slow glide on tempo changes |
| Reverb | Predelay (up to 200 ms) and low cut on the send, `juce::Reverb` 100 % wet (its internal ×3 wet gain compensated), freeze, dry/wet mix |

Effects that are off (mix 0, crush at 16 bit and rate 0, filter Off) are skipped and cost no CPU.

### 5.1 Solo and mute

Solo and mute are bool host parameters: `ph1_mute`…`ph4_solo` and `smp1_mute`…`smp8_solo`. In each chunk, `updateSoloMute()` calculates which samples and playheads are heard. A sample or playhead is heard if it is not muted and either nothing is soloed or it is soloed. Each sample slot and each playhead has a gain that moves to 0 or 1 in a linear ramp over 128 samples. Each tap multiplies its sample's slot gain by its playhead's gain, ramped per sample inside the chunk. Probes skip points of samples that are not heard. For Source = All, the sequence sample is the first sample that is heard.

### 5.2 Sample levels and per-route effects

**Gains.** `updateSoloMute()` multiplies the solo/mute ramp of each slot by its Pre gain. The Pre gain ramps from the value of the last chunk. A Pre value of −35.9 dB or lower gives gain 0, and the slot counts as not heard (probes skip it, like mute). In the first chunk after `prepare()`, all slot, head and Pre gains start at their targets, so a sample that is muted in a saved session does not play for 128 samples.

**Routes.** A route is one pair (slot, effect mask). The mask has one bit per block (F D T Y R) and is `sampleMask[slot] & headMask[head]`. `BreakEngine` has 10 routes. Each route has its own `FxChain` and a stereo chunk buffer. All are allocated in `prepare()`.

Per chunk:

1. `updateFxMasks()` reads the switch parameters.
2. Each playhead renders its voices through a `RouteTable`. For each slot, the table points to the buffer of the route for (slot, mask). `routeFor()` finds a route or takes a free one, and calls `FxChain::reset()` on it (no allocation). If no route is free, the voice shares a route of the same slot (or route 0) and `routeOverflow` is set.
3. Each active route runs its chain with `settings.enabledMask = mask` (`runLane` skips blocks that are not in the mask), multiplies by its Post gain (ramped), and adds to the output.
4. A route that gets no input stays active until its output is below −100 dB for 2 s. Then it is free.

The audition voice uses the route (slot, sample mask). `vis.activeRoutes` and `vis.routeOverflow` show the state.

Note: a sample without switch changes still gets its own route. So with two samples and drive on, each sample drives its own chain. The sum of the drive outputs is not the same as the drive of the summed signal. This is intended: the Pre fader of one sample does not change the drive of the other.

### 5.3 Trim and pitch

`updateSlotPlay()` runs each chunk, after the matrix (Start, End and Pitch can be modulated). For each slot it sets:

- `trimLo`, `trimHi`: Start and End as 0..1, in order, at least 1 % apart; `trimLoS`, `trimHiS`: the same in samples of the loaded file,
- `pitchF` = 2^(Pitch / 12),
- `varispeed` = Pitch Mode is Varispeed.

Where they act:

| Place | Effect |
|---|---|
| `loopBeatsOf (slot)` | Beats × (hi − lo), divided by `pitchF` in Varispeed. The sequence loop uses it. |
| `onTick` | The sequence position is `trimLoS + inLoop / loopBeats × (trimHiS − trimLoS)`. |
| `triggerPlayhead`, audition | Grain rate = `syncRate × pitchF × 2^(semis / 12)`. In Varispeed the grain speed equals the sequence speed. In Keep length the sequence speed stays and the grains are pitch-shifted. |
| `GrainStart::lo / hi` | The voice wraps inside the trim. A start outside the trim (snapped onset, spray, reverse) is clamped to it. |
| `updateProbes` | Points with `start` outside the trim are not caught. |
| `publish` | Point field 5 (`pointFields` = 6) is 1 inside the trim. The cloud view dims the other points. |

The UI reads the unmodulated Start and End for the trim handles in the sample view.

## 6. LFOs and cloud sample and hold

`Lfo::setPhase()` and `advance()` return true when a new cycle starts. For the S&H and Smooth shapes, the engine then calls `hold()` with a value from `cloudSample()`:

| S&H Source | Value (0..1, mapped to −1..+1) |
|---|---|
| Caught X / Y / Z | Current position of the nearest point that the selected probe holds |
| Caught speed | Speed of that point × 3, clamped |
| Probe X / Y | Live probe position |
| Cloud energy | RMS speed of all points |
| Random | `juce::Random` |

If the probe holds no point, the LFO keeps its last value. Smooth glides from the last value to the new one over the cycle.

## 7. The modulation matrix

The matrix uses the same model as the modulation matrix in Ableton Wavetable and Meld: a list of slots, each with a source, a destination and a bipolar amount.

- 32 slots. Each slot has 3 host parameters: `Mod n Src`, `Mod n Dst`, `Mod n Amount`. Slots 1–16 are in their old place in the layout; slots 17–32 (v0.7) are added at the end of the layout.
- The engine adds `amount × source` to the **normalised** value of the destination. It then clamps the result to 0..1. Several slots can add to one destination.
- Destinations: every float parameter (172 in total). The matrix amounts are not destinations, so the matrix cannot modulate itself.
- Sources (29): LFO 1–4 (bipolar), Macro 1–8, Velocity, Note, Mod Wheel, Aftertouch, Pitch Bend, CC 20–23, Random (new value on each tick), Env Follow (the output level), Cloud Energy, Centroid X/Y, Collisions, Probe 1 X/Y.

Because the slot amounts are host parameters, Ableton can automate the matrix. This gives two levels of modulation:

```
Ableton LFO / clip envelope ──► "Mod 3 Amount" ──► scales how much Cloud Energy moves Tunnel
```

Code: `Source/engine/ModMatrix.h`, `Source/engine/Params.h`.

## 8. The parameter pool

All values are in `Params.h`. In total there are 387 host parameters:

| Group | Count | Notes |
|---|---|---|
| Global | 4 | Amen, Break, Gain, Int BPM |
| Physics | 9 | |
| Stutter / tape / tunnel | 8 | Stutter, Tapestop, Tape Length, Tunnel, Freq, FB, Damp, Spread |
| FX chain | 1 | FX Algo |
| Cloud > sound | 3 | Warp Pitch, Warp Pan, Warp Level |
| Filter | 6 | Type, Cutoff, Resonance, Drive, Mix, Spread |
| Drive / crush | 9 | Type, Drive, Tone, Bias, Mix, Out, Bits, Rate, Crush Mix |
| Delay | 8 | Time, Mix, Feedback, Tone, Width, Low Cut, Wobble, Duck |
| Reverb | 7 | Mix, Size, Damping, Width, Predelay, Low Cut, Freeze |
| Sample solo / mute | 16 | S1–S8 Mute and Solo |
| Sample levels | 16 | S1–S8 Pre and Post (−36..+12 dB, −36 = off) |
| Effect switches | 8 × 5 + 4 × 5 | `smpN_fxF/D/T/Y/R`, `phN_fxF/D/T/Y/R` (bool, default on) |
| Playheads | 4 × 20 | Probe X/Y/Z, Z Weight, Orbit, Orbit Rate, Catch, Density, Jump, Grain, Pitch, Reverse, Level, Pan, Voices, Spray, Width, Source, Mute, Solo |
| Macros | 8 | Free values. Use them as matrix sources and map them in Ableton. |
| LFOs | 4 × 5 | Rate, Shape, Sync, S&H Source, S&H Probe |
| Clock | 4 | Quantize, Run Mode, Note Mode, Snap |
| Sample trim and pitch | 8 × 4 | S1–S8 Start, End (%), Pitch (st), Pitch Mode (choice: Varispeed, Keep length) |
| Matrix | 32 × 3 | |

Each parameter also has a **group** (the UI section it is in) and a **help text** (shown in the info bar). Both are in `Params.h`, next to the range.

The per-slot Beats values are not host parameters. They are saved in the plugin state with the sample paths.

To add a parameter:

1. Add one line to `floatSpecs()` in `Params.h`, **at the end**, with a group and a help text. It becomes a host parameter and a matrix destination at the same time.
2. In `BreakEngine::prepare()`, store its index. In the engine, read it with `p(index)`. This gives the modulated value.
3. The section for its group shows it automatically, with modulation display and help.

**Note:** if you add or remove float parameters, the matrix destination list changes, and saved destinations can point to a different parameter. Add new parameters at the end of `floatSpecs()` to keep old sessions correct.

## 9. MIDI

| Input | Effect |
|---|---|
| Notes from C1 (36) up | Depends on **Note Mode**. Trigger (default): the next free playhead jumps to slice `(note − 36) mod slices` of its sequence sample once, then follows the grid. Hold: the playhead stays on that slice while you hold the key (it skips ticks, so the cloud has no effect). Off: no jump. |
| Velocity, note number | Sources |
| CC 1 | Mod Wheel source |
| CC 20–23 | CC sources |
| Channel pressure, poly aftertouch | Aftertouch source |
| Pitch bend | Source (0.5 = centre) |

**Run Mode:**

- **Free:** always runs. It uses the host tempo, or `Int BPM` when the host gives no tempo.
- **Transport** (default): runs only when the host plays. It follows the host beat position. If the host gives no beat position (standalone app), it runs like Free.
- **Gate:** runs while you hold a note. The first note resets the clock to beat 0.

## 10. Threads

| Thread | Owns |
|---|---|
| Audio | The engine, the physics state, and the point positions |
| Message (UI) | Loading and analysis, the waveform peaks, and the file chooser |

- **Sample pool change:** the message thread analyses the new sample and builds a new `SampleSet` (it shares the unchanged `SampleData` objects). It then swaps an atomic pointer. It keeps the old set for 2 s before it deletes it. The audio thread never waits. On the swap, voices that play a sample that is still in the set keep playing. Voices that play a removed sample stop.
- **Modulation display:** after each block, the engine writes the modulated value of every destination to `VisualState::modNorm`. The UI reads these at 30 fps.
- **Visual state:** the audio thread writes point positions, probes and source values to relaxed atomics in `VisualState`. The UI reads them at 60 fps. Small tearing between points is acceptable.
- **Restore state:** `setStateInformation` only stores the sample paths and beats. A timer on the message thread loads them (`processPendingLoads()`). A file that does not load becomes a **missing** slot: it keeps its path and beats, it is saved again, and it does not take part in the cloud.

### 10.1 Loading files

`engine/AudioFileReading.h`, `readAudioFile()`:

1. `AudioFormatManager::createReaderFor (File)`. JUCE opens files with full sharing on Windows (`FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE`).
2. If that gives no reader or 1024 samples or fewer, read all bytes (`File::loadFileAsData`, then `std::ifstream`), and try the readers again from memory. RIFF data goes to the WAV reader only.
3. For RIFF/WAVE data, `readWavLenient()` walks the chunks, reads `fmt ` (PCM 8/16/24/32-bit, float 32/64-bit, also WAVE_FORMAT_EXTENSIBLE), and takes the data size from the real file size when the header says 0, 0xFFFFFFFF or more than the file has. This is the state Live leaves a WAV file in while the file is still open after recording.

Every result has a reason text. The processor shows it in the top bar (`loadMessage`) and appends it to `%APPDATA%\breakCloud\breakCloud.log`.

Drops: the editor is a `FileDragAndDropTarget` and a `TextDragAndDropTarget`, and accepts any file. `addSamples()` expands folders, maps `.asd` files to their audio file, fills free slots in order, and reports how many loaded and why the others failed.

JUCE on Windows receives only `CF_HDROP` (file lists) and `CF_UNICODETEXT` drags. A drag source that offers only virtual files (`CFSTR_FILEDESCRIPTOR`) does not arrive at all, so breakCloud cannot show a message for it. For such a source, use **+ ADD** or drop the file from Explorer.

## 11. User interface

The design follows patterns from plugins that show a lot of information:

| Pattern | Seen in | In breakCloud |
|---|---|---|
| Modulation range around the control, coloured by modulation | FabFilter, Bitwig, Massive | Amber band outside the knob (or under the slider) |
| Live modulated value on the control | Bitwig, Vital | Amber dot that moves with the modulation |
| Collapsible groups of modules | Kilohearts Phase Plant / Snap Heap | Accordion sections with reset |
| Macros always visible | Phase Plant | Performance strip at the bottom |
| Hover help | Ableton Info View, Max for Live annotations | Own info bar (see below) |
| Grain positions on the waveform | Audio Damage Quanta | One line per voice in the sample lanes |

**Ableton Info View.** Live shows Info View text for its own devices. Max for Live devices set it with the `annotation` attribute of their UI objects. A VST3 has no way to send help text to Live: Live only gets the parameter names, units and ranges. So breakCloud has its own info bar. A Max for Live wrapper device that hosts breakCloud could add annotations, but it could only describe the controls of the wrapper, not the plugin window.

**How the modulation range is calculated.** For each destination, the UI adds the amounts of all slots that target it. A bipolar source (LFO) with amount `a` adds `−|a| .. +|a|`. A unipolar source adds `0 .. a`. The range starts at the current knob position and is clamped to 0..1. This matches what the engine can reach.

**Typing values.** `ModSlider` handles right-click (Ctrl-click on macOS): it opens a `TextEditor` on the control with the current value text. Enter and focus loss commit the value through `RangedAudioParameter::getValueForText` inside a change gesture, so the host records it. Escape cancels. The editor is deleted asynchronously, because the commit runs inside one of its own callbacks.

**Point inspector.** `CloudView::mouseMove` finds the nearest projected point within 7 px. It reads the immutable fields of that point (start, slice, home) from the processor's current `SampleSet`, and the live position from `VisualState`. It writes a title and help text to its own properties before the editor's hover listener runs, so the info bar shows the point. A click without a drag stores the point index in `auditionRequest`. The engine picks it up at the next chunk and plays the grain once on a separate voice (350 ms, original pitch). The audition goes through the effect chain.

**Cloud on / off and split.** The editor keeps three UI properties in the plugin state: `cloudVisible`, `sampleShare` (the part of the left area for the sample view, 0.1 to 0.85) and the sample view's `sampleViewMode` and `sampleViewSlot`. A hidden `CloudView` stops its 60 fps timer (`visibilityChanged`). The views test their own visible flag (`isVisible()`), not `isShowing()`: they are made before the editor is on screen, when `isShowing()` is still false. The timer callbacks skip drawing while the editor is not on screen. The engine does not change: physics and probes run whether the cloud is drawn or not.

**Sample view.** `SampleView` reads `slotInfo` (message thread) for peaks, onsets and names, and `VisualState` for the playing voices. Lanes have a minimum height of 40 px and scroll with the mouse wheel. Focus draws one sample at full size. A click on its waveform calls `pointAtPosition()` (the point whose grain contains that position) and auditions that point.

**Hover tracking.** Every control sets a `paramId` property (or `helpTitle` and `help` for other areas). The editor listens to mouse moves on all child components, walks up the component tree to the first component with one of these properties, and shows it in the info bar.

## 12. Ableton Live 12 workflow

1. Put breakCloud on a MIDI track as an instrument.
2. Drop one or more breaks onto the cloud view. breakCloud estimates `Beats` for each sample from its length (it assumes 4/4 at 90–180 bpm). If the tempo is wrong, set `Beats` in the Samples section.
3. Select **Transport** run mode to lock to the Live arrangement or session clock.
4. Click **Configure** on the device and touch the controls that you want to see in the Live device panel. Use these for MIDI mapping (Ctrl+M) and for Push.
5. Use Max for Live modulators (LFO, Shaper, Envelope Follower) to map to any parameter. This includes the matrix amounts.
6. Draw automation for any parameter in the clip or arrangement envelopes.

## 13. Research directions

These are ideas for the next steps. The code does not do them yet.

- **Better features.** Use MFCCs or a small embedding, and then reduce to 3D with PCA or UMAP. Points with a similar sound then group together.
- **More probe shapes.** Use lines (scanners), planes, or probes that follow the cloud centroid.
- **Point-to-point forces.** Let points repel each other, or connect neighbours with springs. Then a kick spreads through the cloud like a wave.
- **Per-voice modulation.** Give each playhead its own matrix context, with sources such as "this playhead's caught point loudness".
- **Drag-and-drop modulation.** Drag a source from the matrix onto a knob to make a slot (as in Vital and FabFilter).
- **Cloud layouts per sample.** Offset each sample in depth, or give each sample its own small cube, so the probes can target one sample by position.
- **Sample-aware notes.** Map MIDI octaves to sample slots.
- **Mod matrix grid view.** Add a grid (sources × destinations) as a second view of the same 32 slots.
- **GPU cloud.** Move the drawing to OpenGL when the point count goes above about 5,000.
- **MPE.** Use per-note pressure and slide as sources for the playhead that the note owns.
