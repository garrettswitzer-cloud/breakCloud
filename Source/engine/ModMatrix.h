#pragma once
// Slot-based modulation matrix (in the style of Ableton Wavetable / Meld).
// Each slot adds (amount * source) to the destination's normalised value.
// The slot source, destination and amount are host parameters, so Ableton
// can automate or modulate the matrix itself.

#include "Params.h"
#include <array>

namespace bc
{
class ModMatrix
{
public:
    void prepare (juce::AudioProcessorValueTreeState& apvts)
    {
        const auto& ids = destinationIds();
        dests.clear();
        for (auto& id : ids)
            dests.push_back (apvts.getParameter (id));

        offsets.assign (dests.size(), 0.0f);

        for (int i = 0; i < kNumSlots; ++i)
        {
            slots[(size_t) i].src = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (slotId (i, "src")));
            slots[(size_t) i].dst = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (slotId (i, "dst")));
            slots[(size_t) i].amt = apvts.getRawParameterValue (slotId (i, "amt"));
            jassert (slots[(size_t) i].src && slots[(size_t) i].dst && slots[(size_t) i].amt);
        }
    }

    int indexOf (const juce::String& id) const { return destinationIds().indexOf (id); }
    int numDestinations() const                { return (int) dests.size(); }

    /** sources: array of NumSources values. LFOs are -1..1, the rest 0..1. */
    void compute (const float* sources)
    {
        std::fill (offsets.begin(), offsets.end(), 0.0f);

        for (auto& s : slots)
        {
            const int src = s.src->getIndex();
            const int dst = s.dst->getIndex() - 1;
            if (src <= 0 || src >= NumSources || dst < 0 || dst >= (int) offsets.size())
                continue;
            offsets[(size_t) dst] += s.amt->load() * sources[src];
        }
    }

    /** Modulated value in the parameter's real range. */
    float get (int destIndex) const
    {
        auto* p = dests[(size_t) destIndex];
        const float n = juce::jlimit (0.0f, 1.0f, p->getValue() + offsets[(size_t) destIndex]);
        return p->convertFrom0to1 (n);
    }

    /** Modulated value, normalised 0..1. */
    float getNormalised (int destIndex) const
    {
        return juce::jlimit (0.0f, 1.0f, dests[(size_t) destIndex]->getValue() + offsets[(size_t) destIndex]);
    }

private:
    struct Slot
    {
        juce::AudioParameterChoice* src = nullptr;
        juce::AudioParameterChoice* dst = nullptr;
        std::atomic<float>* amt = nullptr;
    };

    std::vector<juce::RangedAudioParameter*> dests;
    std::vector<float> offsets;
    std::array<Slot, kNumSlots> slots;
};
} // namespace bc
