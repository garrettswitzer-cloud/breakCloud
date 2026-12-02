#pragma once
// 3D point-cloud view.
//   x = time in the sample, y = brightness, z = loudness. Points are tinted by sample slot.
// Drag a probe's cross handle to move it (writes PHn Probe X/Y).
// Drag the attractor ring to move it (writes Attract X/Y).
// Drag empty space to orbit the view. Double-click to reset the view.

#include "Controls.h"

namespace bc::ui
{
class CloudView : public juce::Component, private juce::Timer
{
public:
    explicit CloudView (BreakCloudProcessor& p) : proc (p)
    {
        tagHelp (*this, "Cloud", defaultHelp());
        startTimerHz (60);
    }

    static juce::String defaultHelp()
    {
        return "Each dot is one grain (a place in a sample): left-right = time, bottom-top = brightness, depth = loudness. "
               "Hover a dot to see it, click it to hear it. Rings mark what plays now. Drag a cross to move a probe "
               "(shift-drag = depth), drag the white ring to move the attractor, drag empty space to rotate.";
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg);
        drawBox (g);

        const auto& vis = proc.vis;
        const int np = vis.numPoints.load();
        constexpr int F = VisualState::pointFields;
        const bool multi = proc.numUsedSlots() > 1;

        if (np == 0)
        {
            g.setColour (col::dim);
            g.setFont (mono (12.0f));
            g.drawText ("drop breaks here  /  + ADD SAMPLES", getLocalBounds(), juce::Justification::centred);
        }

        for (int j = 0; j < np; ++j)
        {
            const float x = vis.pts[(size_t) (j * F + 0)].load (std::memory_order_relaxed);
            const float y = vis.pts[(size_t) (j * F + 1)].load (std::memory_order_relaxed);
            const float z = vis.pts[(size_t) (j * F + 2)].load (std::memory_order_relaxed);
            const float glow = vis.pts[(size_t) (j * F + 3)].load (std::memory_order_relaxed);
            const int smp = (int) vis.pts[(size_t) (j * F + 4)].load (std::memory_order_relaxed);
            float depth = 1.0f;
            const auto s = project (x, y, z, &depth);
            const float size = (1.0f + 2.2f * z + 3.5f * glow) * depth;
            const auto base = multi ? col::sample (smp) : col::white;
            const float heard = vis.slotAudible[(size_t) juce::jlimit (0, kNumSamples - 1, smp)].load() != 0 ? 1.0f : 0.25f;
            g.setColour (base.withAlpha (juce::jlimit (0.04f, 1.0f, (0.15f + 0.7f * z + glow) * heard))
                             .interpolatedWith (col::head (0), juce::jlimit (0.0f, 1.0f, glow * 0.8f)));
            g.fillRect (s.x - size * 0.5f, s.y - size * 0.5f, size, size);
        }

        // Attractor
        {
            const float ax = vis.attractX.load(), ay = vis.attractY.load(), att = vis.attract.load();
            const auto c = project (ax, ay, 0.5f);
            const float r = 6.0f + 30.0f * std::abs (att);
            g.setColour (col::text.withAlpha (0.25f + 0.5f * std::min (1.0f, std::abs (att))));
            if (att >= 0.0f)
                g.drawEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f, 1.0f);
            else
            {
                juce::Path p; p.addEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
                juce::Path dashed; const float d[] = { 3.0f, 4.0f };
                juce::PathStrokeType (1.0f).createDashedStroke (dashed, p, d, 2);
                g.fillPath (dashed);
            }
            g.fillRect (c.x - 4.0f, c.y - 0.5f, 8.0f, 1.0f);
            g.fillRect (c.x - 0.5f, c.y - 4.0f, 1.0f, 8.0f);
        }

        // Probes
        for (int i = 0; i < kNumPlayheads; ++i)
        {
            const auto base = (size_t) (i * VisualState::probeFields);
            const float level = vis.probes[base + 3].load();
            if (level < 0.001f) continue;
            const float px = vis.probes[base + 0].load(), py = vis.probes[base + 1].load();
            const float pr = vis.probes[base + 2].load();
            const float pz = vis.probes[base + 6].load();
            const int cand = (int) vis.probes[base + 4].load();
            const int held = (int) vis.probes[base + 5].load();
            const auto colour = col::head (i);

            const float bx = rawParam (phId (i, "x")), by = rawParam (phId (i, "y"));
            const float orbit = rawParam (phId (i, "orbit"));
            g.setColour (colour.withAlpha (0.18f));
            g.strokePath (circlePath (bx, by, orbit, pz), juce::PathStrokeType (1.0f));

            const auto bh = project (bx, by, pz);
            g.setColour (colour.withAlpha (0.8f));
            g.fillRect (bh.x - 5.0f, bh.y - 0.5f, 10.0f, 1.0f);
            g.fillRect (bh.x - 0.5f, bh.y - 5.0f, 1.0f, 10.0f);

            g.setColour (colour.withAlpha (0.35f + 0.5f * level));
            g.strokePath (circlePath (px, py, pr, pz), juce::PathStrokeType (1.2f));
            const auto pc = project (px, py, pz);
            g.fillEllipse (pc.x - 2.5f, pc.y - 2.5f, 5.0f, 5.0f);

            if (cand >= 0 && cand < np)
            {
                const auto cp = project (vis.pts[(size_t) (cand * F)].load(), vis.pts[(size_t) (cand * F + 1)].load(),
                                         vis.pts[(size_t) (cand * F + 2)].load());
                g.setColour (colour.withAlpha (0.35f));
                g.drawLine (pc.x, pc.y, cp.x, cp.y, 0.8f);
            }

            g.setFont (mono (10.0f));
            g.drawText (juce::String (i + 1) + (held > 1 ? " x" + juce::String (held) : juce::String()),
                        (int) bh.x + 6, (int) bh.y - 14, 40, 12, juce::Justification::left);
        }

        // What is sounding: a ring on the point each voice plays now, and a fading trail for voice 1.
        // In sequence mode the trail walks along the time axis; when the cloud drives, it jumps to caught points.
        for (int i = 0; i < kNumPlayheads; ++i)
        {
            auto& trail = trails[(size_t) i];
            for (int v = 0; v < kMaxVoices; ++v)
            {
                const int pi = vis.playPt[(size_t) (i * kMaxVoices + v)].load();
                if (v == 0)
                {
                    if (pi >= 0 && pi < np && (trail.empty() || trail.back() != pi)) trail.push_back (pi);
                    if (pi < 0 && ! trail.empty()) trail.erase (trail.begin());
                    while (trail.size() > 24) trail.erase (trail.begin());
                }
                if (pi < 0 || pi >= np) continue;
                const auto sp = project (vis.pts[(size_t) (pi * F)].load(), vis.pts[(size_t) (pi * F + 1)].load(),
                                         vis.pts[(size_t) (pi * F + 2)].load());
                const float r = v == 0 ? 6.0f : 4.0f;
                g.setColour (col::head (i).withAlpha (v == 0 ? 1.0f : 0.7f));
                g.drawEllipse (sp.x - r, sp.y - r, r * 2.0f, r * 2.0f, v == 0 ? 1.6f : 1.0f);
            }

            for (size_t t = 0; t < trail.size(); ++t)
            {
                const int pi = trail[t];
                if (pi >= np) continue;
                const auto sp = project (vis.pts[(size_t) (pi * F)].load(), vis.pts[(size_t) (pi * F + 1)].load(),
                                         vis.pts[(size_t) (pi * F + 2)].load());
                const float a = (float) (t + 1) / (float) trail.size();
                g.setColour (col::head (i).withAlpha (0.5f * a));
                g.fillEllipse (sp.x - 1.5f, sp.y - 1.5f, 3.0f, 3.0f);
            }
        }

        for (int pi : { vis.auditionPt.load(), hoverPt })
        {
            if (pi < 0 || pi >= np) continue;
            const auto sp = project (vis.pts[(size_t) (pi * F)].load(), vis.pts[(size_t) (pi * F + 1)].load(),
                                     vis.pts[(size_t) (pi * F + 2)].load());
            g.setColour (col::white);
            g.drawEllipse (sp.x - 7.0f, sp.y - 7.0f, 14.0f, 14.0f, 1.0f);
        }

        g.setColour (col::dim);
        g.setFont (mono (10.0f));
        g.drawText ("x time   y bright   z loud      rings = sounding now      click a dot to hear it", getLocalBounds().reduced (8, 6),
                    juce::Justification::bottomLeft);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragParamX = dragParamY = nullptr;
        startPos = e.position;
        startYaw = yaw; startPitch = pitch;

        auto tryHandle = [&] (float hx, float hy, float hz, const juce::String& idX, const juce::String& idY, const juce::String& idZ)
        {
            if (project (hx, hy, hz).getDistanceFrom (e.position) < 12.0f)
            {
                if (e.mods.isShiftDown() && idZ.isNotEmpty())
                {
                    // Shift-drag: up/down moves the probe in depth (Z)
                    dragParamX = proc.apvts.getParameter (idZ);
                    dragParamY = nullptr;
                    dragZ = true;
                }
                else
                {
                    dragParamX = proc.apvts.getParameter (idX);
                    dragParamY = proc.apvts.getParameter (idY);
                    dragZ = false;
                }
                return true;
            }
            return false;
        };

        for (int i = 0; i < kNumPlayheads && dragParamX == nullptr; ++i)
            if (rawParam (phId (i, "level")) > 0.001f)
                tryHandle (rawParam (phId (i, "x")), rawParam (phId (i, "y")), rawParam (phId (i, "z")),
                           phId (i, "x"), phId (i, "y"), phId (i, "z"));

        if (dragParamX == nullptr)
            tryHandle (rawParam ("attractX"), rawParam ("attractY"), 0.5f, "attractX", "attractY", {});

        if (dragParamX != nullptr)
        {
            startX = dragParamX->getValue();
            dragParamX->beginChangeGesture();
            if (dragParamY != nullptr)
            {
                startY = dragParamY->getValue();
                dragParamY->beginChangeGesture();
            }
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        const auto d = e.position - startPos;
        if (dragParamX != nullptr && dragZ)
        {
            dragParamX->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, startX - d.y / (getHeight() * 0.62f)));
        }
        else if (dragParamX != nullptr)
        {
            dragParamX->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, startX + d.x / (getWidth() * 0.62f)));
            dragParamY->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, startY - d.y / (getHeight() * 0.62f)));
        }
        else
        {
            yaw = startYaw + d.x * 0.008f;
            pitch = juce::jlimit (-1.2f, 1.2f, startPitch + d.y * 0.008f);
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (dragParamX != nullptr)
        {
            dragParamX->endChangeGesture();
            if (dragParamY != nullptr) dragParamY->endChangeGesture();
        }
        else if (e.mouseWasClicked())
        {
            // A click (no drag) on a point plays it
            const int pt = pointNear (e.position);
            if (pt >= 0) proc.auditionPoint (pt);
        }
        dragParamX = dragParamY = nullptr;
        dragZ = false;
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        // Runs before the editor's hover listener, so the info bar shows the point under the mouse
        hoverPt = pointNear (e.position);
        BreakCloudProcessor::PointInfo info;
        if (hoverPt >= 0 && proc.getPointInfo (hoverPt, info))
        {
            constexpr int F = VisualState::pointFields;
            const float x = proc.vis.pts[(size_t) (hoverPt * F)].load(), y = proc.vis.pts[(size_t) (hoverPt * F + 1)].load();
            const float z = proc.vis.pts[(size_t) (hoverPt * F + 2)].load();
            const float spread = rawParam ("spread");
            const float dy = y - (0.5f + (info.hy - 0.5f) * spread), dx = x - (0.5f + (info.hx - 0.5f) * spread), dz = z - info.hz;
            const float semis = rawParam ("warpPitch") * dy * 48.0f;
            const auto& slot = proc.slotInfo[(size_t) juce::jlimit (0, kNumSamples - 1, info.slot)];

            getProperties().set ("helpTitle", "Point " + juce::String (hoverPt) + "   S" + juce::String (info.slot + 1) + " " + slot.name
                                              + "   at " + juce::String (info.startSec, 3) + " s   slice " + juce::String (info.slice + 1));
            getProperties().set ("help", "Home: time " + juce::String (info.hx, 2) + ", bright " + juce::String (info.hy, 2)
                                         + ", loud " + juce::String (info.hz, 2) + ".   Moved: " + signedStr (dy) + " up, "
                                         + signedStr (dx) + " right, " + signedStr (dz) + " front   =>  pitch "
                                         + signedStr (semis, 1) + " st.   Grain length about " + juce::String (slot.msPerPoint, 1)
                                         + " ms.   Click to hear it.");
        }
        else
        {
            getProperties().set ("helpTitle", "Cloud");
            getProperties().set ("help", defaultHelp());
        }
    }

    void mouseExit (const juce::MouseEvent&) override { hoverPt = -1; }

    void mouseDoubleClick (const juce::MouseEvent&) override { yaw = 0.35f; pitch = 0.25f; }

private:
    void timerCallback() override
    {
        autoT += 1.0f / 60.0f;
        repaint();
    }

    float rawParam (const juce::String& id) const
    {
        auto* p = proc.apvts.getRawParameterValue (id);
        return p != nullptr ? p->load() : 0.0f;
    }

    static juce::String signedStr (float v, int decimals = 2)
    {
        return (v >= 0 ? "+" : "") + juce::String (v, decimals);
    }

    /** Nearest point to a screen position, within 7 px (or -1). */
    int pointNear (juce::Point<float> pos) const
    {
        constexpr int F = VisualState::pointFields;
        const int np = proc.vis.numPoints.load();
        int best = -1;
        float bestD = 49.0f;
        for (int j = 0; j < np; ++j)
        {
            const auto s = project (proc.vis.pts[(size_t) (j * F)].load(), proc.vis.pts[(size_t) (j * F + 1)].load(),
                                    proc.vis.pts[(size_t) (j * F + 2)].load());
            const float d = s.getDistanceSquaredFrom (pos);
            if (d < bestD) { bestD = d; best = j; }
        }
        return best;
    }

    juce::Point<float> project (float x, float y, float z, float* depth = nullptr) const
    {
        const float wob = 0.06f * std::sin (autoT * 0.2f);
        const float cyaw = yaw + wob;
        const float cx = x - 0.5f, cyv = y - 0.5f, cz = z - 0.5f;

        const float x1 = cx * std::cos (cyaw) + cz * std::sin (cyaw);
        const float z1 = -cx * std::sin (cyaw) + cz * std::cos (cyaw);
        const float y2 = cyv * std::cos (pitch) - z1 * std::sin (pitch);
        const float z2 = cyv * std::sin (pitch) + z1 * std::cos (pitch);

        const float persp = 2.4f / (2.4f + z2);
        if (depth != nullptr) *depth = persp;

        return { getWidth() * 0.5f + x1 * getWidth() * 0.62f * persp,
                 getHeight() * 0.48f - y2 * getHeight() * 0.62f * persp };
    }

    juce::Path circlePath (float cx, float cy, float r, float cz = 0.5f) const
    {
        juce::Path p;
        for (int k = 0; k <= 40; ++k)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) k / 40.0f;
            const auto s = project (cx + r * std::cos (a), cy + r * std::sin (a), cz);
            if (k == 0) p.startNewSubPath (s); else p.lineTo (s);
        }
        return p;
    }

    void drawBox (juce::Graphics& g) const
    {
        g.setColour (col::line.withAlpha (0.6f));
        for (int e = 0; e < 12; ++e)
        {
            const int axis = e / 4, a = e & 1, b = (e >> 1) & 1;
            float p0[3], p1[3];
            for (int k = 0, o = 0; k < 3; ++k)
            {
                if (k == axis) { p0[k] = 0.0f; p1[k] = 1.0f; }
                else { p0[k] = p1[k] = (float) (o == 0 ? a : b); ++o; }
            }
            const auto s0 = project (p0[0], p0[1], p0[2]), s1 = project (p1[0], p1[1], p1[2]);
            g.drawLine (s0.x, s0.y, s1.x, s1.y, 0.6f);
        }
    }

    BreakCloudProcessor& proc;
    std::array<std::vector<int>, kNumPlayheads> trails;
    float yaw = 0.35f, pitch = 0.25f, autoT = 0.0f;
    float startYaw = 0, startPitch = 0, startX = 0, startY = 0;
    juce::Point<float> startPos;
    juce::RangedAudioParameter* dragParamX = nullptr;
    juce::RangedAudioParameter* dragParamY = nullptr;
    bool dragZ = false;
    int hoverPt = -1;
};

//==============================================================================
/** One waveform lane per loaded sample, with a line for every active grain voice. */
class WaveStrip : public juce::Component, private juce::Timer
{
public:
    explicit WaveStrip (BreakCloudProcessor& p) : proc (p)
    {
        tagHelp (*this, "Samples",
                 "One lane per sample. Ticks at the bottom are the detected slices. "
                 "Coloured lines are the playing grains, in the colour of their playhead.");
        startTimerHz (30);
    }

    static juce::String defaultHelp()
    {
        return "Each dot is one grain (a place in a sample): left-right = time, bottom-top = brightness, depth = loudness. "
               "Hover a dot to see it, click it to hear it. Rings mark what plays now. Drag a cross to move a probe "
               "(shift-drag = depth), drag the white ring to move the attractor, drag empty space to rotate.";
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg);
        g.setColour (col::line);
        g.fillRect (0, 0, getWidth(), 1);

        std::vector<int> used;
        for (int s = 0; s < kNumSamples; ++s)
            if (proc.slotInfo[(size_t) s].used()) used.push_back (s);
        if (used.empty()) return;

        const float w = (float) getWidth();
        const float laneH = (float) (getHeight() - 2) / (float) used.size();

        for (size_t lane = 0; lane < used.size(); ++lane)
        {
            const int s = used[lane];
            const auto& info = proc.slotInfo[(size_t) s];
            const float top = 2.0f + laneH * (float) lane;
            const float mid = top + laneH * 0.5f;

            const bool heard = proc.vis.slotAudible[(size_t) s].load() != 0;
            g.setColour (col::sample (s).withAlpha (heard ? 0.35f : 0.1f));
            for (size_t i = 0; i < info.peaks.size(); ++i)
            {
                const float x = w * (float) i / (float) info.peaks.size();
                const float a = info.peaks[i] * laneH * 0.42f;
                g.fillRect (x, mid - a, 1.0f, a * 2.0f);
            }
            g.setColour (col::text.withAlpha (0.4f));
            for (auto o : info.onsetsNorm)
                g.fillRect (o * w, top + laneH - 4.0f, 1.0f, 4.0f);

            if (used.size() > 1)
            {
                g.setColour (col::dim);
                g.setFont (mono (9.0f));
                g.drawText ("S" + juce::String (s + 1), 4, (int) top, 24, 12, juce::Justification::left);
            }

            for (int i = 0; i < kNumPlayheads; ++i)
                for (int v = 0; v < kMaxVoices; ++v)
                {
                    const auto k = (size_t) (i * kMaxVoices + v);
                    const float pos = proc.vis.heads[k].load();
                    if (pos < 0.0f || proc.vis.headSlot[k].load() != s) continue;
                    g.setColour (col::head (i).withAlpha (v == 0 ? 1.0f : 0.55f));
                    g.fillRect (pos * w, top + 1.0f, v == 0 ? 1.5f : 1.0f, laneH - 2.0f);
                }
        }
    }

private:
    void timerCallback() override { repaint(); }
    BreakCloudProcessor& proc;
};
} // namespace bc::ui
