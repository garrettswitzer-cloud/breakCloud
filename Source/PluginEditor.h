#pragma once
#include "PluginProcessor.h"
#include "ui/Style.h"
#include "ui/Controls.h"
#include "ui/CloudView.h"
#include "ui/Sections.h"
#include "ui/InfoBar.h"
#include "ui/SampleView.h"

class BreakCloudEditor : public juce::AudioProcessorEditor,
                         public juce::FileDragAndDropTarget,
                         public juce::TextDragAndDropTarget,
                         private juce::Timer
{
public:
    explicit BreakCloudEditor (BreakCloudProcessor&);
    ~BreakCloudEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int, int) override;
    bool isInterestedInTextDrag (const juce::String& text) override;
    void textDropped (const juce::String& text, int, int) override;

    // Hover tracking for the info bar (the editor listens to all child components)
    void mouseEnter (const juce::MouseEvent& e) override { updateInfo (e.eventComponent); }
    void mouseMove (const juce::MouseEvent& e) override  { updateInfo (e.eventComponent); }
    void mouseDrag (const juce::MouseEvent& e) override  { updateInfo (e.eventComponent); }

    /** Runs one UI update now (used by the headless test). */
    void refreshNow() { timerCallback(); }

private:
    void timerCallback() override;
    void openFileChooser();
    void updateInfo (juce::Component* c);
    void updateSummary();
    void setCloudVisible (bool on);

    BreakCloudProcessor& proc;
    bc::ui::MinimalLookAndFeel lnf;
    bc::ui::ModRegistry registry;

    bc::ui::CloudView cloud;
    bc::ui::SampleView samples;
    bc::ui::SplitBar split;
    bc::ui::Accordion accordion;
    bc::ui::InfoBar info;

    juce::TextButton addButton { "+ ADD" };
    juce::TextButton initButton { "INIT" };
    juce::TextButton cloudButton { "CLOUD" };
    juce::Label summary;
    std::unique_ptr<bc::ui::ParamChoice> quantizeBox, runModeBox, snapBox;

    std::vector<std::unique_ptr<bc::ui::ModKnob>> perfKnobs;
    std::unique_ptr<juce::FileChooser> chooser;
    int shownVersion = -1;
    int shownMessage = 0;
    juce::uint32 messageAt = 0;
    float sampleShare = 0.24f;   // part of the left area for the sample view
    juce::uint32 initArmedAt = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BreakCloudEditor)
};
