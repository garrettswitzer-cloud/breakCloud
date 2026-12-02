#include "PluginEditor.h"

using namespace bc;
using namespace bc::ui;

BreakCloudEditor::BreakCloudEditor (BreakCloudProcessor& p)
    : AudioProcessorEditor (&p), proc (p), cloud (p), wave (p)
{
    setLookAndFeel (&lnf);

    addAndMakeVisible (cloud);
    addAndMakeVisible (wave);

    tabs.setTabBarDepth (28);
    tabs.setOutline (0);
    tabs.addTab ("matrix",    col::bg, new MatrixView (p), true);
    tabs.addTab ("playheads", col::bg, new ParamList (p, [] (const juce::String& id) { return id.startsWith ("ph"); }), true);
    tabs.addTab ("pool",      col::bg, new ParamList (p, [] (const juce::String& id)
                                       { return ! id.startsWith ("ph") && ! id.startsWith ("mod"); }), true);
    addAndMakeVisible (tabs);

    loadButton.onClick = [this] { openFileChooser(); };
    addAndMakeVisible (loadButton);

    nameLabel.setFont (mono (12.0f));
    nameLabel.setColour (juce::Label::textColourId, col::white);
    addAndMakeVisible (nameLabel);

    quantizeBox.addItemList (quantizeNames(), 1);
    runModeBox.addItemList (runModeNames(), 1);
    beatsSlider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 34, 20);
    addAndMakeVisible (quantizeBox);
    addAndMakeVisible (runModeBox);
    addAndMakeVisible (beatsSlider);
    addAndMakeVisible (snapToggle);
    quantizeA = std::make_unique<APVTS::ComboBoxAttachment> (p.apvts, "quantize", quantizeBox);
    runModeA  = std::make_unique<APVTS::ComboBoxAttachment> (p.apvts, "runMode", runModeBox);
    beatsA    = std::make_unique<APVTS::SliderAttachment>   (p.apvts, "beats", beatsSlider);
    snapA     = std::make_unique<APVTS::ButtonAttachment>   (p.apvts, "snap", snapToggle);

    const std::pair<const char*, const char*> knobDefs[] = {
        { "amen", "AMEN" }, { "break", "BREAK" }, { "gravity", "GRAV" }, { "spring", "SPRING" },
        { "damping", "DAMP" }, { "attract", "ATTRACT" }, { "turbulence", "TURB" }, { "kick", "KICK" },
        { "spread", "SPREAD" }, { "stutter", "STUTTER" }, { "tapestop", "TAPE" }, { "tunnel", "TUNNEL" },
        { "gain", "GAIN" } };
    for (auto& [id, title] : knobDefs)
        knobs.push_back (std::make_unique<Knob> (p.apvts, id, title));
    for (int i = 0; i < kNumMacros; ++i)
        knobs.push_back (std::make_unique<Knob> (p.apvts, macroId (i), "M" + juce::String (i + 1)));
    for (auto& k : knobs)
        addAndMakeVisible (*k);

    setSize (1180, 720);
    startTimerHz (5);
}

BreakCloudEditor::~BreakCloudEditor()
{
    setLookAndFeel (nullptr);
}

void BreakCloudEditor::paint (juce::Graphics& g)
{
    g.fillAll (col::bg);
    g.setColour (col::line);
    g.fillRect (0, 40, getWidth(), 1);
    g.fillRect (getWidth() - 420, 41, 1, getHeight() - 41 - 96);
    g.fillRect (0, getHeight() - 96, getWidth(), 1);

    g.setColour (col::white);
    g.setFont (mono (15.0f));
    g.drawText ("breakCloud", 14, 0, 140, 40, juce::Justification::centredLeft);

    g.setColour (col::dim);
    g.setFont (mono (10.0f));
    const int x = getWidth() - 420;
    g.drawText ("quant", x, 0, 34, 40, juce::Justification::centredLeft);
    g.drawText ("beats", x + 272, 0, 36, 40, juce::Justification::centredLeft);
}

void BreakCloudEditor::resized()
{
    auto b = getLocalBounds();
    auto top = b.removeFromTop (40).reduced (8, 8);
    top.removeFromLeft (140);
    loadButton.setBounds (top.removeFromLeft (60));
    top.removeFromLeft (10);
    nameLabel.setBounds (top.removeFromLeft (getWidth() - 420 - 260));

    const int x = getWidth() - 420;
    quantizeBox.setBounds (x + 36, 8, 70, 24);
    runModeBox.setBounds (x + 112, 8, 92, 24);
    snapToggle.setBounds (x + 208, 8, 60, 24);
    beatsSlider.setBounds (x + 308, 8, 104, 24);

    auto bottom = b.removeFromBottom (96).reduced (10, 10);
    const int kw = bottom.getWidth() / (int) knobs.size();
    for (auto& k : knobs)
        k->setBounds (bottom.removeFromLeft (kw));

    auto right = b.removeFromRight (420);
    right.removeFromLeft (1);
    tabs.setBounds (right);

    wave.setBounds (b.removeFromBottom (56));
    cloud.setBounds (b);
}

void BreakCloudEditor::timerCallback()
{
    if (shownVersion != proc.sampleVersion)
    {
        shownVersion = proc.sampleVersion;
        nameLabel.setText (proc.sampleName.isEmpty() ? juce::String ("no sample") : proc.sampleName,
                           juce::dontSendNotification);
    }
}

void BreakCloudEditor::openFileChooser()
{
    chooser = std::make_unique<juce::FileChooser> ("Load a break", juce::File(), "*.wav;*.aif;*.aiff;*.flac");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (f.existsAsFile())
                                  proc.loadSample (f, true);
                          });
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
    for (auto& f : files)
        if (proc.loadSample (juce::File (f), true))
            break;
}
