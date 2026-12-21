#include "PluginEditor.h"

#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

namespace {
const juce::Colour kBg(0xff131416), kPanel(0xff1e2024), kMetalHi(0xff6a6e75), kMetalLo(0xff17181b);
const juce::Colour kLcdBg(0xff1a0c00), kLcdOn(0xffff8c1a), kLcdDim(0x30ff8c1a);
}  // namespace

// ---------------------------------------------------------------------------------------------- look & feel
MetalLookAndFeel::MetalLookAndFeel() {
    setColour(juce::ComboBox::backgroundColourId, kPanel);
    setColour(juce::ComboBox::textColourId, kLcdOn);
    setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff3a3d44));
    setColour(juce::ComboBox::arrowColourId, kLcdOn);
    setColour(juce::PopupMenu::backgroundColourId, kPanel);
    setColour(juce::PopupMenu::textColourId, juce::Colours::lightgrey);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xff4a2a08));
    setColour(juce::PopupMenu::highlightedTextColourId, kLcdOn);
    setColour(juce::Label::textColourId, juce::Colour(0xffb5b8be));
}

void MetalLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) {
    const auto b = juce::Rectangle<float>((float)x, (float)y, (float)w, (float)h).reduced(8.f);
    const auto c = b.getCentre();
    const float r = juce::jmin(b.getWidth(), b.getHeight()) * 0.5f;

    // scale ticks
    for (int i = 0; i <= 10; ++i) {
        const float a = a0 + (a1 - a0) * (float)i / 10.f;
        const bool lit = (float)i / 10.f <= pos + 1e-4f;
        g.setColour(lit ? kLcdOn : juce::Colour(0xff4b4e55));
        const float r0 = r * 0.9f, r1 = r * (i % 5 == 0 ? 1.04f : 0.99f);
        g.drawLine(c.x + std::sin(a) * r0, c.y - std::cos(a) * r0, c.x + std::sin(a) * r1, c.y - std::cos(a) * r1, i % 5 == 0 ? 2.2f : 1.4f);
    }
    // body: brushed-metal gradient, outer ring, inner cap
    const float rb = r * 0.78f;
    g.setGradientFill(juce::ColourGradient(kMetalHi, c.x - rb * 0.6f, c.y - rb * 0.8f, kMetalLo, c.x + rb * 0.7f, c.y + rb * 0.9f, false));
    g.fillEllipse(c.x - rb, c.y - rb, rb * 2, rb * 2);
    g.setColour(juce::Colour(0xff0b0b0d));
    g.drawEllipse(c.x - rb, c.y - rb, rb * 2, rb * 2, 2.f);
    const float rc = rb * 0.62f;
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff3a3d43), c.x, c.y - rc, juce::Colour(0xff25272b), c.x, c.y + rc, false));
    g.fillEllipse(c.x - rc, c.y - rc, rc * 2, rc * 2);
    g.setColour(juce::Colour(0x40ffffff));
    g.drawEllipse(c.x - rc, c.y - rc, rc * 2, rc * 2, 1.f);
    // indicator
    const float ang = a0 + (a1 - a0) * pos;
    g.setColour(kLcdOn);
    g.drawLine(c.x + std::sin(ang) * rc * 0.25f, c.y - std::cos(ang) * rc * 0.25f, c.x + std::sin(ang) * rb * 0.92f, c.y - std::cos(ang) * rb * 0.92f, 3.f);
    if (s.hasKeyboardFocus(false)) {
        g.setColour(juce::Colour(0x60ff8c1a));
        g.drawEllipse(b.reduced(1.f), 1.5f);
    }
}

void MetalLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool hover, bool down) {
    auto r = b.getLocalBounds().toFloat().reduced(1.f);
    g.setGradientFill(juce::ColourGradient(down ? kMetalLo : juce::Colour(0xff4a4d54), 0, r.getY(), down ? juce::Colour(0xff2c2e33) : kMetalLo, 0, r.getBottom(), false));
    g.fillRoundedRectangle(r, 4.f);
    g.setColour(hover ? kLcdOn : juce::Colour(0xff0b0b0d));
    g.drawRoundedRectangle(r, 4.f, 1.4f);
}

// ---------------------------------------------------------------------------------------------- LCD
void LcdDisplay::paint(juce::Graphics& g) {
    auto r = getLocalBounds().toFloat();
    g.setColour(juce::Colour(0xff050505));
    g.fillRoundedRectangle(r, 6.f);
    auto inner = r.reduced(4.f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2a1200), inner.getCentreX(), inner.getY(), kLcdBg, inner.getCentreX(), inner.getBottom(), false));
    g.fillRoundedRectangle(inner, 4.f);
    // backlight glow
    g.setColour(juce::Colour(0x18ff8c1a));
    g.fillRoundedRectangle(inner.reduced(2.f), 4.f);

    g.setFont(juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 14.5f, juce::Font::bold)));
    float y = inner.getY() + 8.f;
    for (const auto& line : lines_) {
        g.setColour(kLcdDim);
        g.drawText(line, juce::Rectangle<float>(inner.getX() + 11.f, y + 1.f, inner.getWidth() - 16.f, 20.f), juce::Justification::centredLeft, true);
        g.setColour(kLcdOn);
        g.drawText(line, juce::Rectangle<float>(inner.getX() + 10.f, y, inner.getWidth() - 16.f, 20.f), juce::Justification::centredLeft, true);
        y += 21.f;
    }
}

// ---------------------------------------------------------------------------------------------- knob grid
void KnobGrid::addKnob(const juce::String& id, const juce::String& label) {
    auto* k = knobs_.add(new Knob());
    k->slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 78, 16);
    k->slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    k->slider.setMouseDragSensitivity(160);
    k->slider.setWantsKeyboardFocus(true);
    k->slider.setColour(juce::Slider::textBoxTextColourId, kLcdOn);
    k->slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colour(0xff3a3d44));
    if (auto* par = apvts_.getParameter(id)) k->slider.setDoubleClickReturnValue(true, par->convertFrom0to1(par->getDefaultValue()));
    k->att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts_, id, k->slider);
    k->label.setText(label, juce::dontSendNotification);
    k->label.setJustificationType(juce::Justification::centred);
    k->label.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold)));
    addAndMakeVisible(k->slider);
    addAndMakeVisible(k->label);
}

void KnobGrid::resized() {
    if (knobs_.isEmpty()) return;
    const int rows = (knobs_.size() + columns_ - 1) / columns_;
    const int cw = getWidth() / columns_, ch = getHeight() / rows;
    for (int i = 0; i < knobs_.size(); ++i) {
        juce::Rectangle<int> cell((i % columns_) * cw, (i / columns_) * ch, cw, ch);
        knobs_[i]->label.setBounds(cell.removeFromTop(16));
        knobs_[i]->slider.setBounds(cell.reduced(2));
    }
}

// ---------------------------------------------------------------------------------------------- harmonics
HarmonicsPage::HarmonicsPage(juce::AudioProcessorValueTreeState& apvts) {
    static const char* prefix[4] = {"ratio", "pamp", "pphase", "pdet"};
    for (int row = 0; row < 4; ++row)
        for (int i = 1; i <= PianoProcessor::kEditablePartials; ++i) {
            auto* c = cells_.add(new Cell());
            const juce::String id = juce::String(prefix[row]) + juce::String(i);
            c->slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            c->slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
            c->slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
            c->slider.setPopupDisplayEnabled(true, true, nullptr);
            c->slider.setTooltip("Partial " + juce::String(i) + " " + rowNames_[row] + (row == 0 ? " (0 = automatic inharmonic ratio)" : ""));
            if (auto* par = apvts.getParameter(id)) c->slider.setDoubleClickReturnValue(true, par->convertFrom0to1(par->getDefaultValue()));
            c->att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, id, c->slider);
            addAndMakeVisible(c->slider);
        }
}

void HarmonicsPage::paint(juce::Graphics& g) {
    g.setColour(juce::Colour(0xffb5b8be));
    g.setFont(juce::Font(juce::FontOptions(11.f, juce::Font::bold)));
    const int n = PianoProcessor::kEditablePartials, lw = 56, top = 16;
    const float cw = float(getWidth() - lw) / n, rh = float(getHeight() - top) / 4.f;
    for (int i = 0; i < n; ++i) g.drawText(juce::String(i + 1), juce::Rectangle<float>(lw + i * cw, 0, cw, (float)top), juce::Justification::centred);
    for (int r = 0; r < 4; ++r) g.drawText(rowNames_[r], juce::Rectangle<float>(0, top + r * rh, (float)lw, rh), juce::Justification::centredLeft);
}

void HarmonicsPage::resized() {
    const int n = PianoProcessor::kEditablePartials, lw = 56, top = 16;
    const float cw = float(getWidth() - lw) / n, rh = float(getHeight() - top) / 4.f;
    for (int i = 0; i < cells_.size(); ++i)
        cells_[i]->slider.setBounds(juce::Rectangle<float>(lw + (i % n) * cw, top + (i / n) * rh, cw, rh).reduced(2.f).toNearestInt());
}

// ---------------------------------------------------------------------------------------------- editor
juce::String PianoEditor::shortModelName(const juce::String& n) { return n.replace("PianoSSM_", "").replace("_maestro_all", ""); }

PianoEditor::PianoEditor(PianoProcessor& p)
    : AudioProcessorEditor(&p), proc_(p), mainKnobs_(p.apvts, 3), hybridKnobs_(p.apvts, 8), resonanceKnobs_(p.apvts, 4), harmonics_(p.apvts),
      keyboard_(p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard) {
    setLookAndFeel(&lnf_);
    setSize(1040, 640);
    addAndMakeVisible(lcd_);

    volume_.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    volume_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    volume_.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    volume_.setWantsKeyboardFocus(true);
    volume_.setMouseDragSensitivity(180);
    volume_.setDoubleClickReturnValue(true, 1.0);
    volume_.setTooltip("Master volume (arrow keys when focused)");
    addAndMakeVisible(volume_);
    volumeAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts, "master", volume_);
    volumeLabel_.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(volumeLabel_);

    resetButton_.onClick = [this] { proc_.requestMidiReset(); };
    resetButton_.setColour(juce::TextButton::textColourOffId, kLcdOn);
    addAndMakeVisible(resetButton_);

    // ---- tab bar
    static const char* names[NumPages] = {"MAIN", "MODEL", "HYBRID", "HARMONICS", "RESONANCE", "PRESETS", "MIDI", "AUDIO"};
    for (int i = 0; i < NumPages; ++i) {
        tabs_[i].setButtonText(names[i]);
        tabs_[i].setClickingTogglesState(true);
        tabs_[i].setRadioGroupId(77);
        tabs_[i].setColour(juce::TextButton::textColourOffId, juce::Colour(0xffb5b8be));
        tabs_[i].setColour(juce::TextButton::textColourOnId, kLcdOn);
        tabs_[i].onClick = [this, i] { showPage(i); };
        addAndMakeVisible(tabs_[i]);
    }
    addAndMakeVisible(pageHost_);

    // ---- MAIN
    for (auto* c : {&mainModelBox_, &modelBox_})
        for (int i = 0; i < (int)p.models().size(); ++i) c->addItem(shortModelName(p.models()[(size_t)i].name), i + 1);
    for (auto* c : {&mainModelBox_, &modelBox_}) {
        if (p.selectedModel() >= 0) c->setSelectedId(p.selectedModel() + 1, juce::dontSendNotification);
        c->onChange = [this, c] {
            const int idx = c->getSelectedId() - 1;
            if (idx >= 0 && idx != proc_.selectedModel()) proc_.selectModel(idx);
            mainModelBox_.setSelectedId(proc_.selectedModel() + 1, juce::dontSendNotification);
            modelBox_.setSelectedId(proc_.selectedModel() + 1, juce::dontSendNotification);
        };
    }
    static const int kYears[10] = {2004, 2006, 2008, 2009, 2011, 2013, 2014, 2015, 2017, 2018};
    for (auto* c : {&mainHeadBox_, &headBox_})
        for (int i = 0; i < 10; ++i) c->addItem(juce::String(kYears[i]), i + 1);
    mainHeadAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(p.apvts, "head", mainHeadBox_);
    headAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(p.apvts, "head", headBox_);
    for (auto* l : {&mainModelLabel_, &mainHeadLabel_, &modelLabel_, &headLabel_}) l->setJustificationType(juce::Justification::centredLeft);
    for (auto* c : std::initializer_list<juce::Component*>{&mainModelBox_, &mainHeadBox_, &mainModelLabel_, &mainHeadLabel_, &mainKnobs_}) mainPage_.addAndMakeVisible(c);
    mainKnobs_.addKnob("ssm", "PIANO-SSM");
    mainKnobs_.addKnob("add", "ADDITIVE");
    mainKnobs_.addKnob("res", "RESONANCE");
    pageHost_.addChildComponent(mainPage_);

    // ---- MODEL
    for (auto* c : std::initializer_list<juce::Component*>{&modelBox_, &headBox_, &modelLabel_, &headLabel_, &modelInfo_}) modelPage_.addAndMakeVisible(c);
    modelInfo_.setJustificationType(juce::Justification::topLeft);
    modelInfo_.setColour(juce::Label::textColourId, kLcdOn);
    modelInfo_.setFont(juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 13.f, juce::Font::plain)));
    pageHost_.addChildComponent(modelPage_);

    // ---- HYBRID / HARMONICS / RESONANCE
    const char* hy[][2] = {{"ssm", "SSM LEVEL"}, {"add", "ADD LEVEL"}, {"inharm", "INHARM B"}, {"partials", "PARTIALS"}, {"bright", "BRIGHT"},
                           {"thick", "THICK"}, {"hard", "HARDNESS"}, {"decay", "DECAY s"}, {"attack", "ATTACK ms"}, {"release", "RELEASE ms"},
                           {"hammer", "HAMMER"}, {"noise", "NOISE"}, {"detune", "DETUNE ct"}, {"beat", "BEAT Hz"}, {"morph", "MORPH"}, {"width", "WIDTH"}};
    for (auto& k : hy) hybridKnobs_.addKnob(k[0], k[1]);
    pageHost_.addChildComponent(hybridKnobs_);
    pageHost_.addChildComponent(harmonics_);
    resonanceKnobs_.addKnob("res", "RES LEVEL");
    resonanceKnobs_.addKnob("lowres", "LOW BOARD");
    resonanceKnobs_.addKnob("highres", "HIGH BOARD");
    resonanceKnobs_.addKnob("strres", "STRING RES");
    pageHost_.addChildComponent(resonanceKnobs_);

    // ---- PRESETS
    for (auto* c : std::initializer_list<juce::Component*>{&presetBox_, &presetSave_, &presetLoad_, &presetFolder_, &presetLabel_, &presetCurrent_, &presetNote_}) presetPage_.addAndMakeVisible(c);
    for (int i = 0; i < (int)PianoProcessor::factoryPresets().size(); ++i) presetBox_.addItem(PianoProcessor::factoryPresets()[(size_t)i].name, i + 1);
    presetBox_.setSelectedId(proc_.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox_.onChange = [this] { proc_.setCurrentProgram(presetBox_.getSelectedId() - 1); };
    presetNote_.setText("Presets store every parameter (mix, harmonics, resonance, year, master). Model choice is not part of a preset.", juce::dontSendNotification);
    presetNote_.setJustificationType(juce::Justification::topLeft);
    presetCurrent_.setColour(juce::Label::textColourId, kLcdOn);
    presetSave_.onClick = [this] {
        chooser_ = std::make_unique<juce::FileChooser>("Save preset", proc_.userPresetDirectory().getChildFile("MyPreset.pssmpreset"), "*.pssmpreset");
        chooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this](const juce::FileChooser& fc) {
                                  auto f = fc.getResult();
                                  if (f == juce::File()) return;
                                  proc_.saveUserPreset(f.withFileExtension("pssmpreset"));
                              });
    };
    presetLoad_.onClick = [this] {
        chooser_ = std::make_unique<juce::FileChooser>("Load preset", proc_.userPresetDirectory(), "*.pssmpreset");
        chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this](const juce::FileChooser& fc) {
            auto f = fc.getResult();
            if (f.existsAsFile()) proc_.loadUserPreset(f);
        });
    };
    presetFolder_.onClick = [this] {
        auto d = proc_.userPresetDirectory();
        d.createDirectory();
        d.revealToUser();
    };
    pageHost_.addChildComponent(presetPage_);

    // ---- MIDI
    for (auto* c : std::initializer_list<juce::Component*>{&midiText_, &midiDevices_, &lampSus_, &lampSos_, &lampSoft_, &midiReset2_, &midiDevBtn_}) midiPage_.addAndMakeVisible(c);
    for (auto* l : {&lampSus_, &lampSos_, &lampSoft_}) { l->setJustificationType(juce::Justification::centred); l->setOpaque(false); }
    midiText_.setJustificationType(juce::Justification::topLeft);
    midiText_.setText("Supported: Note On/Off, CC64 sustain (>=64), CC66 sostenuto, CC67 soft pedal (velocity x0.8), "
                      "CC120 All Sound Off, CC121 Reset All Controllers, CC123 All Notes Off.\n"
                      "The model has no pedal channel: pedals act on the note input. MIDI RESET clears keys and pedals only; "
                      "the engine keeps running and tails decay naturally.", juce::dontSendNotification);
    midiDevices_.setJustificationType(juce::Justification::topLeft);
    midiReset2_.onClick = [this] { proc_.requestMidiReset(); };
    midiReset2_.setColour(juce::TextButton::textColourOffId, kLcdOn);
    midiDevBtn_.onClick = [this] { openDeviceSettings(); };
    pageHost_.addChildComponent(midiPage_);

    // ---- AUDIO
    for (auto* c : std::initializer_list<juce::Component*>{&devBtn_, &rate441Btn_, &audioInfo_, &bitsBox_, &bitsLabel_, &recBtn_, &recFolderBtn_, &recStatus_}) audioPage_.addAndMakeVisible(c);
    bitsBox_.addItem("16-bit PCM WAV", 16);
    bitsBox_.addItem("24-bit PCM WAV", 24);
    bitsBox_.setSelectedId(24, juce::dontSendNotification);
    audioInfo_.setJustificationType(juce::Justification::topLeft);
    audioInfo_.setColour(juce::Label::textColourId, kLcdOn);
    audioInfo_.setFont(juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 13.f, juce::Font::plain)));
    recStatus_.setJustificationType(juce::Justification::topLeft);
    devBtn_.onClick = [this] { openDeviceSettings(); };
    rate441Btn_.onClick = [this] { forceDefaultRate(); };
    recBtn_.onClick = [this] { toggleRecording(); };
    recBtn_.setColour(juce::TextButton::textColourOffId, juce::Colour(0xffff4a3a));
    recFolderBtn_.onClick = [this] {
        auto d = proc_.defaultRecordingDirectory();
        d.createDirectory();
        d.revealToUser();
    };
    const bool standalone = juce::JUCEApplicationBase::isStandaloneApp();
    devBtn_.setEnabled(standalone);
    rate441Btn_.setEnabled(standalone);
    midiDevBtn_.setEnabled(standalone);
    pageHost_.addChildComponent(audioPage_);

    keyboard_.setAvailableRange(21, 108);  // 88 keys, A0..C8
    keyboard_.setLowestVisibleKey(21);
    keyboard_.setScrollButtonsVisible(false);
    keyboard_.setVelocity(0.8f, true);
    keyboard_.setColour(juce::MidiKeyboardComponent::keyDownOverlayColourId, juce::Colour(0xb0ff8c1a));
    keyboard_.setColour(juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, juce::Colour(0x40ff8c1a));
    addAndMakeVisible(keyboard_);

    tabs_[Main].setToggleState(true, juce::dontSendNotification);
    showPage(Main);
    startTimerHz(20);
    timerCallback();
}

PianoEditor::~PianoEditor() {
    stopTimer();
    setLookAndFeel(nullptr);
}

void PianoEditor::showPage(int page) {
    page_ = page;
    juce::Component* pages[NumPages] = {&mainPage_, &modelPage_, &hybridKnobs_, &harmonics_, &resonanceKnobs_, &presetPage_, &midiPage_, &audioPage_};
    for (int i = 0; i < NumPages; ++i) pages[i]->setVisible(i == page);
    if (page == Midi) {
        juce::String t = "MIDI INPUT DEVICES\n";
        const auto devs = juce::MidiInput::getAvailableDevices();
        for (const auto& d : devs) t << "  - " << d.name << "\n";
        if (devs.isEmpty()) t << "  (none found)\n";
        midiDevices_.setText(t, juce::dontSendNotification);
    }
}

juce::String PianoEditor::noteName(int n) const {
    return n < 0 ? juce::String("--") : juce::MidiMessage::getMidiNoteName(n, true, true, 4);
}

void PianoEditor::openDeviceSettings() {
    if (auto* h = juce::StandalonePluginHolder::getInstance()) h->showAudioSettingsDialog();
}

void PianoEditor::forceDefaultRate() {
    auto* h = juce::StandalonePluginHolder::getInstance();
    if (!h) return;
    auto setup = h->deviceManager.getAudioDeviceSetup();
    setup.sampleRate = 44100.0;
    const auto err = h->deviceManager.setAudioDeviceSetup(setup, true);
    if (err.isNotEmpty()) juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "44.1 kHz", "Device refused 44.1 kHz:\n" + err);
}

void PianoEditor::toggleRecording() {
    if (proc_.isRecording()) {
        proc_.stopRecording();
        return;
    }
    const auto f = proc_.defaultRecordingDirectory().getChildFile("PianoSynth_" + juce::Time::getCurrentTime().formatted("%Y%m%d_%H%M%S") + ".wav");
    juce::String err;
    if (!proc_.startRecording(f, bitsBox_.getSelectedId(), err)) recStatus_.setText("ERROR: " + err, juce::dontSendNotification);
}

void PianoEditor::updateAudioInfo() {
    juce::String t;
    t << "ENGINE SAMPLE RATE  " << proc_.engineSampleRate.load() << " Hz\n";
    t << "HOST BUFFER         " << proc_.hostBlockSize.load() << " samples\n";
    if (auto* h = juce::StandalonePluginHolder::getInstance())
        if (auto* dev = h->deviceManager.getCurrentAudioDevice())
            t << "OUTPUT DEVICE       " << dev->getName() << " (" << dev->getCurrentSampleRate() << " Hz, " << dev->getCurrentBufferSizeSamples() << " smp)\n";
    t << "UNDERRUNS           " << proc_.underruns.load() << "\n";
    audioInfo_.setText(t, juce::dontSendNotification);
    if (proc_.isRecording()) {
        recBtn_.setButtonText("STOP");
        recStatus_.setText("RECORDING  " + juce::String(proc_.recordedSeconds(), 1) + " s  ->  " + proc_.recordingFile().getFullPathName() +
                           (proc_.recordDroppedBlocks() ? "   DROPPED BLOCKS: " + juce::String(proc_.recordDroppedBlocks()) : juce::String()),
                           juce::dontSendNotification);
    } else {
        recBtn_.setButtonText("REC");
        if (!recStatus_.getText().startsWith("ERROR") && proc_.recordingFile() != juce::File())
            recStatus_.setText("SAVED  " + proc_.recordingFile().getFullPathName(), juce::dontSendNotification);
    }
    bitsBox_.setEnabled(!proc_.isRecording());
}

void PianoEditor::timerCallback() {
    // the standalone must run at one of the model rates; default to 44.1 kHz once at start-up
    if (!defaultRateDone_ && juce::JUCEApplicationBase::isStandaloneApp() && juce::StandalonePluginHolder::getInstance() != nullptr) {
        defaultRateDone_ = true;
        const int sr = proc_.engineSampleRate.load();
        if (sr != 44100 && sr != 24000 && sr != 16000) forceDefaultRate();
    }
    const auto st = static_cast<PianoProcessor::Status>(proc_.status.load());
    const char* stText = st == PianoProcessor::Status::Ready ? "READY" : st == PianoProcessor::Status::Loading ? "LOADING" : "ERROR";
    const auto sel = proc_.selectedModel();
    const juce::String model = sel >= 0 && sel < (int)proc_.models().size() ? shortModelName(proc_.models()[(size_t)sel].name) : juce::String("none");
    const bool simd = proc_.usingSimd.load();
    const auto& cpu = pssm::cpuFeatures();

    juce::StringArray l;
    l.add(juce::String(stText).paddedRight(' ', 8) + model + "   PRESET " + proc_.presetName());
    if (st == PianoProcessor::Status::Error)
        l.add(proc_.errorText.substring(0, 58));
    else
        l.add("MIDI " + noteName(proc_.lastNote.load()) + " v" + juce::String(proc_.lastVelocity.load()) + "   ACTIVE " + juce::String(proc_.activeKeys.load()));
    l.add("SR " + juce::String(proc_.engineSampleRate.load()) + "  BUF " + juce::String(proc_.hostBlockSize.load()) +
          "  CPU " + juce::String(proc_.cpuLoad.load() * 100.f, 1) + "%");
    l.add("PROC " + juce::String(proc_.lastBlockMs.load(), 2) + " ms  MAX " + juce::String(proc_.maxBlockMs.load(), 2) +
          " ms  UNDERRUN " + juce::String(proc_.underruns.load()));
    l.add(juce::String("AVX2 ") + (simd && cpu.avx2 ? "ON" : "OFF") + "   FMA3 " + (simd && cpu.fma3 ? "ON" : "OFF") +
          "   KERNEL " + (simd ? "SIMD" : "SCALAR (slow reference)"));
    lcd_.setLines(l);

    if (page_ == Midi) {
        auto lamp = [](juce::Label& lb, const char* name, bool on) {
            lb.setText(juce::String(name) + (on ? "  ON" : "  OFF"), juce::dontSendNotification);
            lb.setColour(juce::Label::backgroundColourId, on ? juce::Colour(0xff7a3d00) : juce::Colour(0xff25272b));
            lb.setColour(juce::Label::textColourId, on ? kLcdOn : juce::Colour(0xff80838a));
        };
        lamp(lampSus_, "SUSTAIN CC64", proc_.sustainDown.load());
        lamp(lampSos_, "SOSTENUTO CC66", proc_.sostenutoDown.load());
        lamp(lampSoft_, "SOFT CC67", proc_.softDown.load());
    }
    if (page_ == Model) {
        juce::String t;
        if (sel >= 0 && sel < (int)proc_.models().size()) {
            const auto& m = proc_.models()[(size_t)sel];
            t << "FILE    " << m.file.getFileName() << "\nRATE    " << m.sampleRate << " Hz\nFOLDER  " << proc_.modelsDirectory().getFullPathName() << "\n";
        }
        t << "KERNEL  " << (simd ? "AVX2 + FMA3 fused complex SSM update/scan" : "scalar reference (no AVX2/FMA3 on this CPU)") << "\n";
        t << "MODELS  " << (int)proc_.models().size() << " found next to the binary";
        modelInfo_.setText(t, juce::dontSendNotification);
        mainModelBox_.setSelectedId(sel + 1, juce::dontSendNotification);
        modelBox_.setSelectedId(sel + 1, juce::dontSendNotification);
    }
    if (page_ == Presets) presetCurrent_.setText("CURRENT: " + proc_.presetName(), juce::dontSendNotification);
    if (page_ == Audio) updateAudioInfo();
}

void PianoEditor::paint(juce::Graphics& g) {
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2a2c31), 0, 0, kBg, 0, (float)getHeight(), false));
    g.fillAll();
    g.setColour(juce::Colour(0xff0a0a0b));
    g.drawRect(getLocalBounds(), 2);
    g.setColour(juce::Colour(0xffd7dae0));
    g.setFont(juce::Font(juce::FontOptions(20.f, juce::Font::bold)));
    g.drawText("PIANO-SSM XL", 24, 10, 300, 26, juce::Justification::centredLeft);
    g.setColour(juce::Colour(0xff8b8f97));
    g.setFont(juce::Font(juce::FontOptions(11.f)));
    g.drawText("neural piano  /  AVX2 FMA3", 24, 32, 300, 14, juce::Justification::centredLeft);
    g.setColour(kPanel);
    g.fillRoundedRectangle(pageHost_.getBounds().toFloat().expanded(4.f), 6.f);
}

void PianoEditor::resized() {
    auto r = getLocalBounds().reduced(16);
    r.removeFromTop(34);
    auto top = r.removeFromTop(158);
    lcd_.setBounds(top.removeFromLeft(top.getWidth() - 260));
    top.removeFromLeft(14);
    auto side = top;
    volume_.setBounds(side.removeFromTop(112));
    volumeLabel_.setBounds(side.removeFromTop(20));
    resetButton_.setBounds(side.reduced(30, 2).withHeight(22));

    r.removeFromTop(8);
    auto tabRow = r.removeFromTop(26);
    const int tw = tabRow.getWidth() / NumPages;
    for (int i = 0; i < NumPages; ++i) tabs_[i].setBounds(tabRow.removeFromLeft(tw).reduced(2, 0));
    r.removeFromTop(8);

    auto kb = r.removeFromBottom(120);
    r.removeFromBottom(8);
    pageHost_.setBounds(r.reduced(4));
    keyboard_.setBounds(kb);
    keyboard_.setKeyWidth((float)kb.getWidth() / 52.f);

    const auto pb = pageHost_.getLocalBounds().reduced(8);
    for (auto* c : std::initializer_list<juce::Component*>{&mainPage_, &modelPage_, &hybridKnobs_, &harmonics_, &resonanceKnobs_, &presetPage_, &midiPage_, &audioPage_})
        c->setBounds(pb);

    {  // MAIN
        auto b = mainPage_.getLocalBounds();
        auto row = b.removeFromTop(28);
        mainModelLabel_.setBounds(row.removeFromLeft(56));
        mainModelBox_.setBounds(row.removeFromLeft(280));
        row.removeFromLeft(24);
        mainHeadLabel_.setBounds(row.removeFromLeft(48));
        mainHeadBox_.setBounds(row.removeFromLeft(110));
        b.removeFromTop(6);
        mainKnobs_.setBounds(b);
    }
    {  // MODEL
        auto b = modelPage_.getLocalBounds();
        auto row = b.removeFromTop(28);
        modelLabel_.setBounds(row.removeFromLeft(56));
        modelBox_.setBounds(row.removeFromLeft(320));
        row.removeFromLeft(24);
        headLabel_.setBounds(row.removeFromLeft(48));
        headBox_.setBounds(row.removeFromLeft(110));
        b.removeFromTop(12);
        modelInfo_.setBounds(b);
    }
    {  // PRESETS
        auto b = presetPage_.getLocalBounds();
        auto row = b.removeFromTop(28);
        presetLabel_.setBounds(row.removeFromLeft(80));
        presetBox_.setBounds(row.removeFromLeft(280));
        row.removeFromLeft(16);
        presetCurrent_.setBounds(row);
        b.removeFromTop(12);
        row = b.removeFromTop(28);
        presetSave_.setBounds(row.removeFromLeft(160));
        row.removeFromLeft(10);
        presetLoad_.setBounds(row.removeFromLeft(160));
        row.removeFromLeft(10);
        presetFolder_.setBounds(row.removeFromLeft(140));
        b.removeFromTop(12);
        presetNote_.setBounds(b);
    }
    {  // MIDI
        auto b = midiPage_.getLocalBounds();
        auto row = b.removeFromTop(34);
        const int lw = (row.getWidth() - 20) / 3;
        lampSus_.setBounds(row.removeFromLeft(lw));
        row.removeFromLeft(10);
        lampSos_.setBounds(row.removeFromLeft(lw));
        row.removeFromLeft(10);
        lampSoft_.setBounds(row);
        b.removeFromTop(10);
        row = b.removeFromTop(28);
        midiReset2_.setBounds(row.removeFromLeft(140));
        row.removeFromLeft(10);
        midiDevBtn_.setBounds(row.removeFromLeft(160));
        b.removeFromTop(10);
        midiText_.setBounds(b.removeFromTop(64));
        midiDevices_.setBounds(b);
    }
    {  // AUDIO
        auto b = audioPage_.getLocalBounds();
        auto row = b.removeFromTop(28);
        devBtn_.setBounds(row.removeFromLeft(300));
        row.removeFromLeft(10);
        rate441Btn_.setBounds(row.removeFromLeft(130));
        b.removeFromTop(8);
        audioInfo_.setBounds(b.removeFromTop(86));
        row = b.removeFromTop(28);
        bitsLabel_.setBounds(row.removeFromLeft(90));
        bitsBox_.setBounds(row.removeFromLeft(160));
        row.removeFromLeft(10);
        recBtn_.setBounds(row.removeFromLeft(90));
        row.removeFromLeft(10);
        recFolderBtn_.setBounds(row.removeFromLeft(160));
        b.removeFromTop(8);
        recStatus_.setBounds(b);
    }
}
