#pragma once
#include "PluginProcessor.h"
#include "ui/Style.h"
#include "ui/CloudView.h"
#include "ui/Panels.h"

class BreakCloudEditor : public juce::AudioProcessorEditor,
                         public juce::FileDragAndDropTarget,
                         private juce::Timer
{
public:
    explicit BreakCloudEditor (BreakCloudProcessor&);
    ~BreakCloudEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    void timerCallback() override;
    void openFileChooser();

    BreakCloudProcessor& proc;
    bc::ui::MinimalLookAndFeel lnf;

    bc::ui::CloudView cloud;
    bc::ui::WaveStrip wave;
    juce::TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };

    juce::TextButton loadButton { "LOAD" };
    juce::Label nameLabel;
    juce::ComboBox quantizeBox, runModeBox;
    juce::Slider beatsSlider { juce::Slider::IncDecButtons, juce::Slider::TextBoxLeft };
    juce::ToggleButton snapToggle { "snap" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> quantizeA, runModeA;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> beatsA;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> snapA;

    std::vector<std::unique_ptr<bc::ui::Knob>> knobs;
    std::unique_ptr<juce::FileChooser> chooser;
    int shownVersion = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BreakCloudEditor)
};
