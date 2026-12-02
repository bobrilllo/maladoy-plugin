#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include <map>

//==============================================================================
class PrinceLookAndFeel : public juce::LookAndFeel_V4
{
public:
    PrinceLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
};

//==============================================================================
class MaladoyPrinceEditor : public juce::AudioProcessorEditor,
                            private juce::Timer
{
public:
    explicit MaladoyPrinceEditor (MaladoyPrinceProcessor&);
    ~MaladoyPrinceEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };
    struct Combo
    {
        juce::ComboBox box;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
    };
    struct Section
    {
        juce::String title;
        juce::Rectangle<int> bounds;
    };

    Knob& addKnob (const char* paramId, const char* labelUtf8);
    Combo& addCombo (const char* paramId, const char* labelUtf8, const juce::StringArray& items);
    void timerCallback() override;

    MaladoyPrinceProcessor& proc;
    PrinceLookAndFeel lnf;

    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<std::unique_ptr<Combo>> combos;
    std::map<juce::String, Knob*> knobById;
    std::map<juce::String, Combo*> comboById;

    juce::ComboBox presetBox;
    juce::String noteText { "-" };
    float grDisplay = 0.0f;

    Section tuneSec, toneSec, colorSec, spaceSec;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MaladoyPrinceEditor)
};
