#pragma once
// Right-hand panel: a scrollable accordion of collapsible sections.
// Each section has a header (open/close, title, live status, reset) and a body.

#include "Controls.h"

namespace bc::ui
{
//==============================================================================
/** Grid of controls for one parameter group: choices first, then knobs. */
class ParamGrid : public juce::Component
{
public:
    ParamGrid (BreakCloudProcessor& p, ModRegistry& reg, const juce::String& group)
    {
        for (auto* param : p.getParameters())
        {
            auto* r = dynamic_cast<juce::RangedAudioParameter*> (param);
            if (r == nullptr || paramMeta (r->getParameterID()).group != group) continue;

            const auto id = r->getParameterID();
            const auto title = shortName (r->getName (40), group);
            if (dynamic_cast<juce::AudioParameterFloat*> (r) != nullptr)
                knobs.push_back (std::make_unique<ModKnob> (p, reg, id, title));
            else
                choices.push_back (std::make_unique<ParamChoice> (p, id, title));
        }
        for (auto& c : choices) addAndMakeVisible (*c);
        for (auto& k : knobs)   addAndMakeVisible (*k);
    }

    int heightFor (int width) const
    {
        const int cols = juce::jmax (1, width / kCellW);
        const int choiceRows = ((int) choices.size() + 1) / 2;
        const int knobRows = ((int) knobs.size() + cols - 1) / cols;
        return 6 + choiceRows * 26 + knobRows * kCellH + 4;
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (6, 3);
        const int half = b.getWidth() / 2;
        for (size_t i = 0; i < choices.size(); i += 2)
        {
            auto row = b.removeFromTop (26);
            choices[i]->setBounds (row.removeFromLeft (half).reduced (2, 1));
            if (i + 1 < choices.size()) choices[i + 1]->setBounds (row.reduced (2, 1));
        }
        const int cols = juce::jmax (1, b.getWidth() / kCellW);
        const int cw = b.getWidth() / cols;
        for (size_t i = 0; i < knobs.size(); ++i)
        {
            const int c = (int) i % cols, r = (int) i / cols;
            knobs[i]->setBounds (b.getX() + c * cw, b.getY() + r * kCellH, cw, kCellH);
        }
    }

private:
    static constexpr int kCellW = 78, kCellH = 66;

    static juce::String shortName (juce::String n, const juce::String& group)
    {
        const bool numbered = group.isNotEmpty() && juce::CharacterFunctions::isDigit (group.getLastCharacter());
        if (numbered && group.startsWith ("ph"))  n = n.fromFirstOccurrenceOf (" ", false, false);          // "PH1 Catch" -> "Catch"
        if (numbered && group.startsWith ("lfo")) n = n.fromFirstOccurrenceOf (" ", false, false)
                                                       .fromFirstOccurrenceOf (" ", false, false);         // "LFO 1 Rate" -> "Rate"
        return n.toUpperCase();
    }

    std::vector<std::unique_ptr<ParamChoice>> choices;
    std::vector<std::unique_ptr<ModKnob>> knobs;
};

//==============================================================================
/** The sample pool: 8 slots, each with a name, a beat count and a remove button.
    Drop files on a row to replace that slot. */
class SamplesPanel : public juce::Component
{
public:
    SamplesPanel (BreakCloudProcessor& p, ModRegistry& modRegistry) : proc (p), reg (modRegistry)
    {
        for (int i = 0; i < kNumSamples; ++i)
        {
            auto r = std::make_unique<Row> (*this, i);
            addAndMakeVisible (*r);
            rows.push_back (std::move (r));
        }
        addButton.setButtonText ("+ ADD SAMPLES");
        addButton.onClick = [this] { openChooser(); };
        tagHelp (addButton, "Add samples",
                 "Load one or more files into the free slots. All samples share one cloud. "
                 "Use a playhead's Source to play only one sample.");
        addAndMakeVisible (addButton);
        refresh();
    }

    // A loaded sample has 4 lines: name, points, M S, beats / Pre, Post, effect switches / Start, End / Pitch, mode.
    // An empty slot has 1 line.
    static constexpr int kRowH = 92, kEmptyRowH = 26;
    int rowHeight (int slot) const { return proc.slotInfo[(size_t) slot].used() ? kRowH : kEmptyRowH; }
    int heightFor (int) const
    {
        int h = 40;
        for (int s = 0; s < kNumSamples; ++s) h += rowHeight (s);
        return h;
    }

    void refresh()
    {
        for (auto& r : rows) r->refresh();
        resized();
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (6, 4);
        for (int s = 0; s < kNumSamples; ++s) rows[(size_t) s]->setBounds (b.removeFromTop (rowHeight (s)));
        b.removeFromTop (4);
        addButton.setBounds (b.removeFromTop (26).removeFromLeft (140));
    }

private:
    class Row : public juce::Component, public juce::FileDragAndDropTarget
    {
    public:
        Row (SamplesPanel& o, int s) : owner (o), slot (s),
              mute (o.proc, "smp" + juce::String (s + 1) + "_mute", "M", juce::Colour (0xffd04a3a)),
              solo (o.proc, "smp" + juce::String (s + 1) + "_solo", "S", col::mod),
              pre  (o.proc, o.reg, smpId (s, "pre"),  "PRE"),
              post (o.proc, o.reg, smpId (s, "post"), "POST"),
              start (o.proc, o.reg, smpId (s, "start"), "START", pctText, 40, 52),
              end (o.proc, o.reg, smpId (s, "end"), "END", pctText, 34, 52),
              pitch (o.proc, o.reg, smpId (s, "pitch"), "PITCH", stText, 40, 52)
        {
            tagHelp (start, "Trim start",
                     "Where the playable part of this sample starts, in % of the file. The file does not change. "
                     "You can also drag the left edge in the sample view.");
            tagHelp (end, "Trim end",
                     "Where the playable part of this sample ends, in % of the file. You can also drag the right edge in the sample view.");
            tagHelp (pitch, "Pitch",
                     "Playback pitch in semitones. VARISPEED: the length changes too, -12 st = twice as long. "
                     "KEEP LENGTH: the sample keeps its length, only the grains change pitch.");
            addAndMakeVisible (start);
            addAndMakeVisible (end);
            addAndMakeVisible (pitch);
            mode.addItemList ({ "VARISPEED", "KEEP LENGTH" }, 1);
            modeA = std::make_unique<APVTS::ComboBoxAttachment> (o.proc.apvts, smpId (s, "pitchMode"), mode);
            tagHelp (mode, "Pitch mode",
                     "VARISPEED: pitch changes the speed, so the sample gets shorter or longer (like tape). "
                     "KEEP LENGTH: the sample keeps its length in beats, the grains change pitch.");
            addAndMakeVisible (mode);
            tagHelp (pre, "Pre level",
                     "Volume of this sample before the effects. It also sets how hard the sample drives "
                     "Drive / crush and the reverb. -36 dB = off.");
            tagHelp (post, "Post level",
                     "Volume of this sample after its effects, tails included. Use it to balance samples "
                     "without changing how the effects sound. -36 dB = off.");
            addAndMakeVisible (pre);
            addAndMakeVisible (post);
            for (int b = 0; b < kNumFxBlocks; ++b)
            {
                const juce::String what (fxBlockName (b));
                auto c = std::make_unique<ToggleChip> (o.proc, fxSwitchId ("smp" + juce::String (s + 1), b),
                                                       juce::String (fxBlockLetter (b)), col::white);
                tagHelp (*c, "Sample " + juce::String (s + 1) + " - " + what,
                         "Lit = this sample goes through " + what + ". Dark = it skips it. "
                         "The other effects and the chain order do not change.");
                addAndMakeVisible (*c);
                fx.push_back (std::move (c));
            }
            name.setFont (mono (11.0f));
            name.setInterceptsMouseClicks (false, false);
            addAndMakeVisible (name);

            pts.setFont (mono (9.5f));
            pts.setColour (juce::Label::textColourId, col::dim);
            pts.setJustificationType (juce::Justification::centredRight);
            tagHelp (pts, "Points",
                     "How many points this sample has in the cloud, and the time between their grain starts. "
                     "Each point is one place in the sample that a probe can catch and play.");
            addAndMakeVisible (pts);
            addAndMakeVisible (mute);
            addAndMakeVisible (solo);

            beats.setSliderStyle (juce::Slider::IncDecButtons);
            beats.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 30, 20);
            beats.setRange (1, 64, 1);
            beats.onValueChange = [this] { owner.proc.setSlotBeats (slot, (int) beats.getValue()); };
            tagHelp (beats, "Beats",
                     "How many beats this sample lasts. breakCloud uses it to play the sample in time. "
                     "It is set from the length when you load; change it if the tempo is wrong.");
            addAndMakeVisible (beats);

            remove.setButtonText ("x");
            remove.onClick = [this] { owner.proc.clearSlot (slot); owner.refresh(); };
            tagHelp (remove, "Remove sample", "Removes this sample from the pool.");
            addAndMakeVisible (remove);

            tagHelp (*this, "Sample " + juce::String (slot + 1),
                     "Drop a file here to put it in this slot. Points from this sample have this colour in the cloud.");
        }

        void refresh()
        {
            const auto& info = owner.proc.slotInfo[(size_t) slot];
            if (info.missing)
            {
                name.setText ("missing: " + info.name + " - drop the file here", juce::dontSendNotification);
                name.setColour (juce::Label::textColourId, juce::Colour (0xffd04a3a));
                name.setTooltip (info.file.getFullPathName());
            }
            else
            {
                name.setText (info.used() ? info.name : juce::String ("empty - drop a file"), juce::dontSendNotification);
                name.setColour (juce::Label::textColourId, info.used() ? col::text : col::dim);
            }
            beats.setVisible (info.used());
            remove.setVisible (info.used() || info.missing);
            mute.setVisible (info.used());
            solo.setVisible (info.used());
            pts.setVisible (info.used());
            pre.setVisible (info.used());
            post.setVisible (info.used());
            for (juce::Component* c : { (juce::Component*) &start, (juce::Component*) &end, (juce::Component*) &pitch, (juce::Component*) &mode })
                c->setVisible (info.used());
            for (auto& c : fx) c->setVisible (info.used());
            pts.setText (juce::String (info.cloudPoints) + " pts  " + juce::String (info.msPerPoint, 1) + " ms",
                         juce::dontSendNotification);
            beats.setValue (owner.proc.slotBeats[(size_t) slot].load(), juce::dontSendNotification);
        }

        void paint (juce::Graphics& g) override
        {
            const bool heard = owner.proc.vis.slotAudible[(size_t) slot].load() != 0;
            g.setColour (col::sample (slot).withAlpha (owner.proc.slotInfo[(size_t) slot].used() ? (heard ? 1.0f : 0.3f) : 0.25f));
            g.fillRect (2, 13 - 4, 8, 8);
            g.setColour (col::dim);
            g.setFont (mono (10.0f));
            g.drawText ("S" + juce::String (slot + 1), 14, 0, 22, 26, juce::Justification::centredLeft);
            g.setColour (col::line);
            g.fillRect (0, getHeight() - 1, getWidth(), 1);
            if (dragOver)
            {
                g.setColour (col::white.withAlpha (0.4f));
                g.drawRect (getLocalBounds(), 1);
            }
        }

        void resized() override
        {
            auto all = getLocalBounds();
            auto b = all.removeFromTop (26);
            auto line2 = all.removeFromTop (22);
            // Lines 3 and 4 use the same columns as line 2 (left half | right half | switch column)
            auto line3 = all.removeFromTop (22);
            auto line4 = all.removeFromTop (20).withTrimmedBottom (2);
            for (auto* ln : { &line3, &line4 })
            {
                ln->removeFromLeft (38);
                ln->removeFromRight (18 * kNumFxBlocks + 6);
            }
            {
                const int half = line3.getWidth() / 2;
                start.setBounds (line3.removeFromLeft (half - 4));
                line3.removeFromLeft (8);
                end.setBounds (line3);
            }
            {
                const int half = line4.getWidth() / 2;
                pitch.setBounds (line4.removeFromLeft (half - 4));
                line4.removeFromLeft (8);
                mode.setBounds (line4.withWidth (juce::jmin (line4.getWidth(), 120)).reduced (0, 1));
            }
            line2.removeFromLeft (38);
            for (int i = kNumFxBlocks - 1; i >= 0; --i)
            {
                fx[(size_t) i]->setBounds (line2.removeFromRight (18).reduced (1, 2));
            }
            line2.removeFromRight (6);
            const int half = line2.getWidth() / 2;
            pre.setBounds (line2.removeFromLeft (half - 4));
            line2.removeFromLeft (8);
            post.setBounds (line2);
            b.removeFromLeft (38);
            remove.setBounds (b.removeFromRight (22).reduced (0, 3));
            b.removeFromRight (4);
            beats.setBounds (b.removeFromRight (90).reduced (0, 2));
            b.removeFromRight (4);
            solo.setBounds (b.removeFromRight (20).reduced (0, 3));
            b.removeFromRight (2);
            mute.setBounds (b.removeFromRight (20).reduced (0, 3));
            b.removeFromRight (4);
            pts.setBounds (b.removeFromRight (100));
            name.setBounds (b);
        }

        bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
        void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
        void fileDragExit (const juce::StringArray&) override { dragOver = false; repaint(); }
        void filesDropped (const juce::StringArray& files, int, int) override
        {
            dragOver = false;
            if (! files.isEmpty())
                owner.proc.setSlotFile (slot, juce::File (files[0]), true);
            owner.refresh();
        }

    private:
        SamplesPanel& owner;
        int slot;
        juce::Label name, pts;
        juce::Slider beats;
        juce::TextButton remove;
        ToggleChip mute, solo;
        static juce::String pctText (double v) { return juce::String (v, 1) + "%"; }
        static juce::String stText (double v)  { return (v > 0.0 ? "+" : "") + juce::String (v, 1) + " st"; }
        LevelSlider pre, post, start, end, pitch;
        juce::ComboBox mode;
        std::unique_ptr<APVTS::ComboBoxAttachment> modeA;
        std::vector<std::unique_ptr<ToggleChip>> fx;
        bool dragOver = false;
    };

    void openChooser()
    {
        chooser = std::make_unique<juce::FileChooser> ("Add samples", juce::File(), "*.wav;*.aif;*.aiff;*.flac");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::canSelectMultipleItems,
                              [this] (const juce::FileChooser& fc)
                              {
                                  proc.addSamples (fc.getResults());
                                  refresh();
                              });
    }

    BreakCloudProcessor& proc;
    ModRegistry& reg;
    std::vector<std::unique_ptr<Row>> rows;
    juce::TextButton addButton;
    std::unique_ptr<juce::FileChooser> chooser;
};

//==============================================================================
/** 16 slots of  source -> destination  with a bipolar amount and a live source meter. */
class MatrixPanel : public juce::Component
{
public:
    MatrixPanel (BreakCloudProcessor& p, ModRegistry& reg) : proc (p)
    {
        const auto srcNames = sourceNames();
        juce::StringArray dstNames { "-" };
        for (auto& f : floatSpecsCached()) dstNames.add (f.name);

        for (int i = 0; i < kNumSlots; ++i)
        {
            auto r = std::make_unique<Row>();
            r->num.setText (juce::String (i + 1).paddedLeft ('0', 2), juce::dontSendNotification);
            r->num.setColour (juce::Label::textColourId, col::dim);
            r->num.setFont (mono (10.0f));
            r->src.addItemList (srcNames, 1);
            r->dst.addItemList (dstNames, 1);
            r->amt.setSliderStyle (juce::Slider::LinearHorizontal);
            r->amt.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            r->amt.setDoubleClickReturnValue (true, 0.0);
            r->amt.setPopupDisplayEnabled (true, true, nullptr);

            for (juce::Component* c : { (juce::Component*) &r->num, (juce::Component*) &r->src,
                                        (juce::Component*) &r->dst, (juce::Component*) &r->amt })
                addAndMakeVisible (c);

            r->srcA = std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, slotId (i, "src"), r->src);
            r->dstA = std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, slotId (i, "dst"), r->dst);
            r->amtA = std::make_unique<APVTS::SliderAttachment>   (proc.apvts, slotId (i, "amt"), r->amt);
            r->amt.param = proc.apvts.getParameter (slotId (i, "amt"));
            tagParam (r->src, slotId (i, "src"));
            tagParam (r->dst, slotId (i, "dst"));
            tagParam (r->amt, slotId (i, "amt"));
            rows.push_back (std::move (r));
        }
        juce::ignoreUnused (reg);
    }

    // 32 slots. The panel shows the slots in use and 2 empty ones (at least 8), so the list grows as you fill it.
    static constexpr int kMinRows = 8, kSpareRows = 2;

    bool slotEmpty (int i) const
    {
        return proc.apvts.getRawParameterValue (slotId (i, "src"))->load() < 0.5f
            && proc.apvts.getRawParameterValue (slotId (i, "dst"))->load() < 0.5f
            && std::abs (proc.apvts.getRawParameterValue (slotId (i, "amt"))->load()) < 1.0e-4f;
    }

    int visibleRows() const
    {
        int last = -1;
        for (int i = 0; i < kNumSlots; ++i) if (! slotEmpty (i)) last = i;
        return juce::jlimit (kMinRows, kNumSlots, last + 1 + kSpareRows);
    }

    int heightFor (int) const { return 20 + visibleRows() * 24 + 6; }

    int activeSlots() const
    {
        int n = 0;
        for (auto& r : rows) if (r->src.getSelectedId() > 1 && r->dst.getSelectedId() > 1) ++n;
        return n;
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (6, 2);
        b.removeFromTop (18);
        const int shown = visibleRows();
        for (int i = 0; i < (int) rows.size(); ++i)
        {
            auto& r = rows[(size_t) i];
            for (juce::Component* c : { (juce::Component*) &r->num, (juce::Component*) &r->src,
                                        (juce::Component*) &r->dst, (juce::Component*) &r->amt })
                c->setVisible (i < shown);
            auto row = b.removeFromTop (24).reduced (0, 2);
            r->num.setBounds (row.removeFromLeft (22));
            r->src.setBounds (row.removeFromLeft (104));
            row.removeFromLeft (12);
            r->dst.setBounds (row.removeFromLeft (140));
            row.removeFromLeft (6);
            r->meter = row.removeFromRight (28);
            r->amt.setBounds (row);
        }
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (col::dim);
        g.setFont (mono (9.5f));
        auto head = getLocalBounds().reduced (6, 2).removeFromTop (16);
        g.drawText ("    SOURCE            DEST                 AMOUNT", head, juce::Justification::left);

        for (auto& r : rows)
        {
            if (! r->src.isVisible()) continue;
            const auto a = r->src.getBounds(), d = r->dst.getBounds();
            g.setColour (col::dim);
            g.drawText (">", a.getRight(), a.getY(), d.getX() - a.getRight(), a.getHeight(), juce::Justification::centred);

            const int s = r->src.getSelectedId() - 1;
            const float v = (s > 0 && s < NumSources) ? proc.vis.sources[(size_t) s].load() : 0.0f;
            auto m = r->meter.reduced (4, 7).toFloat();
            g.setColour (col::line);
            g.fillRect (m);
            g.setColour (col::mod);
            const float mid = m.getCentreX(), hw = m.getWidth() * 0.5f;
            if (isBipolarSource (s)) g.fillRect (juce::jmin (mid, mid + v * hw), m.getY(), std::abs (v * hw), m.getHeight());
            else                     g.fillRect (m.getX(), m.getY(), juce::jlimit (0.0f, 1.0f, v) * m.getWidth(), m.getHeight());
        }
    }

private:
    struct Row
    {
        juce::Label num;
        juce::ComboBox src, dst;
        ModSlider amt;
        juce::Rectangle<int> meter;
        std::unique_ptr<APVTS::ComboBoxAttachment> srcA, dstA;
        std::unique_ptr<APVTS::SliderAttachment> amtA;
    };

    BreakCloudProcessor& proc;
    std::vector<std::unique_ptr<Row>> rows;
};

//==============================================================================
/** FX Algo knob and a live diagram of the routing in use. */
class ChainPanel : public juce::Component
{
public:
    ChainPanel (BreakCloudProcessor& p, ModRegistry& reg) : proc (p), knob (p, reg, "fxAlgo", "ALGO")
    {
        addAndMakeVisible (knob);
        tagHelp (*this, "Effect chain",
                 "F = Filter, D = Drive / crush, T = Tunnel, Y = Delay, R = Reverb. Rows are parallel lanes that are mixed at the end; "
                 "an empty row is the dry signal. Bright boxes are effects that are on. Right-click the ALGO knob to type 1-8.");
    }

    int heightFor (int) const { return 150; }

    void resized() override { knob.setBounds (6, 10, 76, 66); }

    void paint (juce::Graphics& g) override
    {
        const int algo = juce::jlimit (0, kNumFxAlgos - 1, proc.vis.fxAlgo.load());
        const auto& lanes = FxChain::algos()[(size_t) algo].lanes;

        auto area = getLocalBounds().reduced (8, 6).withTrimmedLeft (86);
        g.setColour (col::white);
        g.setFont (mono (11.0f, true));
        g.drawText ("ALGO " + fxAlgoNames()[algo], area.removeFromTop (16), juce::Justification::centredLeft);
        area.removeFromTop (4);

        static const char* names[] = { "FILTER", "DRIVE", "TUNNEL", "DELAY", "VERB" };
        const int laneH = juce::jmin (22, area.getHeight() / juce::jmax (1, (int) lanes.size()));
        const int inX = area.getX(), outX = area.getRight();
        const int busTop = area.getY() + laneH / 2, busBot = area.getY() + laneH * ((int) lanes.size() - 1) + laneH / 2;

        g.setColour (col::dim);
        g.fillRect (inX, busTop, 1, busBot - busTop + 1);
        g.fillRect (outX - 1, busTop, 1, busBot - busTop + 1);
        g.setFont (mono (9.0f));

        for (size_t l = 0; l < lanes.size(); ++l)
        {
            const int y = area.getY() + (int) l * laneH;
            const int cy = y + laneH / 2;
            g.setColour (col::line);
            g.fillRect (inX, cy, outX - inX, 1);

            if (lanes[l].empty())
            {
                g.setColour (col::dim);
                g.drawText ("dry", inX + 8, y, 40, laneH, juce::Justification::centredLeft);
                continue;
            }
            const int boxW = 52, gap = 8;
            int x = inX + 8;
            for (int b : lanes[l])
            {
                const auto box = juce::Rectangle<int> (x, y + 3, boxW, laneH - 6);
                const bool on = blockOn (b);
                g.setColour (on ? col::mod.withAlpha (0.25f) : col::bg);
                g.fillRect (box);
                g.setColour (on ? col::mod : col::dim);
                g.drawRect (box, 1);
                g.drawText (names[b], box, juce::Justification::centred);
                x += boxW + gap;
            }
        }
    }

private:
    float raw (const char* id) const { auto* v = proc.apvts.getRawParameterValue (id); return v != nullptr ? v->load() : 0.0f; }

    bool blockOn (int b) const
    {
        switch (b)
        {
            case FxChain::BlockF: return raw ("filterType") > 0.5f && raw ("filterMix") > 0.0f;
            case FxChain::BlockD: return raw ("drive") > 0.001f || raw ("crushBits") < 15.9f || raw ("crushRate") > 0.001f;
            case FxChain::BlockT: return raw ("tunnel") > 0.0001f;
            case FxChain::BlockY: return raw ("delayMix") > 0.0001f;
            case FxChain::BlockR: return raw ("reverbMix") > 0.0001f;
            default: return false;
        }
    }

    BreakCloudProcessor& proc;
    ModKnob knob;
};

//==============================================================================
/** One collapsible section. */
class Section : public juce::Component
{
public:
    enum class Kind { Params, Samples, Matrix, Chain };

    Section (BreakCloudProcessor& p, ModRegistry& reg, const juce::String& k, const juce::String& t,
             Kind kind, juce::Colour chipColour, std::function<void()> onLayout)
        : proc (p), key (k), title (t), chip (chipColour), relayout (std::move (onLayout))
    {
        if (kind == Kind::Params)  { grid = std::make_unique<ParamGrid> (p, reg, key); body = grid.get(); }
        if (kind == Kind::Samples) { samples = std::make_unique<SamplesPanel> (p, reg); body = samples.get(); }
        if (kind == Kind::Matrix)  { matrix = std::make_unique<MatrixPanel> (p, reg); body = matrix.get(); }
        if (kind == Kind::Chain)   { chain = std::make_unique<ChainPanel> (p, reg); body = chain.get(); }
        addChildComponent (body);

        if (isPlayheadKey (key))
        {
            const int i = key.getTrailingIntValue() - 1;
            muteChip = std::make_unique<ToggleChip> (p, phId (i, "mute"), "M", juce::Colour (0xffd04a3a));
            soloChip = std::make_unique<ToggleChip> (p, phId (i, "solo"), "S", col::mod);
            addAndMakeVisible (*muteChip);
            addAndMakeVisible (*soloChip);
            for (int b = 0; b < kNumFxBlocks; ++b)
            {
                const juce::String what (fxBlockName (b));
                auto c = std::make_unique<ToggleChip> (p, fxSwitchId ("ph" + juce::String (i + 1), b),
                                                       juce::String (fxBlockLetter (b)), col::white);
                tagHelp (*c, "Playhead " + juce::String (i + 1) + " - " + what,
                         "Lit = grains from this playhead go through " + what + ". Dark = they skip it. "
                         "A grain skips a block when its sample or its playhead skips it.");
                addAndMakeVisible (*c);
                fxChips.push_back (std::move (c));
            }
        }

        if (kind != Kind::Samples)
        {
            reset.setButtonText ("reset");
            reset.onClick = [this] { proc.resetGroup (key); };
            tagHelp (reset, "Reset " + title, "Sets every control in this section back to its default value.");
            addAndMakeVisible (reset);
        }
        tagHelp (*this, title, "Click the header to open or close this section.");
    }

    const juce::String& getKey() const { return key; }
    bool isOpen() const { return open; }
    void setOpen (bool o) { open = o; body->setVisible (o); }

    int heightFor (int width) const
    {
        int h = kHeader;
        if (open)
        {
            if (grid)    h += grid->heightFor (width);
            if (samples) h += samples->heightFor (width);
            if (matrix)  h += matrix->heightFor (width);
            if (chain)   h += chain->heightFor (width);
        }
        return h;
    }

    void refresh() { if (samples) samples->refresh(); repaint(); }

    void paint (juce::Graphics& g) override
    {
        auto h = getLocalBounds().removeFromTop (kHeader);
        g.setColour (col::header);
        g.fillRect (h);
        g.setColour (col::line);
        g.fillRect (h.removeFromBottom (1));

        g.setColour (col::dim);
        g.setFont (mono (10.0f));
        g.drawText (open ? "v" : ">", 8, 0, 12, kHeader, juce::Justification::centredLeft);

        if (! chip.isTransparent())
        {
            g.setColour (chip);
            g.fillRect (22, kHeader / 2 - 4, 8, 8);
        }

        g.setColour (open ? col::white : col::text);
        g.setFont (mono (11.0f, true));
        g.drawText (title.toUpperCase(), 36, 0, 200, kHeader, juce::Justification::centredLeft);

        // Live status on the right of the header
        g.setFont (mono (10.0f));
        g.setColour (col::dim);
        const auto statusArea = juce::Rectangle<int> (getWidth() - 220, 0, 150, kHeader);
        if (key.startsWith ("lfo"))
        {
            const int l = key.getTrailingIntValue() - 1;
            const float v = proc.vis.sources[(size_t) (SrcLfo1 + l)].load();
            auto m = statusArea.withSizeKeepingCentre (80, 4).toFloat().translated (60, 0);
            g.setColour (col::line); g.fillRect (m);
            g.setColour (col::mod);
            g.fillRect (juce::jmin (m.getCentreX(), m.getCentreX() + v * m.getWidth() * 0.5f), m.getY(),
                        std::abs (v * m.getWidth() * 0.5f), m.getHeight());
        }
        else if (isPlayheadKey (key))
        {
            const int i = key.getTrailingIntValue() - 1;
            const float level = proc.vis.probes[(size_t) (i * VisualState::probeFields + 3)].load();
            const int caught = (int) proc.vis.probes[(size_t) (i * VisualState::probeFields + 5)].load();
            const bool heard = proc.vis.headAudible[(size_t) i].load() != 0;
            g.drawText (level < 0.001f ? juce::String ("off") : (! heard ? juce::String ("silent") : "holds " + juce::String (caught)),
                        statusArea.withTrimmedRight (50), juce::Justification::centredRight);
        }
        else if (key == "samples")
        {
            g.drawText (juce::String (proc.numUsedSlots()) + " / " + juce::String (kNumSamples),
                        statusArea, juce::Justification::centredRight);
        }
        else if (key == "matrix" && matrix != nullptr)
        {
            g.drawText (juce::String (matrix->activeSlots()) + " active", statusArea, juce::Justification::centredRight);
        }
    }

    void resized() override
    {
        reset.setBounds (getWidth() - 58, 4, 50, kHeader - 8);
        if (muteChip)
        {
            soloChip->setBounds (getWidth() - 84, 4, 22, kHeader - 8);
            muteChip->setBounds (getWidth() - 108, 4, 22, kHeader - 8);
            for (int b = 0; b < (int) fxChips.size(); ++b)
                fxChips[(size_t) b]->setBounds (140 + b * 18, 5, 16, kHeader - 10);
        }
        body->setBounds (0, kHeader, getWidth(), getHeight() - kHeader);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.getMouseDownY() < kHeader && e.mouseWasClicked())
        {
            setOpen (! open);
            if (relayout) relayout();
        }
    }

    static constexpr int kHeader = 26;

private:
    static bool isPlayheadKey (const juce::String& k)
    {
        return k.length() == 3 && k.startsWith ("ph") && juce::CharacterFunctions::isDigit (k[2]);
    }

    BreakCloudProcessor& proc;
    juce::String key, title;
    juce::Colour chip;
    std::function<void()> relayout;
    bool open = false;

    juce::Component* body = nullptr;
    std::unique_ptr<ParamGrid> grid;
    std::unique_ptr<SamplesPanel> samples;
    std::unique_ptr<MatrixPanel> matrix;
    std::unique_ptr<ChainPanel> chain;
    std::unique_ptr<ToggleChip> muteChip, soloChip;
    std::vector<std::unique_ptr<ToggleChip>> fxChips;   // playheads: F D T Y R switches in the header
    juce::TextButton reset;
};

//==============================================================================
/** All sections in a scrollable column, plus open-all / close-all. Open state is saved in the plugin state. */
class Accordion : public juce::Component, private juce::Timer
{
public:
    Accordion (BreakCloudProcessor& p, ModRegistry& reg) : proc (p)
    {
        auto add = [&] (const juce::String& key, const juce::String& title, Section::Kind kind,
                        juce::Colour chip = juce::Colours::transparentBlack)
        {
            sections.push_back (std::make_unique<Section> (p, reg, key, title, kind, chip, [this] { layout(); saveOpenState(); }));
            content.addAndMakeVisible (*sections.back());
        };

        add ("samples", "Samples", Section::Kind::Samples);
        add ("global", "Global", Section::Kind::Params);
        add ("physics", "Physics", Section::Kind::Params);
        add ("warp", "Cloud > sound", Section::Kind::Params);
        add ("chain", "FX chain", Section::Kind::Chain);
        add ("filter", "Filter", Section::Kind::Params);
        add ("drive", "Drive / crush", Section::Kind::Params);
        add ("fx", "Stutter / tape / tunnel", Section::Kind::Params);
        add ("delay", "Delay", Section::Kind::Params);
        add ("reverb", "Reverb", Section::Kind::Params);
        for (int i = 0; i < kNumPlayheads; ++i)
            add ("ph" + juce::String (i + 1), "Playhead " + juce::String (i + 1), Section::Kind::Params, col::head (i));
        for (int i = 0; i < kNumLfos; ++i)
            add ("lfo" + juce::String (i + 1), "LFO " + juce::String (i + 1), Section::Kind::Params, col::mod);
        add ("macros", "Macros", Section::Kind::Params);
        add ("matrix", "Mod matrix", Section::Kind::Matrix);

        loadOpenState();

        openAll.setButtonText ("open all");
        closeAll.setButtonText ("close all");
        openAll.onClick  = [this] { for (auto& s : sections) s->setOpen (true);  layout(); saveOpenState(); };
        closeAll.onClick = [this] { for (auto& s : sections) s->setOpen (false); layout(); saveOpenState(); };
        tagHelp (openAll, "Open all", "Opens every section.");
        tagHelp (closeAll, "Close all", "Closes every section. Click a header to open one.");
        addAndMakeVisible (openAll);
        addAndMakeVisible (closeAll);

        viewport.setViewedComponent (&content, false);
        viewport.setScrollBarsShown (true, false);
        viewport.setScrollBarThickness (8);
        addAndMakeVisible (viewport);
        startTimerHz (15);
    }

    void refreshSamples() { for (auto& s : sections) if (s->getKey() == "samples") s->refresh(); }

    void resized() override
    {
        auto b = getLocalBounds();
        auto top = b.removeFromTop (28).reduced (6, 4);
        closeAll.setBounds (top.removeFromRight (72));
        top.removeFromRight (4);
        openAll.setBounds (top.removeFromRight (72));
        viewport.setBounds (b);
        layout();
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (col::dim);
        g.setFont (mono (10.0f));
        g.drawText ("CONTROLS", 10, 0, 120, 28, juce::Justification::centredLeft);
    }

private:
    void layout()
    {
        const int w = viewport.getWidth() - viewport.getScrollBarThickness();
        int y = 0;
        for (auto& s : sections)
        {
            const int h = s->heightFor (w);
            s->setBounds (0, y, w, h);
            y += h;
        }
        content.setSize (w, y);
    }

    void timerCallback() override
    {
        // Headers show live status (LFO value, caught points, active slots)
        for (auto& s : sections) s->repaint (0, 0, s->getWidth(), Section::kHeader);

        // Some sections change height (sample rows, matrix rows as slots fill up): lay out again when one did
        const int w = viewport.getWidth() - viewport.getScrollBarThickness();
        for (auto& s : sections)
            if (s->heightFor (w) != s->getHeight()) { layout(); break; }
    }

    void saveOpenState()
    {
        juce::StringArray openKeys;
        for (auto& s : sections) if (s->isOpen()) openKeys.add (s->getKey());
        proc.apvts.state.setProperty ("uiOpen", openKeys.joinIntoString (","), nullptr);
    }

    void loadOpenState()
    {
        juce::StringArray openKeys;
        if (proc.apvts.state.hasProperty ("uiOpen"))
            openKeys.addTokens (proc.apvts.state.getProperty ("uiOpen").toString(), ",", {});
        else
            openKeys = { "samples", "global", "ph1" };
        for (auto& s : sections) s->setOpen (openKeys.contains (s->getKey()));
    }

    BreakCloudProcessor& proc;
    juce::Viewport viewport;
    juce::Component content;
    std::vector<std::unique_ptr<Section>> sections;
    juce::TextButton openAll, closeAll;
};
} // namespace bc::ui
