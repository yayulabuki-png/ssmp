#include "PluginEditor.h"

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

// ---------------------------------------------------------------------------------------------- editor
PianoEditor::PianoEditor(PianoProcessor& p)
    : AudioProcessorEditor(&p), proc_(p), keyboard_(p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard) {
    setLookAndFeel(&lnf_);
    setSize(1040, 430);

    addAndMakeVisible(lcd_);

    volume_.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    volume_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    volume_.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    volume_.setWantsKeyboardFocus(true);
    volume_.setMouseDragSensitivity(180);
    volume_.setDoubleClickReturnValue(true, 1.0);
    addAndMakeVisible(volume_);
    volumeAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts, "master", volume_);
    volumeLabel_.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(volumeLabel_);

    resetButton_.onClick = [this] { proc_.requestMidiReset(); };
    resetButton_.setColour(juce::TextButton::textColourOffId, kLcdOn);
    addAndMakeVisible(resetButton_);

    for (int i = 0; i < (int)p.models().size(); ++i) modelBox_.addItem(p.models()[(size_t)i].name.replace("PianoSSM_", "").replace("_maestro_all", ""), i + 1);
    if (p.selectedModel() >= 0) modelBox_.setSelectedId(p.selectedModel() + 1, juce::dontSendNotification);
    modelBox_.onChange = [this] {
        const int idx = modelBox_.getSelectedId() - 1;
        if (idx >= 0 && idx != proc_.selectedModel()) proc_.selectModel(idx);
    };
    addAndMakeVisible(modelBox_);
    modelLabel_.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(modelLabel_);

    static const int kYears[10] = {2004, 2006, 2008, 2009, 2011, 2013, 2014, 2015, 2017, 2018};
    for (int i = 0; i < 10; ++i) headBox_.addItem(juce::String(kYears[i]), i + 1);
    headAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(p.apvts, "head", headBox_);
    addAndMakeVisible(headBox_);
    headLabel_.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(headLabel_);

    keyboard_.setAvailableRange(21, 108);  // 88 keys, A0..C8
    keyboard_.setLowestVisibleKey(21);
    keyboard_.setScrollButtonsVisible(false);
    keyboard_.setVelocity(0.8f, true);
    keyboard_.setColour(juce::MidiKeyboardComponent::keyDownOverlayColourId, juce::Colour(0xb0ff8c1a));
    keyboard_.setColour(juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, juce::Colour(0x40ff8c1a));
    addAndMakeVisible(keyboard_);

    startTimerHz(20);
    timerCallback();
}

PianoEditor::~PianoEditor() {
    stopTimer();
    setLookAndFeel(nullptr);
}

juce::String PianoEditor::noteName(int n) const {
    return n < 0 ? juce::String("--") : juce::MidiMessage::getMidiNoteName(n, true, true, 4);
}

void PianoEditor::timerCallback() {
    const auto st = static_cast<PianoProcessor::Status>(proc_.status.load());
    const char* stText = st == PianoProcessor::Status::Ready ? "READY" : st == PianoProcessor::Status::Loading ? "LOADING" : "ERROR";
    const auto sel = proc_.selectedModel();
    const juce::String model = sel >= 0 && sel < (int)proc_.models().size() ? proc_.models()[(size_t)sel].name.replace("PianoSSM_", "").replace("_maestro_all", "") : juce::String("none");
    const bool simd = proc_.usingSimd.load();
    const auto& cpu = pssm::cpuFeatures();

    juce::StringArray l;
    l.add(juce::String(stText).paddedRight(' ', 8) + model);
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

    r.removeFromTop(10);
    auto row = r.removeFromTop(28);
    modelLabel_.setBounds(row.removeFromLeft(56));
    modelBox_.setBounds(row.removeFromLeft(280));
    row.removeFromLeft(24);
    headLabel_.setBounds(row.removeFromLeft(48));
    headBox_.setBounds(row.removeFromLeft(110));

    r.removeFromTop(12);
    keyboard_.setBounds(r);
    keyboard_.setKeyWidth((float)r.getWidth() / 52.f);  // 52 white keys across the whole instrument
}
