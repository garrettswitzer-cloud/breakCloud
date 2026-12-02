#pragma once
// Built-in effects and the effect chain.
// Five blocks: F = Filter, D = Drive + Crush, T = Tunnel, Y = Delay, R = Reverb.
// FX Algo selects one of 8 routings (series and parallel). It can be modulated;
// the chain fades out for ~3 ms, switches, and fades in, so a change does not click.

#include <juce_audio_basics/juce_audio_basics.h>
#include "Tunnel.h"
#include "Params.h"
#include <vector>
#include <cmath>

namespace bc
{
constexpr int kFxMaxChunk = 64;

inline float onePoleCoef (float hz, double sr) { return 1.0f - std::exp (-juce::MathConstants<float>::twoPi * hz / (float) sr); }

//==============================================================================
/** Stereo state-variable filter (TPT). type: 0 off, 1 LP, 2 BP, 3 HP. */
class SvFilter
{
public:
    void prepare (double sampleRate) { sr = sampleRate; for (auto& v : ic1) v = 0; for (auto& v : ic2) v = 0; cut = 20000.0f; }

    void process (float* L, float* R, int n, int type, float cutoffHz, float res, float drive, float mix, float spreadOct)
    {
        if (type == 0 || mix < 1.0e-4f) { for (auto& v : ic1) v = 0; for (auto& v : ic2) v = 0; return; }

        const float target = juce::jlimit (20.0f, (float) (sr * 0.45), cutoffHz);
        const float k = 2.0f - 1.96f * juce::jlimit (0.0f, 1.0f, res);
        const float preGain = 1.0f + drive * 9.0f;
        const float spreadMul[2] = { std::pow (2.0f, -0.5f * spreadOct), std::pow (2.0f, 0.5f * spreadOct) };
        float* io[2] = { L, R };

        for (int s = 0; s < n; ++s)
        {
            cut += (target - cut) * 0.02f;
            for (int c = 0; c < 2; ++c)
            {
                const float fc = juce::jlimit (20.0f, (float) (sr * 0.45), cut * spreadMul[c]);
                const float g = std::tan (juce::MathConstants<float>::pi * fc / (float) sr);
                const float a1 = 1.0f / (1.0f + g * (g + k));
                const float a2 = g * a1, a3 = g * a2;

                const float dry = io[c][s];
                const float v0 = drive > 0.001f ? std::tanh (dry * preGain) / std::tanh (preGain) : dry;
                const float v3 = v0 - ic2[c];
                const float v1 = a1 * ic1[c] + a2 * v3;
                const float v2 = ic2[c] + a2 * ic1[c] + a3 * v3;
                ic1[c] = 2.0f * v1 - ic1[c];
                ic2[c] = 2.0f * v2 - ic2[c];
                const float wet = type == 1 ? v2 : (type == 2 ? v1 * k : v0 - k * v1 - v2);
                io[c][s] = dry + (wet - dry) * mix;
            }
        }
    }

private:
    double sr = 44100.0;
    float ic1[2] {}, ic2[2] {};
    float cut = 20000.0f;
};

//==============================================================================
/** Drive (4 curves, bias, tone, mix, output) followed by the crusher (bits, rate, mix). */
class DriveCrush
{
public:
    struct Params { float drive = 0, tone = 0.6f, bias = 0, mix = 1, outDb = 0; int type = 0; float bits = 16, rate = 0, crushMix = 1; };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (auto& v : lp) v = 0;
        for (auto& v : hold) v = 0;
        for (auto& v : dcX) v = 0;
        for (auto& v : dcY) v = 0;
        holdCount = 0.0f;
    }

    void process (float* L, float* R, int n, const Params& p)
    {
        float* io[2] = { L, R };

        if (p.drive > 0.001f && p.mix > 1.0e-4f)
        {
            const float gain = std::pow (40.0f, p.drive);
            const float a = onePoleCoef (800.0f * std::pow (20.0f, p.tone), sr);
            const float out = juce::Decibels::decibelsToGain (p.outDb);
            const float bias = p.bias * 0.5f;
            const float norm = 1.0f / juce::jmax (0.2f, std::abs (shape (gain * 0.7f + bias, p.type) - shape (bias, p.type)));
            const float dcR = 1.0f - onePoleCoef (10.0f, sr);

            for (int c = 0; c < 2; ++c)
                for (int s = 0; s < n; ++s)
                {
                    const float dry = io[c][s];
                    const float y = (shape (dry * gain + bias, p.type) - shape (bias, p.type)) * norm * 0.7f;
                    // DC blocker (bias adds an offset)
                    const float hp = y - dcX[c] + dcR * dcY[c];
                    dcX[c] = y; dcY[c] = hp;
                    lp[c] += (hp - lp[c]) * a;
                    io[c][s] = (dry + (lp[c] - dry) * p.mix) * out;
                }
        }

        const bool crushBits = p.bits < 15.9f;
        const bool crushRate = p.rate > 0.001f;
        if ((! crushBits && ! crushRate) || p.crushMix < 1.0e-4f) return;

        const float step = std::pow (2.0f, 1.0f - p.bits);
        const float holdLen = 1.0f + p.rate * p.rate * 63.0f;
        for (int s = 0; s < n; ++s)
        {
            holdCount -= 1.0f;
            if (holdCount <= 0.0f || ! crushRate)
            {
                holdCount += holdLen;
                for (int c = 0; c < 2; ++c)
                {
                    float v = io[c][s];
                    if (crushBits) v = std::round (v / step) * step;
                    hold[c] = v;
                }
            }
            for (int c = 0; c < 2; ++c) io[c][s] += (hold[c] - io[c][s]) * p.crushMix;
        }
    }

private:
    static float shape (float x, int type)
    {
        switch (type)
        {
            case 1:  return juce::jlimit (-1.0f, 1.0f, x);                                   // hard clip
            case 2:  return std::sin (juce::MathConstants<float>::halfPi * x);               // wave fold
            case 3:  return x >= 0.0f ? std::tanh (x) : std::tanh (x * 0.6f) / 0.6f * 0.8f;  // tube (asymmetric)
            default: return std::tanh (x);                                                   // soft
        }
    }

    double sr = 44100.0;
    float lp[2] {}, hold[2] {}, dcX[2] {}, dcY[2] {};
    float holdCount = 0.0f;
};

//==============================================================================
/** Tempo-synced stereo delay: ping-pong width, tone, low cut, wobble and ducking. */
class SyncDelay
{
public:
    struct Params { float mix = 0, beats = 0.75f, fb = 0.4f, tone = 0.6f, width = 0.7f, lowCut = 120, wobble = 0, duck = 0; double bpm = 120; };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        size = (int) juce::nextPowerOfTwo ((int) (sr * 8.0));
        mask = size - 1;
        for (auto& b : buf) b.assign ((size_t) size, 0.0f);
        w = 0;
        for (auto& v : lp) v = 0;
        for (auto& v : low) v = 0;
        delay = (float) (sr * 0.25); env = 0.0f; wobPhase = 0.0;
    }

    /** Clears the buffer without allocating. */
    void reset()
    {
        for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f);
        for (auto& v : lp) v = 0;
        for (auto& v : low) v = 0;
        env = 0.0f; active = false;
    }

    void process (float* L, float* R, int n, const Params& p)
    {
        if (p.mix < 1.0e-4f && ! active) return;
        active = p.mix >= 1.0e-4f;

        const float target = juce::jlimit (16.0f, (float) size - 4.0f, (float) (p.beats * 60.0 / juce::jmax (20.0, p.bpm) * sr));
        const float aLp = onePoleCoef (500.0f * std::pow (32.0f, p.tone), sr);
        const float aLow = onePoleCoef (p.lowCut, sr);
        const float cross = juce::jlimit (0.0f, 1.0f, p.width);
        const float wobDepth = p.wobble * 0.004f * (float) sr;
        const float envRel = std::exp (-1.0f / (0.08f * (float) sr));

        for (int s = 0; s < n; ++s)
        {
            delay += (target - delay) * 0.0005f;
            wobPhase += 0.7 / sr;
            if (wobPhase >= 1.0) wobPhase -= 1.0;
            const float wob = wobDepth * (0.5f + 0.5f * std::sin (juce::MathConstants<float>::twoPi * (float) wobPhase));
            const float d = delay + wob;

            const float taps[2] = { read (0, d), read (1, d) };
            float fb[2];
            for (int c = 0; c < 2; ++c)
            {
                lp[c] += (taps[c] - lp[c]) * aLp;     // tone: high cut
                low[c] += (lp[c] - low[c]) * aLow;    // low part, removed below
                fb[c] = lp[c] - low[c];
            }

            const float inL = L[s], inR = R[s];
            const float monoIn = 0.5f * (inL + inR);
            buf[0][(size_t) w] = std::tanh ((1.0f - cross) * (inL + p.fb * fb[0]) + cross * (monoIn + p.fb * fb[1]));
            buf[1][(size_t) w] = std::tanh ((1.0f - cross) * (inR + p.fb * fb[1]) + cross * (p.fb * fb[0]));
            w = (w + 1) & mask;

            env = juce::jmax (std::abs (monoIn), env * envRel);
            const float duckGain = 1.0f - p.duck * juce::jlimit (0.0f, 1.0f, env * 4.0f);

            L[s] = inL + p.mix * duckGain * taps[0];
            R[s] = inR + p.mix * duckGain * taps[1];
        }
    }

private:
    float read (int c, float d) const
    {
        const float rp = (float) w - d;
        const int i0 = (int) std::floor (rp);
        const float f = rp - (float) i0;
        const float x0 = buf[c][(size_t) (i0 & mask)], x1 = buf[c][(size_t) ((i0 + 1) & mask)];
        return x0 + (x1 - x0) * f;
    }

    double sr = 44100.0, wobPhase = 0.0;
    std::vector<float> buf[2];
    int size = 0, mask = 0, w = 0;
    float lp[2] {}, low[2] {};
    float delay = 1000.0f, env = 0.0f;
    bool active = false;
};

//==============================================================================
/** Reverb: predelay and low cut on the send, juce::Reverb (Freeverb) for the tail, freeze. */
class SpaceReverb
{
public:
    struct Params { float mix = 0, size = 0.6f, damp = 0.5f, width = 1, predelayMs = 10, lowCut = 200, freeze = 0; };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        reverb.setSampleRate (sampleRate);
        reverb.reset();
        pdSize = (int) juce::nextPowerOfTwo ((int) (sr * 0.25) + 4);
        for (auto& b : pd) b.assign ((size_t) pdSize, 0.0f);
        pdW = 0;
        for (auto& v : low) v = 0;
    }

    /** Clears the tail without allocating (safe on the audio thread). */
    void reset()
    {
        reverb.reset();
        for (auto& b : pd) std::fill (b.begin(), b.end(), 0.0f);
        for (auto& v : low) v = 0;
        active = false;
    }

    void process (float* L, float* R, int n, const Params& p)
    {
        if (p.mix < 1.0e-4f)
        {
            if (active) { reverb.reset(); active = false; }
            return;
        }
        active = true;

        juce::Reverb::Parameters rp;
        rp.roomSize = p.size;
        rp.damping = p.damp;
        rp.width = p.width;
        rp.wetLevel = 1.0f / 3.0f;   // juce::Reverb scales wet by 3 inside
        rp.dryLevel = 0.0f;
        rp.freezeMode = p.freeze > 0.5f ? 1.0f : 0.0f;
        reverb.setParameters (rp);

        const int pdSamples = juce::jlimit (0, pdSize - 2, (int) (p.predelayMs * 0.001f * (float) sr));
        const float aLow = onePoleCoef (p.lowCut, sr);
        float wl[kFxMaxChunk], wr[kFxMaxChunk];
        float* in[2] = { L, R };
        float* wet[2] = { wl, wr };

        for (int s = 0; s < n; ++s)
        {
            for (int c = 0; c < 2; ++c)
            {
                pd[c][(size_t) pdW] = in[c][s];
                const float x = pd[c][(size_t) ((pdW - pdSamples) & (pdSize - 1))];
                low[c] += (x - low[c]) * aLow;
                wet[c][s] = x - low[c];
            }
            pdW = (pdW + 1) & (pdSize - 1);
        }

        reverb.processStereo (wl, wr, n);
        for (int s = 0; s < n; ++s)
        {
            L[s] = L[s] * (1.0f - 0.5f * p.mix) + wl[s] * p.mix;
            R[s] = R[s] * (1.0f - 0.5f * p.mix) + wr[s] * p.mix;
        }
    }

private:
    double sr = 44100.0;
    juce::Reverb reverb;
    std::vector<float> pd[2];
    int pdSize = 0, pdW = 0;
    float low[2] {};
    bool active = false;
};

//==============================================================================
/** The chain: 5 blocks, 8 routings. */
class FxChain
{
public:
    enum Block { BlockF = 0, BlockD, BlockT, BlockY, BlockR };

    struct Settings
    {
        int algo = 0;
        int enabledMask = 0x1F;   // bit b = block b is used (F, D, T, Y, R); a cleared bit skips that block
        int filterType = 0;
        float filterCutoff = 20000, filterRes = 0, filterDrive = 0, filterMix = 1, filterSpread = 0;
        DriveCrush::Params drive {};
        float tunnel = 0, tunnelFreq = 220, tunnelFb = 0.85f, tunnelDamp = 0.4f, tunnelSpread = 0.2f;
        SyncDelay::Params delay {};
        SpaceReverb::Params reverb {};
    };

    /** Lanes run in parallel from the same input and are averaged. An empty lane is the dry signal. */
    struct Algo { std::vector<std::vector<int>> lanes; };

    static const std::vector<Algo>& algos()
    {
        static const std::vector<Algo> a = {
            { { { BlockF, BlockD, BlockT, BlockY, BlockR } } },
            { { { BlockD, BlockF, BlockT, BlockY, BlockR } } },
            { { { BlockY, BlockR, BlockF, BlockD, BlockT } } },
            { { { BlockF, BlockD, BlockY, BlockR, BlockT } } },
            { { { BlockR, BlockY, BlockT, BlockD, BlockF } } },
            { { { BlockF, BlockD, BlockT }, { BlockY, BlockR } } },
            { { {}, { BlockF, BlockD }, { BlockT, BlockY, BlockR } } },
            { { { BlockF }, { BlockD }, { BlockT }, { BlockY }, { BlockR } } },
        };
        return a;
    }

    void prepare (double sampleRate)
    {
        filter.prepare (sampleRate);
        driveCrush.prepare (sampleRate);
        tunnel.prepare (sampleRate);
        delay.prepare (sampleRate);
        reverb.prepare (sampleRate);
        current = 0; duck = 1.0f; switching = false;
    }

    /** Clears all effect state without allocating, and starts at this algorithm (no fade). */
    void reset (double sampleRate, int algo)
    {
        filter.prepare (sampleRate);       // no buffers
        driveCrush.prepare (sampleRate);   // no buffers
        tunnel.reset();
        delay.reset();
        reverb.reset();
        current = juce::jlimit (0, kNumFxAlgos - 1, algo);
        duck = 1.0f;
        switching = false;
    }

    int currentAlgo() const { return current; }

    void process (float* L, float* R, int n, const Settings& s)
    {
        jassert (n <= kFxMaxChunk);
        const int wanted = juce::jlimit (0, kNumFxAlgos - 1, s.algo);
        if (wanted != current) switching = true;

        const auto& algo = algos()[(size_t) current];
        if (algo.lanes.size() == 1)
        {
            runLane (algo.lanes[0], L, R, n, s);
        }
        else
        {
            float inL[kFxMaxChunk], inR[kFxMaxChunk], accL[kFxMaxChunk] {}, accR[kFxMaxChunk] {};
            std::copy (L, L + n, inL);
            std::copy (R, R + n, inR);
            for (auto& lane : algo.lanes)
            {
                float lL[kFxMaxChunk], lR[kFxMaxChunk];
                std::copy (inL, inL + n, lL);
                std::copy (inR, inR + n, lR);
                runLane (lane, lL, lR, n, s);
                for (int i = 0; i < n; ++i) { accL[i] += lL[i]; accR[i] += lR[i]; }
            }
            const float g = 1.0f / (float) algo.lanes.size();
            for (int i = 0; i < n; ++i) { L[i] = accL[i] * g; R[i] = accR[i] * g; }
        }

        // Fade out, switch, fade in (about 3 ms each way)
        constexpr float step = 1.0f / 128.0f;
        for (int i = 0; i < n; ++i)
        {
            if (switching)
            {
                duck -= step;
                if (duck <= 0.0f) { duck = 0.0f; current = wanted; switching = false; }
            }
            else if (duck < 1.0f)
            {
                duck = juce::jmin (1.0f, duck + step);
            }
            L[i] *= duck; R[i] *= duck;
        }
    }

private:
    void runLane (const std::vector<int>& lane, float* L, float* R, int n, const Settings& s)
    {
        for (int b : lane)
        {
            if ((s.enabledMask & (1 << b)) == 0) continue;
            switch (b)
            {
                case BlockF: filter.process (L, R, n, s.filterType, s.filterCutoff, s.filterRes, s.filterDrive, s.filterMix, s.filterSpread); break;
                case BlockD: driveCrush.process (L, R, n, s.drive); break;
                case BlockT: tunnel.process (L, R, n, s.tunnel, s.tunnelFreq, s.tunnelFb, s.tunnelDamp, s.tunnelSpread); break;
                case BlockY: delay.process (L, R, n, s.delay); break;
                case BlockR: reverb.process (L, R, n, s.reverb); break;
                default: break;
            }
        }
    }

    SvFilter filter;
    DriveCrush driveCrush;
    Tunnel tunnel;
    SyncDelay delay;
    SpaceReverb reverb;
    int current = 0;
    float duck = 1.0f;
    bool switching = false;
};
} // namespace bc
