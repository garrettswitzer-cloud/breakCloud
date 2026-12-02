#pragma once
// 3D point-cloud view.
//   x = time in the sample, y = brightness, z = loudness.
// Drag a probe's cross handle to move it (writes PHn Probe X/Y).
// Drag the attractor ring to move it (writes Attract X/Y).
// Drag empty space to orbit the view. Double-click to reset the view.

#include "../PluginProcessor.h"
#include "Style.h"

namespace bc::ui
{
class CloudView : public juce::Component, private juce::Timer
{
public:
    explicit CloudView (BreakCloudProcessor& p) : proc (p) { startTimerHz (60); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg);
        drawBox (g);

        const auto& vis = proc.vis;
        const int np = vis.numPoints.load();

        if (np == 0)
        {
            g.setColour (col::dim);
            g.setFont (mono (12.0f));
            g.drawText ("drop a break here  /  LOAD", getLocalBounds(), juce::Justification::centred);
        }

        // Points
        for (int j = 0; j < np; ++j)
        {
            const float x = vis.pts[(size_t) j * 4 + 0].load (std::memory_order_relaxed);
            const float y = vis.pts[(size_t) j * 4 + 1].load (std::memory_order_relaxed);
            const float z = vis.pts[(size_t) j * 4 + 2].load (std::memory_order_relaxed);
            const float glow = vis.pts[(size_t) j * 4 + 3].load (std::memory_order_relaxed);
            float depth = 1.0f;
            const auto s = project (x, y, z, &depth);
            const float size = (1.0f + 2.2f * z + 3.5f * glow) * depth;
            g.setColour (col::white.withAlpha (juce::jlimit (0.08f, 1.0f, 0.15f + 0.7f * z + glow))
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
            const int cand = (int) vis.probes[base + 4].load();
            const auto colour = col::head (i);

            // Orbit around the (unmodulated) base position
            const float bx = rawParam (phId (i, "x")), by = rawParam (phId (i, "y"));
            const float orbit = rawParam (phId (i, "orbit"));
            g.setColour (colour.withAlpha (0.18f));
            g.strokePath (circlePath (bx, by, orbit), juce::PathStrokeType (1.0f));

            // Base handle
            const auto bh = project (bx, by, 0.5f);
            g.setColour (colour.withAlpha (0.8f));
            g.fillRect (bh.x - 5.0f, bh.y - 0.5f, 10.0f, 1.0f);
            g.fillRect (bh.x - 0.5f, bh.y - 5.0f, 1.0f, 10.0f);

            // Catch radius around the live probe
            g.setColour (colour.withAlpha (0.35f + 0.5f * level));
            g.strokePath (circlePath (px, py, pr), juce::PathStrokeType (1.2f));
            const auto pc = project (px, py, 0.5f);
            g.fillEllipse (pc.x - 2.5f, pc.y - 2.5f, 5.0f, 5.0f);

            if (cand >= 0 && cand < np)
            {
                const auto cp = project (vis.pts[(size_t) cand * 4].load(), vis.pts[(size_t) cand * 4 + 1].load(),
                                         vis.pts[(size_t) cand * 4 + 2].load());
                g.setColour (colour.withAlpha (0.6f));
                g.drawLine (pc.x, pc.y, cp.x, cp.y, 1.0f);
            }

            g.setFont (mono (10.0f));
            g.drawText (juce::String (i + 1), (int) bh.x + 6, (int) bh.y - 14, 20, 12, juce::Justification::left);
        }

        g.setColour (col::dim);
        g.setFont (mono (10.0f));
        g.drawText ("x time   y bright   z loud", getLocalBounds().reduced (8, 6), juce::Justification::bottomLeft);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragParamX = dragParamY = nullptr;
        startPos = e.position;
        startYaw = yaw; startPitch = pitch;

        auto tryHandle = [&] (float hx, float hy, const juce::String& idX, const juce::String& idY)
        {
            if (project (hx, hy, 0.5f).getDistanceFrom (e.position) < 12.0f)
            {
                dragParamX = proc.apvts.getParameter (idX);
                dragParamY = proc.apvts.getParameter (idY);
                return true;
            }
            return false;
        };

        for (int i = 0; i < kNumPlayheads && dragParamX == nullptr; ++i)
            if (rawParam (phId (i, "level")) > 0.001f)
                tryHandle (rawParam (phId (i, "x")), rawParam (phId (i, "y")), phId (i, "x"), phId (i, "y"));

        if (dragParamX == nullptr)
            tryHandle (rawParam ("attractX"), rawParam ("attractY"), "attractX", "attractY");

        if (dragParamX != nullptr)
        {
            startX = dragParamX->getValue();
            startY = dragParamY->getValue();
            dragParamX->beginChangeGesture();
            dragParamY->beginChangeGesture();
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        const auto d = e.position - startPos;
        if (dragParamX != nullptr)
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

    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragParamX != nullptr)
        {
            dragParamX->endChangeGesture();
            dragParamY->endChangeGesture();
        }
        dragParamX = dragParamY = nullptr;
    }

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

    juce::Path circlePath (float cx, float cy, float r) const
    {
        juce::Path p;
        for (int k = 0; k <= 40; ++k)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) k / 40.0f;
            const auto s = project (cx + r * std::cos (a), cy + r * std::sin (a), 0.5f);
            if (k == 0) p.startNewSubPath (s); else p.lineTo (s);
        }
        return p;
    }

    void drawBox (juce::Graphics& g) const
    {
        g.setColour (col::line.withAlpha (0.6f));
        for (int e = 0; e < 12; ++e)
        {
            // 12 cube edges: vary one axis, the other two fixed at 0/1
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
    float yaw = 0.35f, pitch = 0.25f, autoT = 0.0f;
    float startYaw = 0, startPitch = 0, startX = 0, startY = 0;
    juce::Point<float> startPos;
    juce::RangedAudioParameter* dragParamX = nullptr;
    juce::RangedAudioParameter* dragParamY = nullptr;
};

//==============================================================================
class WaveStrip : public juce::Component, private juce::Timer
{
public:
    explicit WaveStrip (BreakCloudProcessor& p) : proc (p) { startTimerHz (30); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg);
        const auto w = (float) getWidth(), h = (float) getHeight();
        g.setColour (col::line);
        g.fillRect (0.0f, 0.0f, w, 1.0f);

        const auto& pk = proc.peaks;
        if (! pk.empty())
        {
            g.setColour (col::dim);
            for (size_t i = 0; i < pk.size(); ++i)
            {
                const float x = w * (float) i / (float) pk.size();
                const float a = pk[i] * (h * 0.42f);
                g.fillRect (x, h * 0.5f - a, 1.0f, a * 2.0f);
            }
            g.setColour (col::text.withAlpha (0.5f));
            for (auto o : proc.onsetsNorm)
                g.fillRect (o * w, h - 6.0f, 1.0f, 6.0f);
        }

        for (int i = 0; i < kNumPlayheads; ++i)
        {
            const float pos = proc.vis.heads[(size_t) i].load();
            if (pos < 0.0f) continue;
            g.setColour (col::head (i));
            g.fillRect (pos * w, 2.0f, 1.5f, h - 4.0f);
        }
    }

private:
    void timerCallback() override { repaint(); }
    BreakCloudProcessor& proc;
};
} // namespace bc::ui
