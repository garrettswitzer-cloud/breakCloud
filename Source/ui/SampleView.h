#pragma once
// Sample view: shows the loaded samples and what plays in them.
//   LANES  one lane per sample, at least kMinLane px high; scroll with the mouse wheel when they do not fit.
//   FOCUS  a list of all samples on the left, and one big waveform of the selected sample on the right:
//          beat ruler, numbered slices, a line per playing grain, click to hear the grain there.
//   AUTO   LANES for up to 3 samples, FOCUS for 4 or more.
// Mode and selected sample are saved in the plugin state.

#include "Controls.h"

namespace bc::ui
{
class SampleView : public juce::Component, private juce::Timer
{
public:
    explicit SampleView (BreakCloudProcessor& p) : proc (p)
    {
        const char* names[] = { "AUTO", "LANES", "FOCUS" };
        for (int m = 0; m < 3; ++m)
        {
            auto& b = modeButtons[(size_t) m];
            b.setButtonText (names[m]);
            b.setClickingTogglesState (false);
            b.setColour (juce::TextButton::buttonOnColourId, col::line);
            b.onClick = [this, m] { setMode (m); };
            addAndMakeVisible (b);
        }
        tagHelp (modeButtons[0], "Auto", "Lanes for up to 3 samples, Focus for 4 or more.");
        tagHelp (modeButtons[1], "Lanes", "One lane per sample. Scroll with the mouse wheel when they do not fit. Click a lane to select it, double-click to focus it.");
        tagHelp (modeButtons[2], "Focus", "A list of samples on the left and one big waveform. Click a sample in the list to show it. Click the waveform to hear the grain there.");
        tagHelp (*this, "Samples",
                 "Shows the loaded samples. Ticks are the detected slices, coloured lines are the playing grains (one per voice, in the playhead colour). "
                 "Dim samples are muted. Drop audio files anywhere on breakCloud to add samples.");
        mode = (int) proc.apvts.state.getProperty ("sampleViewMode", 0);
        selected = (int) proc.apvts.state.getProperty ("sampleViewSlot", 0);
        updateButtons();
        startTimerHz (30);
    }

    void resized() override
    {
        auto h = getLocalBounds().removeFromTop (kHeader).reduced (4, 3);
        for (int m = 2; m >= 0; --m)
        {
            modeButtons[(size_t) m].setBounds (h.removeFromRight (52));
            h.removeFromRight (3);
        }
    }

    // Use the own visible flag, not isShowing(): the view is made before the editor is on screen,
    // and isShowing() is false then. (In 0.6 that stopped the timer, and the lanes only redrew on a click.)
    void visibilityChanged() override { if (isVisible()) startTimerHz (30); else stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg);
        g.setColour (col::line);
        g.fillRect (0, kHeader - 1, getWidth(), 1);
        g.setColour (col::dim);
        g.setFont (mono (10.0f));
        g.drawText ("SAMPLES", 8, 0, 80, kHeader, juce::Justification::centredLeft);

        const auto used = shownSlots();
        if (used.empty())
        {
            g.drawText ("no samples - drop audio files here or use + ADD", getLocalBounds().withTrimmedTop (kHeader),
                        juce::Justification::centred);
            return;
        }
        if (! contains (used, selected)) selected = used.front();

        if (effectiveMode (used) == 2) paintFocus (g, used);
        else                           paintLanes (g, used);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto used = shownSlots();
        if (used.empty() || e.y < kHeader) return;

        // Trim handles: drag the left or right edge of the playable part
        dragSlot = -1;
        if (const auto h = handleAt (e.getPosition(), used); h.slot >= 0)
        {
            dragSlot = h.slot;
            dragId = smpId (h.slot, h.isEnd ? "end" : "start");
            dragRect = h.wave;
            if (auto* prm = proc.apvts.getParameter (dragId)) prm->beginChangeGesture();
            return;
        }

        if (effectiveMode (used) == 2)
        {
            const auto list = listArea();
            if (list.contains (e.getPosition()))
            {
                const int row = (e.y - list.getY()) / listRow (used.size());
                if (row >= 0 && row < (int) used.size()) select (used[(size_t) row]);
                return;
            }
            const auto wave = focusWaveArea();
            if (wave.contains (e.getPosition()))
                audition (selected, (double) (e.x - wave.getX()) / (double) wave.getWidth());
            return;
        }

        const int lane = laneAt (e.y, used);
        if (lane >= 0) select (used[(size_t) lane]);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragSlot < 0) return;
        if (auto* prm = proc.apvts.getParameter (dragId))
        {
            const float pct = juce::jlimit (0.0f, 100.0f, 100.0f * (float) (e.x - dragRect.getX()) / (float) juce::jmax (1, dragRect.getWidth()));
            prm->setValueNotifyingHost (prm->convertTo0to1 (pct));
        }
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragSlot >= 0)
            if (auto* prm = proc.apvts.getParameter (dragId)) prm->endChangeGesture();
        dragSlot = -1;
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto used = shownSlots();
        setMouseCursor (handleAt (e.getPosition(), used).slot >= 0 ? juce::MouseCursor::LeftRightResizeCursor
                                                                    : juce::MouseCursor::NormalCursor);
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const auto used = shownSlots();
        // Double-click on a trim handle resets it (0 % / 100 %)
        if (const auto h = handleAt (e.getPosition(), used); h.slot >= 0)
        {
            if (auto* prm = proc.apvts.getParameter (smpId (h.slot, h.isEnd ? "end" : "start")))
            {
                prm->beginChangeGesture();
                prm->setValueNotifyingHost (prm->getDefaultValue());
                prm->endChangeGesture();
            }
            return;
        }
        if (effectiveMode (used) != 2 && laneAt (e.y, used) >= 0) setMode (2);
    }

    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        scroll = juce::jmax (0, scroll - (int) (w.deltaY * 120.0f));
        repaint();
    }

private:
    static constexpr int kHeader = 24, kMinLane = 40, kListW = 180, kGrab = 5;

    float rawValue (const juce::String& id) const
    {
        auto* v = proc.apvts.getRawParameterValue (id);
        return v != nullptr ? v->load() : 0.0f;
    }

    /** Trim of a slot as fractions of the file (unmodulated values, ordered). */
    std::pair<float, float> trimOf (int slot) const
    {
        float a = rawValue (smpId (slot, "start")) * 0.01f, b = rawValue (smpId (slot, "end")) * 0.01f;
        if (b < a) std::swap (a, b);
        return { a, b };
    }

    /** The waveform rectangle of a slot in the current mode (empty if it is not on screen). */
    juce::Rectangle<int> waveRect (int slot, const std::vector<int>& used) const
    {
        if (effectiveMode (used) == 2)
            return slot == selected ? focusWaveArea().withTrimmedBottom (9) : juce::Rectangle<int>();
        const auto area = body();
        const int lh = laneHeight (used);
        for (size_t lane = 0; lane < used.size(); ++lane)
            if (used[lane] == slot)
                return juce::Rectangle<int> (area.getX(), area.getY() + (int) lane * lh - scroll, area.getWidth(), lh)
                           .withTrimmedLeft (130).reduced (2, 3);
        return {};
    }

    struct Handle { int slot = -1; bool isEnd = false; juce::Rectangle<int> wave; };

    Handle handleAt (juce::Point<int> pt, const std::vector<int>& used) const
    {
        for (int s : used)
        {
            if (proc.slotInfo[(size_t) s].missing) continue;
            const auto w = waveRect (s, used);
            if (w.isEmpty() || ! w.expanded (kGrab, 0).contains (pt)) continue;
            const auto [a, b] = trimOf (s);
            const float xa = (float) w.getX() + a * (float) w.getWidth(), xb = (float) w.getX() + b * (float) w.getWidth();
            const float da = std::abs ((float) pt.x - xa), db = std::abs ((float) pt.x - xb);
            if (juce::jmin (da, db) <= (float) kGrab) return { s, db < da, w };
        }
        return {};
    }

    /** "16 beats" or "16 beats, plays 8.0" when trim or Varispeed pitch change the loop length. */
    juce::String loopText (int slot) const
    {
        const int beats = proc.slotBeats[(size_t) slot].load();
        const auto [a, b] = trimOf (slot);
        const float st = rawValue (smpId (slot, "pitch"));
        const bool vari = rawValue (smpId (slot, "pitchMode")) < 0.5f;
        const double loop = beats * (b - a) / (vari ? std::pow (2.0, st / 12.0) : 1.0);
        juce::String t = juce::String (beats) + " beats";
        if (std::abs (loop - beats) > 0.01) t << ", plays " << juce::String (loop, 2);
        if (std::abs (st) > 0.01f) t << "   " << (st > 0 ? "+" : "") << juce::String (st, 1) << " st " << (vari ? "vari" : "keep");
        return t;
    }

    /** List row height: 24 px, smaller (down to 14 px) when many samples must fit. */
    int listRow (size_t n) const { return juce::jlimit (14, 24, listArea().getHeight() / juce::jmax (1, (int) n)); }

    static bool contains (const std::vector<int>& v, int x) { return std::find (v.begin(), v.end(), x) != v.end(); }

    /** Slots with a sample, or a missing sample (shown greyed). */
    std::vector<int> shownSlots() const
    {
        std::vector<int> v;
        for (int s = 0; s < kNumSamples; ++s)
            if (proc.slotInfo[(size_t) s].name.isNotEmpty()) v.push_back (s);
        return v;
    }

    int effectiveMode (const std::vector<int>& used) const
    {
        if (mode == 0) return used.size() >= 4 ? 2 : 1;
        return mode;
    }

    void setMode (int m)
    {
        mode = m;
        proc.apvts.state.setProperty ("sampleViewMode", m, nullptr);
        scroll = 0;
        updateButtons();
        repaint();
    }

    void select (int slot)
    {
        selected = slot;
        proc.apvts.state.setProperty ("sampleViewSlot", slot, nullptr);
        repaint();
    }

    void updateButtons()
    {
        for (int m = 0; m < 3; ++m) modeButtons[(size_t) m].setToggleState (m == mode, juce::dontSendNotification);
    }

    void audition (int slot, double norm)
    {
        const int pt = proc.pointAtPosition (slot, norm);
        if (pt >= 0) proc.auditionPoint (pt);
    }

    juce::Rectangle<int> body() const       { return getLocalBounds().withTrimmedTop (kHeader); }
    juce::Rectangle<int> listArea() const   { return body().removeFromLeft (kListW); }
    juce::Rectangle<int> focusWaveArea() const { return body().withTrimmedLeft (kListW + 1).reduced (6, 4).withTrimmedTop (14); }

    int laneHeight (const std::vector<int>& used) const
    {
        return juce::jmax (kMinLane, body().getHeight() / juce::jmax (1, (int) used.size()));
    }

    int laneAt (int y, const std::vector<int>& used) const
    {
        const int lh = laneHeight (used);
        const int idx = (y - kHeader + scroll) / lh;
        return (idx >= 0 && idx < (int) used.size()) ? idx : -1;
    }

    // Number of playing voices on a slot
    int activeVoices (int slot) const
    {
        int n = 0;
        for (int k = 0; k < kNumPlayheads * kMaxVoices; ++k)
            if (proc.vis.heads[(size_t) k].load() >= 0.0f && proc.vis.headSlot[(size_t) k].load() == slot) ++n;
        return n;
    }

    void drawWave (juce::Graphics& g, juce::Rectangle<float> r, int slot, bool big) const
    {
        const auto& info = proc.slotInfo[(size_t) slot];
        const bool heard = proc.vis.slotAudible[(size_t) slot].load() != 0;
        const float mid = r.getCentreY();

        if (info.missing)
        {
            g.setColour (juce::Colour (0xffd04a3a));
            g.setFont (mono (10.0f));
            g.drawText ("missing: " + info.file.getFullPathName() + "  - drop the file on its Samples row to relink",
                        r.toNearestInt(), juce::Justification::centredLeft, true);
            return;
        }

        g.setColour (col::sample (slot).withAlpha (heard ? (big ? 0.55f : 0.4f) : 0.12f));
        const int n = (int) info.peaks.size();
        const float colW = juce::jmax (1.0f, r.getWidth() / (float) juce::jmax (1, n));
        for (int i = 0; i < n; ++i)
        {
            const float x = r.getX() + r.getWidth() * (float) i / (float) n;
            const float a = info.peaks[(size_t) i] * r.getHeight() * 0.46f;
            g.fillRect (x, mid - a, colW, a * 2.0f);
        }

        // Slices (numbers only where there is room for them)
        g.setFont (mono (9.0f));
        float lastLabelX = -1000.0f;
        for (size_t k = 0; k < info.onsetsNorm.size(); ++k)
        {
            const float x = r.getX() + info.onsetsNorm[k] * r.getWidth();
            g.setColour (col::text.withAlpha (big ? 0.35f : 0.4f));
            if (big) g.fillRect (x, r.getY(), 1.0f, r.getHeight());
            else     g.fillRect (x, r.getBottom() - 4.0f, 1.0f, 4.0f);
            if (big && x - lastLabelX >= 18.0f)
            {
                g.setColour (col::dim);
                g.drawText (juce::String ((int) k + 1), (int) x + 2, (int) r.getY(), 24, 11, juce::Justification::left);
                lastLabelX = x;
            }
        }

        // Playing grains
        for (int i = 0; i < kNumPlayheads; ++i)
            for (int v = 0; v < kMaxVoices; ++v)
            {
                const auto k = (size_t) (i * kMaxVoices + v);
                const float pos = proc.vis.heads[k].load();
                if (pos < 0.0f || proc.vis.headSlot[k].load() != slot) continue;
                g.setColour (col::head (i).withAlpha (v == 0 ? 1.0f : 0.55f));
                g.fillRect (r.getX() + pos * r.getWidth(), r.getY(), v == 0 ? (big ? 2.0f : 1.5f) : 1.0f, r.getHeight());
            }

        // Trim: dim the parts outside Start..End, and draw the two handles
        const auto [a, b] = trimOf (slot);
        const float xa = r.getX() + a * r.getWidth(), xb = r.getX() + b * r.getWidth();
        g.setColour (col::bg.withAlpha (0.7f));
        g.fillRect (r.getX(), r.getY(), xa - r.getX(), r.getHeight());
        g.fillRect (xb, r.getY(), r.getRight() - xb, r.getHeight());
        if (a > 0.0f || b < 1.0f)
        {
            g.setColour (col::white.withAlpha (0.8f));
            g.fillRect (xa - 0.5f, r.getY(), 1.0f, r.getHeight());
            g.fillRect (xb - 0.5f, r.getY(), 1.0f, r.getHeight());
            g.fillRect (xa, r.getY(), 4.0f, 2.0f);
            g.fillRect (xb - 4.0f, r.getY(), 4.0f, 2.0f);
        }
    }

    void paintLanes (juce::Graphics& g, const std::vector<int>& used)
    {
        const auto area = body();
        const int lh = laneHeight (used);
        const int total = lh * (int) used.size();
        scroll = juce::jlimit (0, juce::jmax (0, total - area.getHeight()), scroll);

        g.saveState();
        g.reduceClipRegion (area);
        for (size_t lane = 0; lane < used.size(); ++lane)
        {
            const int s = used[lane];
            const auto r = juce::Rectangle<int> (area.getX(), area.getY() + (int) lane * lh - scroll, area.getWidth(), lh);
            if (r.getBottom() < area.getY() || r.getY() > area.getBottom()) continue;

            if (s == selected) { g.setColour (col::panel); g.fillRect (r); }
            g.setColour (col::line);
            g.fillRect (r.getX(), r.getBottom() - 1, r.getWidth(), 1);

            auto label = r.withWidth (130).reduced (6, 2);
            g.setColour (col::sample (s));
            g.fillRect (label.getX(), label.getY() + 4, 6, 6);
            g.setColour (s == selected ? col::white : col::text);
            g.setFont (mono (10.0f));
            g.drawText ("S" + juce::String (s + 1) + " " + proc.slotInfo[(size_t) s].name, label.withTrimmedLeft (10).removeFromTop (14),
                        juce::Justification::centredLeft, true);
            const int nv = activeVoices (s);
            juce::String sub = nv > 0 ? juce::String (nv) + (nv == 1 ? " voice" : " voices") : juce::String();
            if (const float st = rawValue (smpId (s, "pitch")); std::abs (st) > 0.01f)
                sub << (sub.isEmpty() ? "" : "  ") << (st > 0 ? "+" : "") << juce::String (st, 1) << " st";
            if (sub.isNotEmpty())
            {
                g.setColour (col::dim);
                g.drawText (sub, label.withTrimmedLeft (10).withTrimmedTop (14).removeFromTop (12), juce::Justification::centredLeft);
            }
            drawWave (g, r.withTrimmedLeft (130).reduced (2, 3).toFloat(), s, false);
        }
        g.restoreState();

        if (total > area.getHeight())
        {
            const float frac = (float) area.getHeight() / (float) total;
            const float y = (float) area.getY() + (float) scroll / (float) total * (float) area.getHeight();
            g.setColour (col::line);
            g.fillRect ((float) getWidth() - 4.0f, y, 3.0f, frac * (float) area.getHeight());
        }
    }

    void paintFocus (juce::Graphics& g, const std::vector<int>& used)
    {
        // List
        const auto list = listArea();
        g.setColour (col::panel);
        g.fillRect (list);
        g.setColour (col::line);
        g.fillRect (list.getRight(), list.getY(), 1, list.getHeight());

        const int rowH = listRow (used.size());
        for (size_t row = 0; row < used.size(); ++row)
        {
            const int s = used[row];
            const auto r = juce::Rectangle<int> (list.getX(), list.getY() + (int) row * rowH, list.getWidth(), rowH);
            if (r.getY() > list.getBottom()) break;
            if (s == selected) { g.setColour (col::line); g.fillRect (r); }

            const bool heard = proc.vis.slotAudible[(size_t) s].load() != 0;
            g.setColour (col::sample (s).withAlpha (heard ? 1.0f : 0.3f));
            g.fillRect (r.getX() + 6, r.getCentreY() - 3, 6, 6);
            g.setColour (proc.slotInfo[(size_t) s].missing ? juce::Colour (0xffd04a3a) : (s == selected ? col::white : col::text));
            g.setFont (mono (10.0f));
            g.drawText ("S" + juce::String (s + 1) + " " + proc.slotInfo[(size_t) s].name, r.withTrimmedLeft (18).withTrimmedRight (30),
                        juce::Justification::centredLeft, true);

            // Activity: one dot per playing voice (max 8)
            const int nv = juce::jmin (8, activeVoices (s));
            for (int d = 0; d < nv; ++d)
            {
                g.setColour (col::mod);
                g.fillRect (r.getRight() - 6 - (d % 4) * 5, r.getCentreY() - 4 + (d / 4) * 5, 3, 3);
            }
        }

        // Big waveform of the selected sample
        const auto wave = focusWaveArea();
        const auto& info = proc.slotInfo[(size_t) selected];
        g.setColour (col::text);
        g.setFont (mono (10.0f, true));
        g.drawText ("S" + juce::String (selected + 1) + "  " + info.name + "   " + juce::String (info.seconds, 2) + " s   "
                        + loopText (selected) + "   "
                        + juce::String ((int) info.onsetsNorm.size()) + " slices   " + juce::String (info.cloudPoints) + " points",
                    wave.getX(), wave.getY() - 14, wave.getWidth(), 12, juce::Justification::centredLeft, true);

        // Beat ruler
        const int beats = juce::jmax (1, proc.slotBeats[(size_t) selected].load());
        for (int b = 0; b <= beats; ++b)
        {
            const float x = (float) wave.getX() + (float) wave.getWidth() * (float) b / (float) beats;
            g.setColour (b % 4 == 0 ? col::dim : col::line);
            g.fillRect (x, (float) wave.getBottom() - (b % 4 == 0 ? 8.0f : 4.0f), 1.0f, b % 4 == 0 ? 8.0f : 4.0f);
        }

        drawWave (g, wave.toFloat().withTrimmedBottom (9), selected, true);

        const auto mouse = getMouseXYRelative();
        if (wave.contains (mouse))
        {
            g.setColour (col::white.withAlpha (0.5f));
            g.fillRect (mouse.x, wave.getY(), 1, wave.getHeight());
        }
    }

    void timerCallback() override { if (isShowing()) repaint(); }

    BreakCloudProcessor& proc;
    std::array<juce::TextButton, 3> modeButtons;
    int mode = 0, selected = 0, scroll = 0;
    int dragSlot = -1;
    juce::String dragId;
    juce::Rectangle<int> dragRect;
};

//==============================================================================
/** Drag bar between the cloud and the sample view. */
class SplitBar : public juce::Component
{
public:
    std::function<void (int deltaY)> onDrag;

    SplitBar()
    {
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        tagHelp (*this, "Resize", "Drag up or down to give more space to the cloud or to the sample view.");
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg);
        g.setColour (isMouseOverOrDragging() ? col::dim : col::line);
        g.fillRect (0, getHeight() / 2, getWidth(), 1);
        g.fillRect (getWidth() / 2 - 12, getHeight() / 2 - 2, 24, 1);
        g.fillRect (getWidth() / 2 - 12, getHeight() / 2 + 2, 24, 1);
    }

    void mouseDown (const juce::MouseEvent&) override { last = 0; }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const int d = e.getDistanceFromDragStartY() - last;
        last = e.getDistanceFromDragStartY();
        if (onDrag) onDrag (d);
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }

private:
    int last = 0;
};
} // namespace bc::ui
