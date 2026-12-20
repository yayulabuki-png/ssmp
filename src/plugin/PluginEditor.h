#pragma once
#include "PluginProcessor.h"

// Dark metal look with an orange LCD.
class MetalLookAndFeel : public juce::LookAndFeel_V4 {
public:
    MetalLookAndFeel();
    void drawRotarySlider(juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool hover, bool down) override;
};

class LcdDisplay : public juce::Component {
public:
    void setLines(juce::StringArray l) { lines_ = std::move(l); repaint(); }
    void paint(juce::Graphics&) override;
private:
    juce::StringArray lines_;
};

class PianoEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit PianoEditor(PianoProcessor&);
    ~PianoEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    juce::String noteName(int note) const;

    PianoProcessor& proc_;
    MetalLookAndFeel lnf_;
    LcdDisplay lcd_;
    juce::Slider volume_;
    juce::Label volumeLabel_{{}, "MASTER"};
    juce::TextButton resetButton_{"MIDI RESET"};
    juce::ComboBox modelBox_, headBox_;
    juce::Label modelLabel_{{}, "MODEL"}, headLabel_{{}, "YEAR"};
    juce::MidiKeyboardComponent keyboard_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> volumeAtt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> headAtt_;
    int cpuSamples_ = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PianoEditor)
};
