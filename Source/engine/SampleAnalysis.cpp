#include "SampleData.h"
#include "Params.h"
#include <juce_dsp/juce_dsp.h>

namespace bc
{
static std::vector<int> detectOnsets (const std::vector<float>& mono, double sr)
{
    const int len = (int) mono.size();
    constexpr int hop = 512;
    const int nFrames = len / hop;
    std::vector<int> onsets { 0 };
    if (nFrames < 4)
        return onsets;

    // Log energy per frame, then positive flux
    std::vector<float> logE ((size_t) nFrames), flux ((size_t) nFrames, 0.0f);
    for (int f = 0; f < nFrames; ++f)
    {
        double e = 0;
        for (int j = 0; j < hop; ++j)
        {
            const float v = mono[(size_t) (f * hop + j)];
            e += v * v;
        }
        logE[(size_t) f] = (float) std::log10 (e / hop + 1e-9);
    }
    for (int f = 1; f < nFrames; ++f)
        flux[(size_t) f] = juce::jmax (0.0f, logE[(size_t) f] - logE[(size_t) f - 1]);

    const int minGap = juce::jmax (1, (int) (0.06 * sr / hop));
    int lastFrame = 0;
    for (int f = 1; f < nFrames - 1; ++f)
    {
        // Adaptive threshold: local mean * 1.5 + offset
        double local = 0; int cnt = 0;
        for (int k = juce::jmax (0, f - 10); k <= juce::jmin (nFrames - 1, f + 10); ++k) { local += flux[(size_t) k]; ++cnt; }
        const float thr = (float) (local / cnt) * 1.5f + 0.15f;

        const float v = flux[(size_t) f];
        if (v > thr && v >= flux[(size_t) f - 1] && v >= flux[(size_t) f + 1] && f - lastFrame >= minGap)
        {
            onsets.push_back (f * hop);
            lastFrame = f;
        }
    }

    // Fallback: equal slices
    if (onsets.size() < 4)
    {
        onsets.clear();
        for (int i = 0; i < 16; ++i)
            onsets.push_back ((int) ((int64_t) len * i / 16));
    }
    return onsets;
}

std::shared_ptr<SampleData> analyseSample (juce::AudioBuffer<float>&& audio, double sampleRate, const juce::String& name)
{
    auto sd = std::make_shared<SampleData>();
    sd->audio = std::move (audio);
    sd->sampleRate = sampleRate;
    sd->name = name;

    const int len = sd->audio.getNumSamples();
    const int nch = sd->audio.getNumChannels();
    if (len < 1024 || nch == 0)
        return sd;

    std::vector<float> mono ((size_t) len, 0.0f);
    for (int c = 0; c < nch; ++c)
    {
        auto* d = sd->audio.getReadPointer (c);
        for (int i = 0; i < len; ++i)
            mono[(size_t) i] += d[i] / (float) nch;
    }

    sd->onsets = detectOnsets (mono, sampleRate);

    // Point cloud: one point per grain
    constexpr int fftOrder = 10, fftSize = 1 << fftOrder;
    const int nPts = juce::jlimit (16, kMaxPoints, len / 256);
    const double hop = (double) len / nPts;

    juce::dsp::FFT fft (fftOrder);
    std::vector<float> buf ((size_t) fftSize * 2), win ((size_t) fftSize);
    for (int j = 0; j < fftSize; ++j)
        win[(size_t) j] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) j / (float) (fftSize - 1));

    std::vector<float> centroids ((size_t) nPts), louds ((size_t) nPts);
    sd->basePoints.resize ((size_t) nPts);

    for (int k = 0; k < nPts; ++k)
    {
        const int start = (int) (k * hop);
        std::fill (buf.begin(), buf.end(), 0.0f);
        double sq = 0;
        for (int j = 0; j < fftSize; ++j)
        {
            const int idx = start + j;
            const float v = idx < len ? mono[(size_t) idx] : 0.0f;
            buf[(size_t) j] = v * win[(size_t) j];
            sq += v * v;
        }
        fft.performFrequencyOnlyForwardTransform (buf.data(), true);

        double num = 0, den = 0;
        for (int b = 1; b < fftSize / 2; ++b)
        {
            const double f = b * sampleRate / fftSize;
            num += buf[(size_t) b] * f;
            den += buf[(size_t) b];
        }
        const double centroid = den > 1e-9 ? num / den : 50.0;
        centroids[(size_t) k] = (float) std::log2 (juce::jmax (50.0, centroid) / 50.0);

        const float rms = (float) std::sqrt (sq / fftSize);
        const float db = juce::Decibels::gainToDecibels (rms, -60.0f);
        louds[(size_t) k] = juce::jmap (db, -60.0f, 0.0f, 0.0f, 1.0f);

        auto& p = sd->basePoints[(size_t) k];
        p.start = start;
        p.slice = sd->sliceOf (start);
    }

    // Normalise brightness across the cloud so it fills the space
    const auto [cMinIt, cMaxIt] = std::minmax_element (centroids.begin(), centroids.end());
    const float cMin = *cMinIt, cRange = juce::jmax (1e-3f, *cMaxIt - cMin);

    for (int k = 0; k < nPts; ++k)
    {
        auto& p = sd->basePoints[(size_t) k];
        p.hx = 0.03f + 0.94f * (float) p.start / (float) len;
        p.hy = 0.05f + 0.90f * (centroids[(size_t) k] - cMin) / cRange;
        p.hz = juce::jlimit (0.0f, 1.0f, louds[(size_t) k]);
        p.loud = p.hz;
        p.x = p.hx; p.y = p.hy; p.z = p.hz;
    }

    // Guess the beat count: assume 4/4 and a tempo between 90 and 180 bpm
    const double secs = len / sampleRate;
    int b = 1;
    while (b < 64 && b * 60.0 / secs < 90.0) b *= 2;
    sd->guessedBeats = b;

    return sd;
}
} // namespace bc
