#pragma once
// Parameter controls that show modulation, and the registry that updates them.
// Every control sets the component property "paramId", so the info bar can find
// the parameter under the mouse.

#include "../PluginProcessor.h"
#include "Style.h"

namespace bc::ui
{
using APVTS = juce::AudioProcessorValueTreeState;

inline void tagParam (juce::Component& c, const juce::String& id) { c.getProperties().set ("paramId", id); }
inline void tagHelp (juce::Component& c, const juce::String& title, const juce::String& help)
{
    c.getProperties().set ("helpTitle", title);
    c.getProperties().set ("help", help);
}

//==============================================================================
/** Keeps a list of ModSliders and updates their modulation fields from the
    matrix parameters and the engine's live values. */
class ModRegistry
{
public:
    explicit ModRegistry (BreakCloudProcessor& p) : proc (p)
    {
        const auto& ids = destinationIds();
        for (auto& id : ids) dests.push_back (proc.apvts.getParameter (id));
        for (int i = 0; i < kNumSlots; ++i)
        {
            slots.push_back ({ dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter (slotId (i, "src"))),
                               dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter (slotId (i, "dst"))),
                               proc.apvts.getRawParameterValue (slotId (i, "amt")) });
        }
        loOff.assign (dests.size(), 0.0f);
        hiOff.assign (dests.size(), 0.0f);
        hits.assign (dests.size(), 0);
    }

    void add (ModSlider* s)    { sliders.push_back (s); }
    void remove (ModSlider* s) { sliders.erase (std::remove (sliders.begin(), sliders.end(), s), sliders.end()); }

    /** One line per slot that targets this parameter, e.g. "LFO 1 +0.25". */
    juce::StringArray describeMods (const juce::String& paramId) const
    {
        juce::StringArray out;
        const int d = destinationIds().indexOf (paramId);
        if (d < 0) return out;
        const auto names = sourceNames();
        for (auto& s : slots)
        {
            if (s.dst->getIndex() - 1 != d || s.src->getIndex() <= 0) continue;
            const float a = s.amt->load();
            out.add (names[s.src->getIndex()] + (a >= 0 ? " +" : " ") + juce::String (a, 2));
        }
        return out;
    }

    void update()
    {
        std::fill (loOff.begin(), loOff.end(), 0.0f);
        std::fill (hiOff.begin(), hiOff.end(), 0.0f);
        std::fill (hits.begin(), hits.end(), 0);

        for (auto& s : slots)
        {
            const int src = s.src->getIndex();
            const int d = s.dst->getIndex() - 1;
            if (src <= 0 || d < 0 || d >= (int) hits.size()) continue;
            const float a = s.amt->load();
            hits[(size_t) d]++;
            if (isBipolarSource (src)) { loOff[(size_t) d] -= std::abs (a); hiOff[(size_t) d] += std::abs (a); }
            else if (a >= 0)           { hiOff[(size_t) d] += a; }
            else                       { loOff[(size_t) d] += a; }
        }

        for (auto* s : sliders)
        {
            const int d = s->dest;
            const bool was = s->modulated;
            const float oldLive = s->liveNorm;
            if (d < 0 || d >= (int) hits.size()) continue;

            s->modulated = hits[(size_t) d] > 0;
            if (s->modulated)
            {
                const float base = dests[(size_t) d]->getValue();
                s->lo = juce::jlimit (0.0f, 1.0f, base + loOff[(size_t) d]);
                s->hi = juce::jlimit (0.0f, 1.0f, base + hiOff[(size_t) d]);
                s->liveNorm = d < kMaxDests ? proc.vis.modNorm[(size_t) d].load() : -1.0f;
            }
            if (s->modulated != was || (s->modulated && std::abs (s->liveNorm - oldLive) > 0.002f))
                s->repaint();
        }
    }

private:
    struct Slot { juce::AudioParameterChoice* src; juce::AudioParameterChoice* dst; std::atomic<float>* amt; };
    BreakCloudProcessor& proc;
    std::vector<juce::RangedAudioParameter*> dests;
    std::vector<Slot> slots;
    std::vector<float> loOff, hiOff;
    std::vector<int> hits;
    std::vector<ModSlider*> sliders;
};

//==============================================================================
/** Rotary knob with a label. Shows the modulation range and the live value. */
class ModKnob : public juce::Component
{
public:
    ModKnob (BreakCloudProcessor& p, ModRegistry& reg, const juce::String& id, const juce::String& title)
        : registry (reg)
    {
        slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setPopupDisplayEnabled (true, true, nullptr);
        slider.paramId = id;
        slider.dest = destinationIds().indexOf (id);
        addAndMakeVisible (slider);

        label.setText (title, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, col::dim);
        label.setFont (mono (9.5f));
        label.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (label);

        attachment = std::make_unique<APVTS::SliderAttachment> (p.apvts, id, slider);
        if (auto* prm = p.apvts.getParameter (id))
        {
            slider.param = prm;
            slider.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
        }

        tagParam (*this, id);
        tagParam (slider, id);
        registry.add (&slider);
    }

    ~ModKnob() override { registry.remove (&slider); }

    void resized() override
    {
        auto b = getLocalBounds();
        label.setBounds (b.removeFromBottom (13));
        slider.setBounds (b);
    }

private:
    ModRegistry& registry;
    ModSlider slider;
    juce::Label label;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

//==============================================================================
/** Small M / S toggle button attached to a bool parameter. */
class ToggleChip : public juce::TextButton
{
public:
    ToggleChip (BreakCloudProcessor& p, const juce::String& id, const juce::String& caption, juce::Colour onColour)
        : juce::TextButton (caption)
    {
        setClickingTogglesState (true);
        setColour (juce::TextButton::buttonOnColourId, onColour);
        setColour (juce::TextButton::textColourOnId, juce::Colour (0xff0a0a0b));
        attachment = std::make_unique<APVTS::ButtonAttachment> (p.apvts, id, *this);
        tagParam (*this, id);
    }

private:
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

//==============================================================================
/** Thin horizontal fader with a caption on the left and the value on the right.
    It shows modulation like the knobs do, and a right-click lets you type a value. */
class LevelSlider : public juce::Component
{
public:
    using Formatter = std::function<juce::String (double)>;

    static juce::String dbText (double v) { return v <= -35.9 ? juce::String ("off") : juce::String (v, 1) + " dB"; }

    LevelSlider (BreakCloudProcessor& p, ModRegistry& reg, const juce::String& id, const juce::String& caption,
                 Formatter f = dbText, int captionWidth = 34, int valueWidth = 52)
        : registry (reg), format (std::move (f)), capW (captionWidth), valW (valueWidth)
    {
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.paramId = id;
        slider.dest = destinationIds().indexOf (id);
        addAndMakeVisible (slider);

        label.setText (caption, juce::dontSendNotification);
        label.setColour (juce::Label::textColourId, col::dim);
        label.setFont (mono (9.5f));
        label.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (label);

        value.setColour (juce::Label::textColourId, col::text);
        value.setFont (mono (9.5f));
        value.setJustificationType (juce::Justification::centredRight);
        value.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (value);

        attachment = std::make_unique<APVTS::SliderAttachment> (p.apvts, id, slider);
        if (auto* prm = p.apvts.getParameter (id))
        {
            slider.param = prm;
            slider.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
        }
        slider.onValueChange = [this] { updateText(); };
        updateText();

        tagParam (*this, id);
        tagParam (slider, id);
        registry.add (&slider);
    }

    ~LevelSlider() override { registry.remove (&slider); }

    void resized() override
    {
        auto b = getLocalBounds();
        label.setBounds (b.removeFromLeft (capW));
        value.setBounds (b.removeFromRight (valW));
        slider.setBounds (b);
    }

private:
    void updateText()
    {
        value.setText (format (slider.getValue()), juce::dontSendNotification);
    }

    ModRegistry& registry;
    Formatter format;
    int capW, valW;
    ModSlider slider;
    juce::Label label, value;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

//==============================================================================
/** Small labelled combo box (choice parameters) or toggle (bool parameters). */
class ParamChoice : public juce::Component
{
public:
    ParamChoice (BreakCloudProcessor& p, const juce::String& id, const juce::String& title)
    {
        label.setText (title, juce::dontSendNotification);
        label.setColour (juce::Label::textColourId, col::dim);
        label.setFont (mono (9.5f));
        label.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (label);

        auto* prm = p.apvts.getParameter (id);
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (prm))
        {
            combo = std::make_unique<juce::ComboBox>();
            combo->addItemList (choice->choices, 1);
            addAndMakeVisible (*combo);
            comboA = std::make_unique<APVTS::ComboBoxAttachment> (p.apvts, id, *combo);
            tagParam (*combo, id);
        }
        else
        {
            toggle = std::make_unique<juce::ToggleButton>();
            addAndMakeVisible (*toggle);
            toggleA = std::make_unique<APVTS::ButtonAttachment> (p.apvts, id, *toggle);
            tagParam (*toggle, id);
        }
        tagParam (*this, id);
    }

    void resized() override
    {
        auto b = getLocalBounds();
        const int lw = juce::jmin (70, juce::jmax (36, b.getWidth() / 3));
        label.setBounds (b.removeFromLeft (lw));
        if (combo)  combo->setBounds (b.reduced (0, 2));
        if (toggle) toggle->setBounds (b.removeFromLeft (28));
    }

private:
    juce::Label label;
    std::unique_ptr<juce::ComboBox> combo;
    std::unique_ptr<juce::ToggleButton> toggle;
    std::unique_ptr<APVTS::ComboBoxAttachment> comboA;
    std::unique_ptr<APVTS::ButtonAttachment> toggleA;
};
} // namespace bc::ui
