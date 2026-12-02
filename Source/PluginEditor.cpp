#include "PluginEditor.h"

using namespace bc;
using namespace bc::ui;

namespace
{
constexpr int kTop = 40, kInfo = 40, kPerf = 84, kRight = 470, kWave = 64;
}

BreakCloudEditor::BreakCloudEditor (BreakCloudProcessor& p)
    : AudioProcessorEditor (&p), proc (p), registry (p), cloud (p), wave (p), accordion (p, registry), info (p, registry)
{
    setLookAndFeel (&lnf);

    addAndMakeVisible (cloud);
    addAndMakeVisible (wave);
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

    wave.setBounds (b.removeFromBottom (kWave));
    cloud.setBounds (b);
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

void BreakCloudEditor::updateSummary()
{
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
    chooser = std::make_unique<juce::FileChooser> ("Add samples", juce::File(), "*.wav;*.aif;*.aiff;*.flac");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::canSelectMultipleItems,
                          [this] (const juce::FileChooser& fc) { proc.addSamples (fc.getResults()); });
}

bool BreakCloudEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (f.endsWithIgnoreCase (".wav") || f.endsWithIgnoreCase (".aif") || f.endsWithIgnoreCase (".aiff")
            || f.endsWithIgnoreCase (".flac"))
            return true;
    return false;
}

void BreakCloudEditor::filesDropped (const juce::StringArray& files, int, int)
{
    juce::Array<juce::File> list;
    for (auto& f : files) list.add (juce::File (f));
    proc.addSamples (list);
}
