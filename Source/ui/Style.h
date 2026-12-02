#pragma once
// Minimal point-cloud look: near-black, thin white lines, one accent per playhead.

#include <juce_gui_basics/juce_gui_basics.h>

namespace bc::ui
{
namespace col
{
    const juce::Colour bg     { 0xff0a0a0b };
    const juce::Colour panel  { 0xff111113 };
    const juce::Colour line   { 0xff2a2a2e };
    const juce::Colour dim    { 0xff5a5a60 };
    const juce::Colour text   { 0xffd8d8dc };
    const juce::Colour white  { 0xfff2f2f2 };

    inline juce::Colour head (int i)
    {
        static const juce::Colour c[] = { juce::Colour (0xffff5a36), juce::Colour (0xff36c5ff),
                                          juce::Colour (0xffc8ff36), juce::Colour (0xffff36c8) };
        return c[i & 3];
    }
}

inline juce::Font mono (float size)
{
    return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), size, juce::Font::plain));
}

class MinimalLookAndFeel : public juce::LookAndFeel_V4
{
public:
    MinimalLookAndFeel()
    {
        using namespace juce;
        setColour (ResizableWindow::backgroundColourId, col::bg);
        setColour (Label::textColourId, col::text);
        setColour (Slider::textBoxTextColourId, col::text);
        setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
        setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
        setColour (ComboBox::backgroundColourId, col::panel);
        setColour (ComboBox::outlineColourId, col::line);
        setColour (ComboBox::textColourId, col::text);
        setColour (ComboBox::arrowColourId, col::dim);
        setColour (PopupMenu::backgroundColourId, col::panel);
        setColour (PopupMenu::textColourId, col::text);
        setColour (PopupMenu::highlightedBackgroundColourId, col::line);
        setColour (PopupMenu::highlightedTextColourId, col::white);
        setColour (TextButton::buttonColourId, col::panel);
        setColour (TextButton::textColourOffId, col::text);
        setColour (TextButton::textColourOnId, col::white);
        setColour (ToggleButton::textColourId, col::text);
        setColour (ToggleButton::tickColourId, col::white);
        setColour (ToggleButton::tickDisabledColourId, col::dim);
        setColour (TabbedButtonBar::tabTextColourId, col::dim);
        setColour (TabbedButtonBar::frontTextColourId, col::white);
        setColour (TabbedComponent::backgroundColourId, col::bg);
        setColour (TabbedComponent::outlineColourId, col::line);
        setColour (ScrollBar::thumbColourId, col::line);
    }

    juce::Font getLabelFont (juce::Label&) override                  { return mono (11.0f); }
    juce::Font getComboBoxFont (juce::ComboBox&) override            { return mono (11.0f); }
    juce::Font getPopupMenuFont() override                           { return mono (12.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override   { return mono (11.0f); }
    juce::Font getTabButtonFont (juce::TabBarButton&, float) override { return mono (11.0f); }

    void drawTabButton (juce::TabBarButton& b, juce::Graphics& g, bool over, bool) override
    {
        const bool front = b.isFrontTab();
        g.setColour (front ? col::white : (over ? col::text : col::dim));
        g.setFont (mono (11.0f));
        g.drawText (b.getButtonText().toUpperCase(), b.getLocalBounds(), juce::Justification::centred);
        if (front)
            g.fillRect (b.getLocalBounds().removeFromBottom (1).reduced (8, 0));
    }

    void drawTabbedButtonBarBackground (juce::TabbedButtonBar&, juce::Graphics&) override {}
    void drawTabAreaBehindFrontButton (juce::TabbedButtonBar& bar, juce::Graphics& g, int w, int h) override
    {
        juce::ignoreUnused (bar);
        g.setColour (col::line);
        g.fillRect (0, h - 1, w, 1);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (down ? col::line : col::panel);
        g.fillRect (r);
        g.setColour (over ? col::dim : col::line);
        g.drawRect (r, 1.0f);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAng, float endAng, juce::Slider& s) override
    {
        const float radius = (float) juce::jmin (w, h) * 0.5f - 4.0f;
        const float cx = (float) x + (float) w * 0.5f, cy = (float) y + (float) h * 0.5f;

        juce::Path track;
        track.addCentredArc (cx, cy, radius, radius, 0.0f, startAng, endAng, true);
        g.setColour (col::line);
        g.strokePath (track, juce::PathStrokeType (1.0f));

        const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
        const float zeroAng = bipolar ? startAng + (float) s.valueToProportionOfLength (0.0) * (endAng - startAng) : startAng;
        const float ang = startAng + pos * (endAng - startAng);

        juce::Path val;
        val.addCentredArc (cx, cy, radius, radius, 0.0f, juce::jmin (zeroAng, ang), juce::jmax (zeroAng, ang), true);
        g.setColour (col::white);
        g.strokePath (val, juce::PathStrokeType (2.0f));

        const float px = cx + radius * std::sin (ang), py = cy - radius * std::cos (ang);
        g.fillEllipse (px - 2.0f, py - 2.0f, 4.0f, 4.0f);
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos, float minPos, float maxPos,
                           juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        if (style != juce::Slider::LinearHorizontal)
        {
            LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sliderPos, minPos, maxPos, style, s);
            return;
        }
        const float cy = (float) y + (float) h * 0.5f;
        g.setColour (col::line);
        g.fillRect ((float) x, cy, (float) w, 1.0f);

        const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
        const float zeroX = bipolar ? (float) x + (float) s.valueToProportionOfLength (0.0) * (float) w : (float) x;
        g.setColour (col::white);
        g.fillRect (juce::jmin (zeroX, sliderPos), cy - 1.0f, std::abs (sliderPos - zeroX), 3.0f);
        g.fillRect (sliderPos - 0.5f, cy - 4.0f, 1.0f, 9.0f);
    }
};
} // namespace bc::ui
