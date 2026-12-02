#pragma once
// Minimal point-cloud look: near-black, thin white lines, one colour per playhead,
// and amber for modulation (range band + live position).

#include <juce_gui_basics/juce_gui_basics.h>

namespace bc::ui
{
namespace col
{
    const juce::Colour bg     { 0xff0a0a0b };
    const juce::Colour panel  { 0xff111113 };
    const juce::Colour header { 0xff161619 };
    const juce::Colour line   { 0xff2a2a2e };
    const juce::Colour dim    { 0xff5a5a60 };
    const juce::Colour text   { 0xffd8d8dc };
    const juce::Colour white  { 0xfff2f2f2 };
    const juce::Colour mod    { 0xffffb83d };   // modulation (amber)

    inline juce::Colour head (int i)
    {
        static const juce::Colour c[] = { juce::Colour (0xffff5a36), juce::Colour (0xff36c5ff),
                                          juce::Colour (0xffc8ff36), juce::Colour (0xffff36c8) };
        return c[i & 3];
    }

    /** Subtle tint per sample slot, used for cloud points and waveform lanes. */
    inline juce::Colour sample (int s)
    {
        static const juce::Colour c[] = { juce::Colour (0xfff2f2f2), juce::Colour (0xffa8d8ff), juce::Colour (0xffffd0a8),
                                          juce::Colour (0xffc8ffc0), juce::Colour (0xffe0c0ff), juce::Colour (0xffffc0d8),
                                          juce::Colour (0xffc0fff4), juce::Colour (0xfffff4b0) };
        return c[s & 7];
    }
}

inline juce::Font mono (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), size,
                                          bold ? juce::Font::bold : juce::Font::plain));
}

//==============================================================================
/** A slider that knows its modulation. The editor updates these fields at 30 fps:
      liveNorm   modulated value right now (0..1), or -1 if not known
      lo / hi    the range the matrix can move it to (0..1)
      modulated  at least one matrix slot targets this parameter */
class ModSlider : public juce::Slider
{
public:
    using juce::Slider::Slider;
    ~ModSlider() override { typeIn.reset(); }

    juce::String paramId;
    juce::RangedAudioParameter* param = nullptr;   // set this to allow typing a value
    int dest = -1;          // mod matrix destination index (-1 = not a destination)
    float liveNorm = -1.0f;
    float lo = 0.0f, hi = 0.0f;
    bool modulated = false;

    // Right-click (or Ctrl-click on macOS) opens a text box to type an exact value.
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() && param != nullptr) { showTypeIn(); return; }
        juce::Slider::mouseDown (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) juce::Slider::mouseDrag (e); }
    void mouseUp (const juce::MouseEvent& e) override   { if (! e.mods.isPopupMenu()) juce::Slider::mouseUp (e); }

    void showTypeIn()
    {
        typeIn = std::make_unique<juce::TextEditor>();
        auto& ed = *typeIn;
        ed.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 11.0f, juce::Font::plain)));
        ed.setJustification (juce::Justification::centred);
        ed.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff111113));
        ed.setColour (juce::TextEditor::outlineColourId, juce::Colour (0xffffb83d));
        ed.setColour (juce::TextEditor::focusedOutlineColourId, juce::Colour (0xffffb83d));
        ed.setColour (juce::TextEditor::textColourId, juce::Colour (0xfff2f2f2));
        ed.setText (param->getCurrentValueAsText(), false);
        addAndMakeVisible (ed);
        ed.setBounds (getLocalBounds().withSizeKeepingCentre (juce::jmin (getWidth(), 96), 20));
        ed.selectAll();
        ed.grabKeyboardFocus();
        committed = false;
        ed.onReturnKey = [this] { commitTypeIn (true); };
        ed.onFocusLost = [this] { commitTypeIn (true); };
        ed.onEscapeKey = [this] { commitTypeIn (false); };
    }

private:
    void commitTypeIn (bool apply)
    {
        if (committed || typeIn == nullptr) return;
        committed = true;
        if (apply)
        {
            const auto text = typeIn->getText().trim();
            if (text.isNotEmpty())
            {
                const float norm = juce::jlimit (0.0f, 1.0f, param->getValueForText (text));
                param->beginChangeGesture();
                param->setValueNotifyingHost (norm);
                param->endChangeGesture();
            }
        }
        typeIn->setVisible (false);
        // Delete the editor later: this function runs inside one of its own callbacks
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<ModSlider> (this)]
                                         { if (sp != nullptr) sp->typeIn.reset(); });
    }

    std::unique_ptr<juce::TextEditor> typeIn;
    bool committed = false;
};

//==============================================================================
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
        setColour (PopupMenu::headerTextColourId, col::dim);
        setColour (TextButton::buttonColourId, col::panel);
        setColour (TextButton::textColourOffId, col::text);
        setColour (TextButton::textColourOnId, col::white);
        setColour (ToggleButton::textColourId, col::text);
        setColour (ToggleButton::tickColourId, col::white);
        setColour (ToggleButton::tickDisabledColourId, col::dim);
        setColour (ScrollBar::thumbColourId, col::line);
        setColour (BubbleComponent::backgroundColourId, col::panel);
        setColour (BubbleComponent::outlineColourId, col::line);
        setColour (TooltipWindow::textColourId, col::text);
    }

    juce::Font getLabelFont (juce::Label&) override                  { return mono (11.0f); }
    juce::Font getComboBoxFont (juce::ComboBox&) override            { return mono (11.0f); }
    juce::Font getPopupMenuFont() override                           { return mono (12.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override   { return mono (10.5f); }
    juce::Font getSliderPopupFont (juce::Slider&) override           { return mono (11.0f); }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        if (b.getToggleState() && b.isColourSpecified (juce::TextButton::buttonOnColourId))
            g.setColour (b.findColour (juce::TextButton::buttonOnColourId));
        else
            g.setColour (down || b.getToggleState() ? col::line : col::panel);
        g.fillRect (r);
        g.setColour (over ? col::dim : col::line);
        g.drawRect (r, 1.0f);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAng, float endAng, juce::Slider& s) override
    {
        const float radius = (float) juce::jmin (w, h) * 0.5f - 5.0f;
        const float cx = (float) x + (float) w * 0.5f, cy = (float) y + (float) h * 0.5f;
        auto angOf = [&] (float norm) { return startAng + norm * (endAng - startAng); };

        auto arc = [&] (float r, float a0, float a1, juce::Colour c, float thick)
        {
            juce::Path p;
            p.addCentredArc (cx, cy, r, r, 0.0f, juce::jmin (a0, a1), juce::jmax (a0, a1), true);
            g.setColour (c);
            g.strokePath (p, juce::PathStrokeType (thick));
        };

        arc (radius, startAng, endAng, col::line, 1.0f);

        const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
        const float zeroAng = bipolar ? angOf ((float) s.valueToProportionOfLength (0.0)) : startAng;
        const float ang = angOf (pos);
        arc (radius, zeroAng, ang, col::white, 2.0f);

        const float px = cx + radius * std::sin (ang), py = cy - radius * std::cos (ang);
        g.setColour (col::white);
        g.fillEllipse (px - 2.0f, py - 2.0f, 4.0f, 4.0f);

        // Modulation: range band outside the knob, live dot on the band
        if (auto* ms = dynamic_cast<ModSlider*> (&s); ms != nullptr && ms->modulated)
        {
            const float r2 = radius + 3.5f;
            arc (r2, angOf (ms->lo), angOf (ms->hi), col::mod.withAlpha (0.35f), 2.0f);
            if (ms->liveNorm >= 0.0f)
            {
                const float la = angOf (ms->liveNorm);
                arc (r2, ang, la, col::mod, 2.0f);
                const float lx = cx + r2 * std::sin (la), ly = cy - r2 * std::cos (la);
                g.setColour (col::mod);
                g.fillEllipse (lx - 2.5f, ly - 2.5f, 5.0f, 5.0f);
            }
        }
    }

    // Thin faders: a small inset so the value mark lines up with the drawn track
    int getSliderThumbRadius (juce::Slider& s) override
    {
        return s.getSliderStyle() == juce::Slider::LinearHorizontal ? 2 : LookAndFeel_V4::getSliderThumbRadius (s);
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

        if (auto* ms = dynamic_cast<ModSlider*> (&s); ms != nullptr && ms->modulated)
        {
            const float lx = (float) x + ms->lo * (float) w, hx = (float) x + ms->hi * (float) w;
            g.setColour (col::mod.withAlpha (0.3f));
            g.fillRect (lx, cy + 3.0f, juce::jmax (1.0f, hx - lx), 2.0f);
            if (ms->liveNorm >= 0.0f)
            {
                g.setColour (col::mod);
                g.fillRect ((float) x + ms->liveNorm * (float) w - 1.0f, cy - 5.0f, 2.0f, 11.0f);
            }
        }

        const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
        const float zeroX = bipolar ? (float) x + (float) s.valueToProportionOfLength (0.0) * (float) w : (float) x;
        g.setColour (col::white);
        g.fillRect (juce::jmin (zeroX, sliderPos), cy - 1.0f, std::abs (sliderPos - zeroX), 3.0f);
        g.fillRect (sliderPos - 0.5f, cy - 4.0f, 1.0f, 9.0f);
    }
};
} // namespace bc::ui
