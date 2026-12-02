#pragma once
#include "../PluginProcessor.h"
#include "Style.h"

namespace bc::ui
{
using APVTS = juce::AudioProcessorValueTreeState;

//==============================================================================
/** 16 slots of  source -> destination  with a bipolar amount and a live source meter. */
class MatrixView : public juce::Component, private juce::Timer
{
public:
    explicit MatrixView (BreakCloudProcessor& p) : proc (p)
    {
        const auto srcNames = sourceNames();
        juce::StringArray dstNames { "-" };
        for (auto& f : floatSpecs()) dstNames.add (f.name);

        for (int i = 0; i < kNumSlots; ++i)
        {
            auto r = std::make_unique<Row>();
            r->num.setText (juce::String (i + 1).paddedLeft ('0', 2), juce::dontSendNotification);
            r->num.setColour (juce::Label::textColourId, col::dim);
            r->src.addItemList (srcNames, 1);
            r->dst.addItemList (dstNames, 1);
            r->amt.setSliderStyle (juce::Slider::LinearHorizontal);
            r->amt.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            r->amt.setDoubleClickReturnValue (true, 0.0);

            addAndMakeVisible (r->num);
            addAndMakeVisible (r->src);
            addAndMakeVisible (r->dst);
            addAndMakeVisible (r->amt);

            r->srcA = std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, slotId (i, "src"), r->src);
            r->dstA = std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, slotId (i, "dst"), r->dst);
            r->amtA = std::make_unique<APVTS::SliderAttachment>   (proc.apvts, slotId (i, "amt"), r->amt);
            rows.push_back (std::move (r));
        }
        startTimerHz (30);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (8, 6);
        b.removeFromTop (18);
        const int h = juce::jmin (26, b.getHeight() / kNumSlots);
        for (auto& r : rows)
        {
            auto row = b.removeFromTop (h).reduced (0, 2);
            r->num.setBounds (row.removeFromLeft (22));
            r->src.setBounds (row.removeFromLeft (100));
            row.removeFromLeft (14);
            r->dst.setBounds (row.removeFromLeft (128));
            row.removeFromLeft (6);
            r->meter = row.removeFromRight (30);
            r->amt.setBounds (row);
        }
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg);
        g.setColour (col::dim);
        g.setFont (mono (10.0f));
        auto head = getLocalBounds().reduced (8, 6).removeFromTop (16);
        g.drawText ("    SOURCE          DEST                 AMOUNT", head, juce::Justification::left);

        for (auto& r : rows)
        {
            const auto a = r->src.getBounds(), d = r->dst.getBounds();
            g.setColour (col::dim);
            g.drawText (">", a.getRight(), a.getY(), d.getX() - a.getRight(), a.getHeight(), juce::Justification::centred);

            const int s = r->src.getSelectedId() - 1;
            const float v = (s > 0 && s < NumSources) ? proc.vis.sources[(size_t) s].load() : 0.0f;
            auto m = r->meter.reduced (4, 8).toFloat();
            g.setColour (col::line);
            g.fillRect (m);
            g.setColour (col::white);
            const float mid = m.getCentreX();
            const float hw = m.getWidth() * 0.5f;
            const bool bipolar = s >= SrcLfo1 && s <= SrcLfo4;
            if (bipolar) g.fillRect (juce::jmin (mid, mid + v * hw), m.getY(), std::abs (v * hw), m.getHeight());
            else         g.fillRect (m.getX(), m.getY(), juce::jlimit (0.0f, 1.0f, v) * m.getWidth(), m.getHeight());
        }
    }

private:
    void timerCallback() override { repaint(); }

    struct Row
    {
        juce::Label num;
        juce::ComboBox src, dst;
        juce::Slider amt;
        juce::Rectangle<int> meter;
        std::unique_ptr<APVTS::ComboBoxAttachment> srcA, dstA;
        std::unique_ptr<APVTS::SliderAttachment> amtA;
    };

    BreakCloudProcessor& proc;
    std::vector<std::unique_ptr<Row>> rows;
};

//==============================================================================
/** Scrollable list of every parameter that passes a filter: the "pool". */
class ParamList : public juce::Component
{
public:
    ParamList (BreakCloudProcessor& p, std::function<bool (const juce::String&)> filter) : proc (p)
    {
        viewport.setViewedComponent (&content, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);

        for (auto* param : proc.getParameters())
        {
            auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param);
            if (ranged == nullptr || ! filter (ranged->getParameterID())) continue;

            auto r = std::make_unique<Row>();
            const auto id = ranged->getParameterID();
            r->label.setText (ranged->getName (40), juce::dontSendNotification);
            content.addAndMakeVisible (r->label);

            if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (ranged))
            {
                r->combo = std::make_unique<juce::ComboBox>();
                r->combo->addItemList (choice->choices, 1);
                content.addAndMakeVisible (*r->combo);
                r->comboA = std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, id, *r->combo);
            }
            else if (dynamic_cast<juce::AudioParameterBool*> (ranged) != nullptr)
            {
                r->toggle = std::make_unique<juce::ToggleButton>();
                content.addAndMakeVisible (*r->toggle);
                r->toggleA = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, id, *r->toggle);
            }
            else
            {
                r->slider = std::make_unique<juce::Slider> (juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight);
                r->slider->setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 18);
                content.addAndMakeVisible (*r->slider);
                r->sliderA = std::make_unique<APVTS::SliderAttachment> (proc.apvts, id, *r->slider);
                r->slider->setDoubleClickReturnValue (true, ranged->convertFrom0to1 (ranged->getDefaultValue()));
            }
            rows.push_back (std::move (r));
        }
    }

    void resized() override
    {
        viewport.setBounds (getLocalBounds());
        constexpr int rowH = 24;
        const int w = getWidth() - viewport.getScrollBarThickness() - 2;
        content.setSize (w, (int) rows.size() * rowH + 12);

        auto b = content.getLocalBounds().reduced (8, 6);
        for (auto& r : rows)
        {
            auto row = b.removeFromTop (rowH);
            r->label.setBounds (row.removeFromLeft (130));
            if (r->slider) r->slider->setBounds (row);
            if (r->combo)  r->combo->setBounds (row.removeFromLeft (120).reduced (0, 2));
            if (r->toggle) r->toggle->setBounds (row.removeFromLeft (30));
        }
    }

private:
    struct Row
    {
        juce::Label label;
        std::unique_ptr<juce::Slider> slider;
        std::unique_ptr<juce::ComboBox> combo;
        std::unique_ptr<juce::ToggleButton> toggle;
        std::unique_ptr<APVTS::SliderAttachment> sliderA;
        std::unique_ptr<APVTS::ComboBoxAttachment> comboA;
        std::unique_ptr<APVTS::ButtonAttachment> toggleA;
    };

    BreakCloudProcessor& proc;
    juce::Viewport viewport;
    juce::Component content;
    std::vector<std::unique_ptr<Row>> rows;
};

//==============================================================================
/** Small labelled rotary knob. */
class Knob : public juce::Component
{
public:
    Knob (APVTS& apvts, const juce::String& id, const juce::String& title)
    {
        slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setPopupDisplayEnabled (true, true, nullptr);
        addAndMakeVisible (slider);
        label.setText (title, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, col::dim);
        label.setFont (mono (9.5f));
        addAndMakeVisible (label);
        attachment = std::make_unique<APVTS::SliderAttachment> (apvts, id, slider);
        if (auto* p = apvts.getParameter (id))
            slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    }

    void resized() override
    {
        auto b = getLocalBounds();
        label.setBounds (b.removeFromBottom (14));
        slider.setBounds (b);
    }

private:
    juce::Slider slider;
    juce::Label label;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};
} // namespace bc::ui
