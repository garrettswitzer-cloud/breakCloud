#pragma once
// Info bar: shows the parameter (or area) under the mouse.
//   name | value (and live modulated value) | range | help text | matrix slots that move it
// Ableton's own Info View cannot show plugin help text, so breakCloud has its own.

#include "Controls.h"

namespace bc::ui
{
class InfoBar : public juce::Component, private juce::Timer
{
public:
    InfoBar (BreakCloudProcessor& p, ModRegistry& reg) : proc (p), registry (reg) { startTimerHz (15); }

    void showParam (const juce::String& id)
    {
        if (id == paramId && title.isEmpty()) return;
        paramId = id; title = {}; help = {};
        repaint();
    }

    void showHelp (const juce::String& t, const juce::String& h)
    {
        if (t == title && paramId.isEmpty()) return;
        paramId = {}; title = t; help = h;
        repaint();
    }

    void clear() { paramId = {}; title = {}; help = {}; repaint(); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::panel);
        g.setColour (col::line);
        g.fillRect (0, 0, getWidth(), 1);

        auto b = getLocalBounds().reduced (12, 4);
        auto line1 = b.removeFromTop (b.getHeight() / 2);
        auto line2 = b;

        if (paramId.isNotEmpty())
        {
            if (auto* prm = proc.apvts.getParameter (paramId))
            {
                const auto meta = paramMeta (paramId);
                g.setColour (col::white);
                g.setFont (mono (11.5f, true));
                const auto name = prm->getName (60);
                g.drawText (name, line1.removeFromLeft (170), juce::Justification::centredLeft);

                juce::String value = prm->getCurrentValueAsText();
                if (prm->getLabel().isNotEmpty()) value << " " << prm->getLabel();
                g.setFont (mono (11.5f));
                g.drawText (value, line1.removeFromLeft (110), juce::Justification::centredLeft);

                const int d = destinationIds().indexOf (paramId);
                const auto mods = registry.describeMods (paramId);
                if (d >= 0 && d < kMaxDests && ! mods.isEmpty())
                {
                    const float live = proc.vis.modNorm[(size_t) d].load();
                    if (live >= 0.0f)
                    {
                        g.setColour (col::mod);
                        g.drawText ("live " + prm->getText (live, 20) + " " + prm->getLabel(),
                                    line1.removeFromLeft (140), juce::Justification::centredLeft);
                    }
                }

                g.setColour (col::dim);
                g.setFont (mono (10.5f));
                if (dynamic_cast<juce::AudioParameterFloat*> (prm) != nullptr)
                    g.drawText ("range " + prm->getText (0.0f, 20) + " .. " + prm->getText (1.0f, 20) + "   double-click = default   right-click = type a value",
                                line1, juce::Justification::centredLeft);

                juce::String l2 = meta.help;
                if (! mods.isEmpty())
                    l2 << "   |   modulated by " << mods.joinIntoString (", ");
                g.setColour (col::text);
                g.setFont (mono (10.5f));
                g.drawText (l2, line2, juce::Justification::centredLeft, true);
                return;
            }
        }

        g.setColour (title.isNotEmpty() ? col::white : col::dim);
        g.setFont (mono (11.5f, true));
        g.drawText (title.isNotEmpty() ? title : juce::String ("INFO"), line1, juce::Justification::centredLeft);
        g.setColour (col::text);
        g.setFont (mono (10.5f));
        g.drawText (title.isNotEmpty() ? help
                                       : juce::String ("Hover any control to see what it does. Amber marks modulation: "
                                                       "the band is the range the matrix can reach, the dot is the live value."),
                    line2, juce::Justification::centredLeft, true);
    }

private:
    void timerCallback() override { if (paramId.isNotEmpty()) repaint(); }

    BreakCloudProcessor& proc;
    ModRegistry& registry;
    juce::String paramId, title, help;
};
} // namespace bc::ui
