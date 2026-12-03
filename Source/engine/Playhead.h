#pragma once
// A playhead has up to kMaxVoices grain voices. Each voice is a small pool of
// "taps". A retrigger starts a new tap and fades the old one out over a few ms,
// so retriggers have no clicks. Each tap remembers its own sample, gain and
// stereo position, so voices can play different samples at the same time.

#include "SampleData.h"
#include <array>
#include <climits>
#include <cmath>

namespace bc
{
struct GrainStart
{
    const SampleData* sample = nullptr;
    double pos = 0.0;       // start, in samples
    double rate = 1.0;      // source samples per output sample (negative = reverse)
    int gate = INT_MAX;     // grain length in output samples
    double loopLen = 0.0;   // stutter loop length in source samples (0 = off)
    float amp = 1.0f;       // voice gain
    float spread = 0.0f;    // -1..1 position in the voice stereo spread
    float panOffset = 0.0f; // extra pan from the point's sideways displacement (Warp Pan)
    int slot = 0;           // sample pool slot (for solo / mute gain)
    double lo = 0.0, hi = 0.0; // trim range in samples; the grain wraps inside it (hi <= lo = the whole sample)
};

/** Where each sample slot's grains go for one chunk: the buffers of an effect route. */
struct RouteTable
{
    float* L[kNumSamples] {};
    float* R[kNumSamples] {};
};

/** Gain ramps for one chunk, per sample slot: from start[slot] to end[slot]. Used for solo / mute and Pre. */
struct SlotGains
{
    float start[kNumSamples];
    float end[kNumSamples];
};

class Voice
{
public:
    void prepare (int xfadeSamples) { xfade = xfadeSamples; for (auto& t : taps) t = {}; }

    void trigger (const GrainStart& g)
    {
        if (g.sample == nullptr || g.sample->length() <= 1) return;
        fadeOut (taps[(size_t) cur]);

        int pick = -1;
        float quietest = 2.0f;
        for (int i = 0; i < (int) taps.size(); ++i)
        {
            if (i == cur) continue;
            if (! taps[(size_t) i].active) { pick = i; break; }
            if (taps[(size_t) i].gain < quietest) { quietest = taps[(size_t) i].gain; pick = i; }
        }
        cur = pick;

        Tap& t = taps[(size_t) cur];
        t = {};
        t.g = g;
        t.active = true;
        const double len = (double) g.sample->length();
        if (! (t.g.hi > t.g.lo)) { t.g.lo = 0.0; t.g.hi = len; }
        t.g.lo = juce::jlimit (0.0, len - 1.0, t.g.lo);
        t.g.hi = juce::jlimit (t.g.lo + 1.0, len, t.g.hi);
        // A start outside the trim (snapped onset, spray, reverse start) is moved to the nearest edge
        t.pos = juce::jlimit (t.g.lo, t.g.hi - 1.0, std::fmod (g.pos + len, len));
        t.step = 1.0f / (float) xfade;
        t.loopStart = t.pos;
    }

    void stop() { for (auto& t : taps) fadeOut (t); }

    /** Fade out taps that play a sample which is no longer in the set. */
    void dropMissing (const SampleSet& set)
    {
        for (auto& t : taps)
            if (t.active && ! set.contains (t.g.sample))
                t = {};   // the sample may be freed soon: cut, do not fade
    }

    bool isActive() const { for (auto& t : taps) if (t.active) return true; return false; }

    const SampleData* currentSample() const { return taps[(size_t) cur].active ? taps[(size_t) cur].g.sample : nullptr; }
    double position() const { return taps[(size_t) cur].active ? taps[(size_t) cur].pos : -1.0; }

    /** Bit s set = a tap of this voice plays sample slot s. */
    int slotsInUse() const
    {
        int bits = 0;
        for (auto& t : taps) if (t.active) bits |= 1 << juce::jlimit (0, kNumSamples - 1, t.g.slot);
        return bits;
    }

    void render (const RouteTable& rt, int n, float level, float pan, float width, float rateMul, const SlotGains& sg)
    {
        for (int i = 0; i < (int) taps.size(); ++i)
        {
            Tap& t = taps[(size_t) i];
            if (! t.active) continue;

            const int sl = juce::jlimit (0, kNumSamples - 1, t.g.slot);
            float* L = rt.L[sl];
            float* R = rt.R[sl];
            if (L == nullptr || R == nullptr) continue;
            float mg = sg.start[sl];
            const float mgStep = (sg.end[sl] - sg.start[sl]) / (float) juce::jmax (1, n);

            const auto* sd = t.g.sample;
            const int len = sd->length();
            const float p = juce::jlimit (-1.0f, 1.0f, pan + width * t.g.spread + t.g.panOffset);
            const float a = (p + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
            const float gL = level * t.g.amp * std::cos (a);
            const float gR = level * t.g.amp * std::sin (a);
            const double inc = t.g.rate * rateMul;
            const bool isCur = (i == cur);

            for (int s = 0; s < n && t.active; ++s)
            {
                L[s] += read (*sd, 0, t.pos, len) * t.gain * gL * mg;
                R[s] += read (*sd, 1, t.pos, len) * t.gain * gR * mg;
                mg += mgStep;

                t.pos += inc;
                if (t.pos >= t.g.hi || t.pos < t.g.lo) t.pos = wrap (t.pos, t.g.lo, t.g.hi);   // stay inside the trim

                t.gain += t.step;
                if (t.step > 0 && t.gain >= 1.0f) { t.gain = 1.0f; t.step = 0.0f; }
                if (t.step < 0 && t.gain <= 0.0f) { t.gain = 0.0f; t.active = false; break; }

                if (++t.age == t.g.gate) fadeOut (t);

                if (isCur && t.g.loopLen > 0.0 && t.step >= 0.0f)
                {
                    t.travelled += std::abs (inc);
                    if (t.travelled >= t.g.loopLen)
                    {
                        // Stutter: restart the loop on a new tap. The rest of this chunk
                        // is rendered by the new tap on the next chunk (max 32 samples later).
                        GrainStart g = t.g;
                        g.pos = t.loopStart;
                        trigger (g);
                        break;
                    }
                }
            }
        }
    }

private:
    struct Tap
    {
        GrainStart g;
        double pos = 0, loopStart = 0, travelled = 0;
        float gain = 0, step = 0;
        int age = 0;
        bool active = false;
    };

    static double wrap (double pos, double lo, double hi)
    {
        const double w = hi - lo;
        double r = std::fmod (pos - lo, w);
        if (r < 0) r += w;
        return lo + r;
    }

    void fadeOut (Tap& t) const
    {
        if (t.active && t.step >= 0.0f)
            t.step = -juce::jmax (t.gain, 1.0e-4f) / (float) xfade;
    }

    static float read (const SampleData& sd, int ch, double pos, int len)
    {
        const int c = juce::jmin (ch, sd.audio.getNumChannels() - 1);
        const auto* d = sd.audio.getReadPointer (c);
        const int i0 = juce::jlimit (0, len - 1, (int) pos);
        const int i1 = i0 + 1 < len ? i0 + 1 : 0;
        const float f = (float) (pos - i0);
        return d[i0] + (d[i1] - d[i0]) * f;
    }

    std::array<Tap, 4> taps {};
    int cur = 0;
    int xfade = 192;
};

class Playhead
{
public:
    void prepare (double sr)
    {
        const int xf = juce::jmax (1, (int) (0.004 * sr));
        for (auto& v : voices) v.prepare (xf);
    }

    void trigger (int voice, const GrainStart& g) { voices[(size_t) voice].trigger (g); }

    /** Stop the voices from `first` up (used when the voice count drops). */
    void stopFrom (int first) { for (int v = first; v < kMaxVoices; ++v) voices[(size_t) v].stop(); }
    void stop() { stopFrom (0); }
    void dropMissing (const SampleSet& set) { for (auto& v : voices) v.dropMissing (set); }

    bool isActive() const { for (auto& v : voices) if (v.isActive()) return true; return false; }
    const Voice& voice (int v) const { return voices[(size_t) v]; }

    int slotsInUse() const
    {
        int bits = 0;
        for (auto& v : voices) bits |= v.slotsInUse();
        return bits;
    }

    void render (const RouteTable& rt, int n, float level, float pan, float width, float rateMul, const SlotGains& sg)
    {
        for (auto& v : voices)
            if (v.isActive())
                v.render (rt, n, level, pan, width, rateMul, sg);
    }

private:
    std::array<Voice, kMaxVoices> voices;
};
} // namespace bc
