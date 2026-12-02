# breakCloud architecture

breakCloud is a research instrument. It slices a drum break, puts each grain of the break into a 3D point cloud, and moves the points with physics. Probes catch points, and the caught points tell the playheads where to jump. All controls are host parameters. A mod matrix connects internal sources (LFOs, MIDI, physics) to all of them.

The reference is the Infinite Digits AMENBREAK VST (auto-slice, multi-playhead, probabilistic re-triggers, reverse / stutter / tapestop / tunnel). breakCloud keeps that idea and adds two layers: the point cloud with physics, and a matrix-based modulation pool.

## 1. Signal flow

The engine runs on the audio thread. It works in chunks of 32 samples (about 0.7 ms at 48 kHz). Each chunk does these steps in this order:

```
MIDI in ──► sources ──► mod matrix ──► physics step ──► probes / collisions
                                                            │
host clock ──► grid tick? ──► choose target (sequence or caught point) ──► playheads ──► tunnel ──► gain ──► out
                                                                                             │
                                                                     env follower ◄──────────┘ (feeds back as a source)
```

Code: `Source/engine/BreakEngine.cpp`, function `process()`.

## 2. The point cloud

When you load a sample, `SampleAnalysis.cpp` does two things:

1. **Onset detection.** It finds hits with log-energy flux and an adaptive threshold. These onsets are the slices. If it finds fewer than 4 hits, it uses 16 equal slices.
2. **Point sampling.** It cuts the sample into grains (up to 1024 points, a minimum of 256 samples apart). For each grain it calculates features:

| Axis | Feature | Meaning |
|---|---|---|
| x | position in the sample | time, left to right |
| y | spectral centroid (log, normalised) | dark at the bottom, bright at the top |
| z | RMS loudness | quiet at the back, loud at the front |

This feature position is the **home** of the point. Each point also keeps its sample start and its slice index.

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

**Why physics matters:** the probes catch points **by position**, but each point plays **its own grain**. When physics moves points away from home, the map from space to sound changes. A probe at the "start of bar 2" location can catch a snare from bar 4. The springs pull everything back, so the pattern changes over time and does not stay random.

Physics also feeds the matrix. Four sources come from it:

- **Cloud Energy:** RMS velocity of all points
- **Centroid X / Y:** the centre of mass of the cloud
- **Collisions:** catches per second (60 per second = 1.0)

## 4. Probes and playheads

There are 4 playheads. Each playhead has one probe in the cloud.

- The probe moves on an orbit: `Probe X/Y` is the centre, `Orbit` is the radius, `Orbit Rate` is the speed.
- `Catch` is the catch radius. In each chunk, the probe finds the nearest point in the x/y plane.
- When the probe catches a new, calm point, it kicks the point away and the point glows. A point that glows cannot be kicked again until it calms down (about 0.35 s).

On each grid tick (`Quantize`: 1/4 to 1/32), each active playhead does this:

1. Roll `Density`. If the roll fails, keep playing.
2. Roll `Jump × Amen × 2`. If the roll succeeds and the probe holds a point, jump to that point. With `Snap` on, jump to the start of that point's slice.
3. If not, jump to the correct position in the break for this beat. This keeps the break in time with the host.
4. Apply `Break` effects: octave jumps, reverse, and stutter loops (1/2, 1/3, 1/4 or 1/8 of a tick).

Each playhead has a pool of 4 taps. A re-trigger starts a new tap and fades the old tap out over 4 ms. This prevents clicks. `Grain` sets a gate, so short values give a granular sound.

**Tapestop** can start on beat 4 of a bar. It slows all playheads to zero over one beat. It always ends at the next bar.

**Tunnel** is a tuned feedback comb with a low-pass filter in the loop. The left and right delays are slightly different for stereo width.

## 5. The modulation matrix

The matrix uses the same model as the modulation matrix in Ableton Wavetable and Meld: a list of slots, each with a source, a destination and a bipolar amount.

- 16 slots. Each slot has 3 host parameters: `Mod n Src`, `Mod n Dst`, `Mod n Amount`.
- The engine adds `amount × source` to the **normalised** value of the destination. It then clamps the result to 0..1. Several slots can add to one destination.
- Destinations: every float parameter (78 in total). The matrix amounts are not destinations, so the matrix cannot modulate itself.
- Sources (29): LFO 1–4 (bipolar), Macro 1–8, Velocity, Note, Mod Wheel, Aftertouch, Pitch Bend, CC 20–23, Random (new value on each tick), Env Follow (the output level), Cloud Energy, Centroid X/Y, Collisions, Probe 1 X/Y.

Because the slot amounts are host parameters, Ableton can automate the matrix. This gives two levels of modulation:

```
Ableton LFO / clip envelope ──► "Mod 3 Amount" ──► scales how much Cloud Energy moves Tunnel
```

Code: `Source/engine/ModMatrix.h`, `Source/engine/Params.h`.

## 6. The parameter pool

All values are in `Params.h`. In total there are about 140 host parameters:

| Group | Count | Notes |
|---|---|---|
| Global | 4 | Amen, Break, Gain, Int BPM |
| Physics | 9 | |
| Effects | 5 | |
| Playheads | 4 × 12 | Probe X/Y, Orbit, Orbit Rate, Catch, Density, Jump, Grain, Pitch, Reverse, Level, Pan |
| Macros | 8 | Free values. Use them as matrix sources and map them in Ableton. |
| LFOs | 4 × 3 | Rate, Shape, Sync |
| Clock | 4 | Quantize, Run Mode, Beats, Snap |
| Matrix | 16 × 3 | |

To add a parameter:

1. Add one line to `floatSpecs()` in `Params.h`. It becomes a host parameter and a matrix destination at the same time.
2. In `BreakEngine::prepare()`, store its index. In the engine, read it with `p(index)`. This gives the modulated value.
3. The **Pool** or **Playheads** tab shows it automatically.

**Note:** if you add or remove float parameters, the matrix destination list changes, and saved destinations can point to a different parameter. Add new parameters at the end of `floatSpecs()` to keep old sessions correct.

## 7. MIDI

| Input | Effect |
|---|---|
| Notes from C1 (36) up | Play slice `(note − 36) mod slices` on the next free playhead. The playhead stays on that slice while you hold the key. |
| Velocity, note number | Sources |
| CC 1 | Mod Wheel source |
| CC 20–23 | CC sources |
| Channel pressure, poly aftertouch | Aftertouch source |
| Pitch bend | Source (0.5 = centre) |

**Run Mode:**

- **Free:** always runs. It uses the host tempo, or `Int BPM` when the host gives no tempo.
- **Transport:** runs only when the host plays. It follows the host beat position.
- **Gate:** runs while you hold a note. The first note resets the clock to beat 0.

## 8. Threads

| Thread | Owns |
|---|---|
| Audio | The engine, the physics state, and the point positions |
| Message (UI) | Loading and analysis, the waveform peaks, and the file chooser |

- **New sample:** the message thread builds a new `SampleData`. It then swaps an atomic pointer. It keeps the old data for 2 s before it deletes it. The audio thread never waits.
- **Visual state:** the audio thread writes point positions, probes and source values to relaxed atomics in `VisualState`. The UI reads them at 60 fps. Small tearing between points is acceptable.
- **Restore state:** `setStateInformation` only stores the sample path. A timer on the message thread loads it.

## 9. Ableton Live 12 workflow

1. Put breakCloud on a MIDI track as an instrument.
2. Drop a break onto the cloud view. breakCloud estimates `Beats` from the length (it assumes 4/4 at 90–180 bpm). If the tempo is wrong, set `Beats` manually.
3. Select **Transport** run mode to lock to the Live arrangement or session clock.
4. Click **Configure** on the device and touch the controls that you want to see in the Live device panel. Use these for MIDI mapping (Ctrl+M) and for Push.
5. Use Max for Live modulators (LFO, Shaper, Envelope Follower) to map to any parameter. This includes the matrix amounts.
6. Draw automation for any parameter in the clip or arrangement envelopes.

## 10. Research directions

These are ideas for the next steps. The code does not do them yet.

- **Better features.** Use MFCCs or a small embedding, and then reduce to 3D with PCA or UMAP. Points with a similar sound then group together.
- **More probe shapes.** Use lines (scanners), planes, or probes that follow the cloud centroid.
- **Point-to-point forces.** Let points repel each other, or connect neighbours with springs. Then a kick spreads through the cloud like a wave.
- **Per-voice modulation.** Give each playhead its own matrix context, with sources such as "this playhead's caught point loudness".
- **Mod matrix grid view.** Add an Ableton-style grid (sources × destinations) as a second view of the same 16 slots.
- **GPU cloud.** Move the drawing to OpenGL when the point count goes above about 5,000.
- **MPE.** Use per-note pressure and slide as sources for the playhead that the note owns.
