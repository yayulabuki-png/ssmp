// Headless smoke test of the real JUCE processor used by BOTH Standalone and VST3:
// model discovery relative to the binary, model load, MIDI (incl. pedals and reset), master volume,
// model hot-swap and the unsupported-sample-rate error path.
#include <cmath>
#include <cstdio>

#include "PluginProcessor.h"

static int g_failed = 0;
static void check(const char* name, bool ok, const juce::String& detail = {}) {
    std::printf("[%s] %s  %s\n", ok ? " ok " : "FAIL", name, detail.toRawUTF8());
    if (!ok) ++g_failed;
}

static double rms(const juce::AudioBuffer<float>& b, bool& finite) {
    double s = 0;
    finite = true;
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i) {
            const float v = b.getSample(c, i);
            finite &= std::isfinite(v);
            s += double(v) * v;
        }
    return std::sqrt(s / (double(b.getNumChannels()) * b.getNumSamples()));
}

static void run(PianoProcessor& p, juce::AudioBuffer<float>& buf, juce::MidiBuffer& mb, int blocks) {
    for (int i = 0; i < blocks; ++i) {
        p.processBlock(buf, mb);
        mb.clear();
    }
}

int main() {
    juce::ScopedJuceInitialiser_GUI init;
    PianoProcessor p;
    p.setPlayConfigDetails(0, 2, 44100.0, 256);
    p.prepareToPlay(44100.0, 256);

    check("models.discovered_relative_to_binary", p.models().size() == 9,
          juce::String((int)p.models().size()) + " models in " + p.modelsDirectory().getFullPathName());
    check("model.ready_at_44100", p.status.load() == (int)PianoProcessor::Status::Ready,
          p.selectedModel() >= 0 ? p.models()[(size_t)p.selectedModel()].name : p.errorText);
    check("model.default_is_XL_44100", p.selectedModel() >= 0 && p.models()[(size_t)p.selectedModel()].name.contains("XL_MH_maestro_all_44100"));
    check("kernel.simd_selected", p.usingSimd.load() == pssm::cpuFeatures().usable(),
          juce::String(p.usingSimd.load() ? "AVX2+FMA3" : "scalar"));

    juce::AudioBuffer<float> buf(2, 256);
    juce::MidiBuffer mb;
    bool finite = true;

    // silence before any note
    buf.clear();
    run(p, buf, mb, 4);
    check("audio.idle_is_quiet", rms(buf, finite) < 0.01 && finite);

    // note on -> sound on both channels, identical
    mb.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), 10);
    run(p, buf, mb, 150);
    const double r = rms(buf, finite);
    bool same = true;
    for (int i = 0; i < 256; ++i) same &= buf.getSample(0, i) == buf.getSample(1, i);
    check("audio.note_produces_sound", r > 1e-4 && finite, juce::String(r, 5));
    check("audio.channels_identical", same);
    check("midi.active_keys_counted", p.activeKeys.load() == 1, juce::String(p.activeKeys.load()));
    check("midi.last_note_reported", p.lastNote.load() == 60 && p.lastVelocity.load() == 100);

    // sustain pedal keeps the key in the model input after note off
    mb.addEvent(juce::MidiMessage::controllerEvent(1, 64, 127), 0);
    mb.addEvent(juce::MidiMessage::noteOff(1, 60), 5);
    run(p, buf, mb, 4);
    check("midi.sustain_extends_note", p.activeKeys.load() == 1);
    mb.addEvent(juce::MidiMessage::controllerEvent(1, 64, 0), 0);
    run(p, buf, mb, 4);
    check("midi.sustain_release_ends_note", p.activeKeys.load() == 0);

    // sostenuto: key down at pedal press is held, a later key is not
    mb.addEvent(juce::MidiMessage::noteOn(1, 64, (juce::uint8)90), 0);
    run(p, buf, mb, 2);
    mb.addEvent(juce::MidiMessage::controllerEvent(1, 66, 127), 0);
    mb.addEvent(juce::MidiMessage::noteOff(1, 64), 1);
    run(p, buf, mb, 2);
    mb.addEvent(juce::MidiMessage::noteOn(1, 67, (juce::uint8)90), 0);
    mb.addEvent(juce::MidiMessage::noteOff(1, 67), 1);
    run(p, buf, mb, 2);
    check("midi.sostenuto_latches_only_pressed_keys", p.activeKeys.load() == 1, juce::String(p.activeKeys.load()));

    // GUI MIDI RESET clears keys and pedals
    mb.addEvent(juce::MidiMessage::controllerEvent(1, 64, 127), 0);
    mb.addEvent(juce::MidiMessage::noteOn(1, 72, (juce::uint8)90), 0);
    run(p, buf, mb, 2);
    p.requestMidiReset();
    run(p, buf, mb, 2);
    check("midi.reset_button_clears_state", p.activeKeys.load() == 0, juce::String(p.activeKeys.load()));

    // master volume reaches the output
    mb.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), 0);
    run(p, buf, mb, 100);
    const double full = rms(buf, finite);
    p.apvts.getParameter("master")->setValueNotifyingHost(p.apvts.getParameter("master")->convertTo0to1(0.5f));
    run(p, buf, mb, 40);
    const double half = rms(buf, finite);
    p.apvts.getParameter("master")->setValueNotifyingHost(0.f);
    run(p, buf, mb, 40);
    const double zero = rms(buf, finite);
    check("volume.scales_output", full > 1e-4 && half < full * 0.9 && zero < 1e-6, juce::String(full, 5) + " / " + juce::String(half, 5) + " / " + juce::String(zero, 7));
    p.apvts.getParameter("master")->setValueNotifyingHost(p.apvts.getParameter("master")->convertTo0to1(1.0f));

    // hot-swap to every other 44.1 kHz model while audio keeps running
    bool swapOk = true;
    int swaps = 0;
    for (int i = 0; i < (int)p.models().size(); ++i) {
        if (p.models()[(size_t)i].sampleRate != 44100) continue;
        swapOk &= p.selectModel(i);
        run(p, buf, mb, 20);
        swapOk &= p.status.load() == (int)PianoProcessor::Status::Ready;
        ++swaps;
    }
    check("model.hot_swap_44100_models", swapOk && swaps == 3, juce::String(swaps) + " swaps");

    // year head changes output
    auto* head = p.apvts.getParameter("head");
    head->setValueNotifyingHost(head->convertTo0to1(0.f));
    run(p, buf, mb, 60);
    juce::AudioBuffer<float> a(buf);
    head->setValueNotifyingHost(head->convertTo0to1(9.f));
    run(p, buf, mb, 60);
    double diff = 0;
    for (int i = 0; i < 256; ++i) diff += std::fabs(a.getSample(0, i) - buf.getSample(0, i));
    check("model.year_head_selectable", diff > 1e-6 && p.status.load() == (int)PianoProcessor::Status::Ready, juce::String(diff, 6));

    // other host rates with a native model (24 kHz) work, unsupported rates report an error instead of faking audio
    p.prepareToPlay(24000.0, 256);
    check("rate.24000_uses_24000_model", p.status.load() == (int)PianoProcessor::Status::Ready && p.engineSampleRate.load() == 24000);
    p.prepareToPlay(48000.0, 256);
    buf.clear();
    mb.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), 0);
    run(p, buf, mb, 5);
    check("rate.48000_reports_error_not_fake_audio", p.status.load() == (int)PianoProcessor::Status::Error && rms(buf, finite) == 0.0, p.errorText);

    std::printf("\n%d failed\n", g_failed);
    return g_failed ? 1 : 0;
}
