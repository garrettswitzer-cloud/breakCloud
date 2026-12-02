#include "PluginEditor.h"

using namespace bc;
using namespace bc::ui;

namespace
{
constexpr int kTop = 40, kInfo = 40, kPerf = 84, kRight = 470, kSplit = 7;
}

BreakCloudEditor::BreakCloudEditor (BreakCloudProcessor& p)
    : AudioProcessorEditor (&p), proc (p), registry (p), cloud (p), samples (p), accordion (p, registry), info (p, registry)
{
    setLookAndFeel (&lnf);

    addAndMakeVisible (cloud);
    addAndMakeVisible (samples);
    addAndMakeVisible (split);
    sampleShare = (float) (double) proc.apvts.state.getProperty ("sampleShare", 0.24);
    split.onDrag = [this] (int dy)
    {
        const int leftH = getHeight() - kTop - kInfo - kPerf;
        sampleShare = juce::jlimit (0.1f, 0.85f, sampleShare - (float) dy / (float) juce::jmax (1, leftH));
        proc.apvts.state.setProperty ("sampleShare", sampleShare, nullptr);
        resized();
    };

    cloudButton.setClickingTogglesState (true);
    cloudButton.setColour (juce::TextButton::buttonOnColourId, col::line);
    cloudButton.onClick = [this] { setCloudVisible (cloudButton.getToggleState()); };
    cloudButton.setColour (juce::TextButton::textColourOnId, col::white);
    cloudButton.setColour (juce::TextButton::textColourOffId, col::dim);
    tagHelp (cloudButton, "Cloud view",
             "Shows or hides the 3D cloud. Hidden, it uses no CPU for drawing, and the sample view gets the space. "
             "The cloud and physics still run and sound the same.");
    addAndMakeVisible (cloudButton);
    addAndMakeVisible (accordion);
    addAndMakeVisible (info);

    addButton.onClick = [this] { openFileChooser(); };
    tagHelp (addButton, "Add samples", "Load one or more audio files into the free sample slots. You can also drop files on the cloud.");
    addAndMakeVisible (addButton);

    initButton.onClick = [this]
    {
        const auto now = juce::Time::getMillisecondCounter();
        if (initArmedAt != 0 && now - initArmedAt < 3000)
        {
            proc.resetAll();
            initArmedAt = 0;
            initButton.setButtonText ("INIT");
        }
        else
        {
            initArmedAt = now;
            initButton.setButtonText ("SURE?");
        }
    };
    tagHelp (initButton, "Init all",
             "Resets every parameter, including the mod matrix, to its default. Click twice within 3 seconds. Samples stay loaded.");
    addAndMakeVisible (initButton);

    summary.setFont (mono (11.0f));
    tagHelp (summary, "Status",
             "Shows the loaded samples. After a drop or a load, it shows the result (or why a file could not load) for 8 seconds. "
             "Every load is also written to " + BreakCloudProcessor::logFile().getFullPathName());
    summary.setColour (juce::Label::textColourId, col::text);
    addAndMakeVisible (summary);

    quantizeBox = std::make_unique<ParamChoice> (p, "quantize", "QUANT");
    runModeBox  = std::make_unique<ParamChoice> (p, "runMode", "RUN");
    snapBox     = std::make_unique<ParamChoice> (p, "snap", "SNAP");
    addAndMakeVisible (*quantizeBox);
    addAndMakeVisible (*runModeBox);
    addAndMakeVisible (*snapBox);

    const std::pair<const char*, const char*> knobDefs[] = {
        { "amen", "AMEN" }, { "break", "BREAK" }, { "gravity", "GRAV" }, { "spring", "SPRING" },
        { "damping", "DAMP" }, { "attract", "ATTRACT" }, { "turbulence", "TURB" }, { "kick", "KICK" },
        { "spread", "SPREAD" }, { "warpPitch", "WARP" }, { "stutter", "STUTTER" }, { "tapestop", "TAPE" },
        { "tunnel", "TUNNEL" }, { "drive", "DRIVE" }, { "delayMix", "DELAY" }, { "reverbMix", "VERB" },
        { "gain", "GAIN" } };
    for (auto& [id, title] : knobDefs)
        perfKnobs.push_back (std::make_unique<ModKnob> (p, registry, id, title));
    for (int i = 0; i < kNumMacros; ++i)
        perfKnobs.push_back (std::make_unique<ModKnob> (p, registry, macroId (i), "M" + juce::String (i + 1)));
    for (auto& k : perfKnobs)
        addAndMakeVisible (*k);

    // Listen to every child for hover, so the info bar can follow the mouse
    addMouseListener (this, true);

    const bool cloudOn = (bool) proc.apvts.state.getProperty ("cloudVisible", true);
    cloudButton.setToggleState (cloudOn, juce::dontSendNotification);
    cloudButton.setButtonText (cloudOn ? "CLOUD ON" : "CLOUD OFF");
    cloud.setVisible (cloudOn);
    split.setVisible (cloudOn);

    setSize (1280, 800);
    startTimerHz (30);
}

BreakCloudEditor::~BreakCloudEditor()
{
    removeMouseListener (this);
    setLookAndFeel (nullptr);
}

void BreakCloudEditor::paint (juce::Graphics& g)
{
    g.fillAll (col::bg);
    g.setColour (col::line);
    g.fillRect (0, kTop, getWidth(), 1);
    g.fillRect (getWidth() - kRight - 1, kTop, 1, getHeight() - kTop - kInfo - kPerf);
    g.fillRect (0, getHeight() - kPerf, getWidth(), 1);

    g.setColour (col::white);
    g.setFont (mono (15.0f));
    g.drawText ("breakCloud", 14, 0, 130, kTop, juce::Justification::centredLeft);
}

void BreakCloudEditor::resized()
{
    auto b = getLocalBounds();

    auto top = b.removeFromTop (kTop).reduced (8, 7);
    top.removeFromLeft (132);
    addButton.setBounds (top.removeFromLeft (64));
    top.removeFromLeft (6);
    cloudButton.setBounds (top.removeFromLeft (86));
    top.removeFromLeft (10);
    initButton.setBounds (top.removeFromRight (64));
    top.removeFromRight (12);
    snapBox->setBounds (top.removeFromRight (72));
    top.removeFromRight (8);
    runModeBox->setBounds (top.removeFromRight (150));
    top.removeFromRight (8);
    quantizeBox->setBounds (top.removeFromRight (120));
    top.removeFromRight (8);
    summary.setBounds (top);

    auto perf = b.removeFromBottom (kPerf).reduced (8, 6);
    const int kw = perf.getWidth() / (int) perfKnobs.size();
    for (auto& k : perfKnobs)
        k->setBounds (perf.removeFromLeft (kw));

    info.setBounds (b.removeFromBottom (kInfo));

    auto right = b.removeFromRight (kRight);
    accordion.setBounds (right);
    b.removeFromRight (1);

    if (cloud.isVisible())
    {
        const int sh = juce::jlimit (60, juce::jmax (60, b.getHeight() - 120), (int) (b.getHeight() * sampleShare));
        samples.setBounds (b.removeFromBottom (sh));
        split.setBounds (b.removeFromBottom (kSplit));
        cloud.setBounds (b);
    }
    else
    {
        samples.setBounds (b);
    }
}

void BreakCloudEditor::updateInfo (juce::Component* c)
{
    for (; c != nullptr && c != this; c = c->getParentComponent())
    {
        const auto& props = c->getProperties();
        if (props.contains ("paramId")) { info.showParam (props["paramId"].toString()); return; }
        if (props.contains ("help"))    { info.showHelp (props["helpTitle"].toString(), props["help"].toString()); return; }
    }
    info.clear();
}

void BreakCloudEditor::setCloudVisible (bool on)
{
    cloudButton.setButtonText (on ? "CLOUD ON" : "CLOUD OFF");
    proc.apvts.state.setProperty ("cloudVisible", on, nullptr);
    cloud.setVisible (on);
    split.setVisible (on);
    resized();
}

void BreakCloudEditor::updateSummary()
{
    // A load message (success or error) shows for 8 seconds, then the normal summary
    if (shownMessage != proc.loadMessageVersion)
    {
        shownMessage = proc.loadMessageVersion;
        messageAt = juce::Time::getMillisecondCounter();
    }
    if (messageAt != 0 && juce::Time::getMillisecondCounter() - messageAt < 8000 && proc.loadMessage.isNotEmpty())
    {
        summary.setText (proc.loadMessage, juce::dontSendNotification);
        summary.setColour (juce::Label::textColourId, proc.loadMessageIsError ? juce::Colour (0xffff6a50) : col::mod);
        summary.setTooltip ("Log: " + BreakCloudProcessor::logFile().getFullPathName());
        return;
    }
    summary.setColour (juce::Label::textColourId, col::text);

    int used = 0, points = proc.vis.numPoints.load();
    juce::StringArray names;
    for (auto& s : proc.slotInfo)
        if (s.used()) { ++used; names.add (s.name); }

    if (used == 0)
        summary.setText ("no samples - drop breaks on the cloud", juce::dontSendNotification);
    else if (used == 1)
        summary.setText (names[0] + "   " + juce::String (points) + " points", juce::dontSendNotification);
    else
        summary.setText (juce::String (used) + " samples   " + juce::String (points) + " points", juce::dontSendNotification);
}

void BreakCloudEditor::timerCallback()
{
    registry.update();

    if (shownVersion != proc.sampleVersion)
    {
        shownVersion = proc.sampleVersion;
        accordion.refreshSamples();
    }
    updateSummary();

    if (initArmedAt != 0 && juce::Time::getMillisecondCounter() - initArmedAt > 3000)
    {
        initArmedAt = 0;
        initButton.setButtonText ("INIT");
    }
}

void BreakCloudEditor::openFileChooser()
{
    chooser = std::make_unique<juce::FileChooser> ("Add samples", juce::File(), "*.wav;*.aif;*.aiff;*.aifc;*.flac;*.mp3;*.ogg");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::canSelectMultipleItems,
                          [this] (const juce::FileChooser& fc) { proc.addSamples (fc.getResults()); });
}

bool BreakCloudEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    // Accept every file and folder: the loader decides, and reports why a file cannot be used
    return ! files.isEmpty();
}

bool BreakCloudEditor::isInterestedInTextDrag (const juce::String& text)
{
    return ! BreakCloudProcessor::filesFromText (text).isEmpty();
}

void BreakCloudEditor::textDropped (const juce::String& text, int, int)
{
    proc.addSamples (BreakCloudProcessor::filesFromText (text));
}

void BreakCloudEditor::filesDropped (const juce::StringArray& files, int, int)
{
    juce::Array<juce::File> list;
    for (auto& f : files) list.add (juce::File (f));
    proc.addSamples (list);
}
