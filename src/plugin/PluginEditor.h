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

// A page is a plain container; the editor shows exactly one at a time (MAIN, MODEL, HYBRID, ...).
class KnobGrid : public juce::Component {
public:
    KnobGrid(juce::AudioProcessorValueTreeState& apvts, int columns) : apvts_(apvts), columns_(columns) {}
    void addKnob(const juce::String& paramId, const juce::String& label);
    void resized() override;
private:
    struct Knob {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };
    juce::AudioProcessorValueTreeState& apvts_;
    int columns_;
    juce::OwnedArray<Knob> knobs_;
};

// 16 partials x {ratio, amplitude, phase, detune}: every control is bound to a real parameter.
class HarmonicsPage : public juce::Component {
public:
    explicit HarmonicsPage(juce::AudioProcessorValueTreeState& apvts);
    void resized() override;
    void paint(juce::Graphics&) override;
private:
    struct Cell {
        juce::Slider slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };
    juce::OwnedArray<Cell> cells_;
    juce::StringArray rowNames_{"RATIO", "AMP", "PHASE", "DETUNE"};
};

class PianoEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit PianoEditor(PianoProcessor&);
    ~PianoEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    enum Page { Main, Model, Hybrid, Harmonics, Resonance, Presets, Midi, Audio, NumPages };
    void timerCallback() override;
    void showPage(int page);
    void refreshPresetBox();
    void toggleRecording();
    void updateAudioInfo();
    void openDeviceSettings();
    void forceDefaultRate();
    juce::String noteName(int note) const;
    static juce::String shortModelName(const juce::String& n);

    PianoProcessor& proc_;
    MetalLookAndFeel lnf_;
    juce::TooltipWindow tooltip_{this, 400};
    LcdDisplay lcd_;
    juce::Slider volume_;
    juce::Label volumeLabel_{{}, "MASTER"};
    juce::TextButton resetButton_{"MIDI RESET"};
    juce::TextButton tabs_[NumPages];
    int page_ = Main;

    // pages
    juce::Component pageHost_;
    KnobGrid mainKnobs_, hybridKnobs_, resonanceKnobs_;
    HarmonicsPage harmonics_;
    juce::Component mainPage_, modelPage_, presetPage_, midiPage_, audioPage_;
    juce::ComboBox modelBox_, headBox_, mainModelBox_, mainHeadBox_;
    juce::Label modelLabel_{{}, "MODEL"}, headLabel_{{}, "YEAR"}, modelInfo_;
    juce::Label mainModelLabel_{{}, "MODEL"}, mainHeadLabel_{{}, "YEAR"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> headAtt_, mainHeadAtt_;

    juce::ComboBox presetBox_;
    juce::TextButton presetSave_{"SAVE PRESET..."}, presetLoad_{"LOAD PRESET..."}, presetFolder_{"OPEN FOLDER"};
    juce::Label presetLabel_{{}, "FACTORY"}, presetCurrent_, presetNote_;

    juce::Label midiText_, midiDevices_;
    juce::Label lampSus_, lampSos_, lampSoft_;
    juce::TextButton midiReset2_{"MIDI RESET"}, midiDevBtn_{"MIDI DEVICES..."};

    juce::TextButton devBtn_{"AUDIO / MIDI DEVICE SETTINGS..."}, rate441Btn_{"SET 44.1 kHz"};
    juce::Label audioInfo_;
    juce::ComboBox bitsBox_;
    juce::Label bitsLabel_{{}, "WAV FORMAT"};
    juce::TextButton recBtn_{"REC"}, recFolderBtn_{"OPEN RECORDINGS"};
    juce::Label recStatus_;
    std::unique_ptr<juce::FileChooser> chooser_;

    juce::MidiKeyboardComponent keyboard_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> volumeAtt_;
    int cpuSamples_ = 0;
    bool defaultRateDone_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PianoEditor)
};
