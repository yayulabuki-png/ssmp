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

static void setParam(PianoProcessor& p, const char* id, float v) {
    auto* par = p.apvts.getParameter(id);
    par->setValueNotifyingHost(par->convertTo0to1(v));
}
static float getParam(PianoProcessor& p, const char* id) { return p.apvts.getRawParameterValue(id)->load(); }

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI init;
    PianoProcessor p;
    if (argc >= 3 && juce::String(argv[1]) == "--export-presets") {  // used by CI to ship the factory presets as files
        const juce::File dir(argv[2]);
        int n = 0;
        for (int i = 0; i < p.getNumPrograms(); ++i) {
            p.setCurrentProgram(i);
            if (p.saveUserPreset(dir.getChildFile(juce::String(p.getProgramName(i)).replace(" ", "_") + ".pssmpreset"))) ++n;
        }
        std::printf("exported %d presets to %s\n", n, dir.getFullPathName().toRawUTF8());
        return n == p.getNumPrograms() ? 0 : 1;
    }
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

    // ---- hybrid parameters reach the engine; stereo output
    setParam(p, "add", 1.0f); setParam(p, "res", 0.6f); setParam(p, "width", 1.0f); setParam(p, "partials", 16.f);
    setParam(p, "inharm", 0.002f); setParam(p, "ratio3", 2.5f);
    mb.addEvent(juce::MidiMessage::allNotesOff(1), 0);
    run(p, buf, mb, 4);
    mb.addEvent(juce::MidiMessage::noteOn(1, 40, (juce::uint8)100), 0);
    mb.addEvent(juce::MidiMessage::noteOn(1, 90, (juce::uint8)100), 0);
    run(p, buf, mb, 120);
    double dLR = 0;
    for (int i = 0; i < 256; ++i) dLR += std::fabs(buf.getSample(0, i) - buf.getSample(1, i));
    check("hybrid.stereo_differs_with_additive_layer", dLR > 1e-4 && rms(buf, finite) > 1e-4 && finite, juce::String(dLR, 5));
    setParam(p, "add", 0.f); setParam(p, "res", 0.f);
    p.requestMidiReset();
    run(p, buf, mb, 600);  // let additive/resonance tails die out (release 250 ms, resonators)
    mb.addEvent(juce::MidiMessage::noteOn(1, 40, (juce::uint8)100), 0);
    mb.addEvent(juce::MidiMessage::noteOn(1, 90, (juce::uint8)100), 0);
    run(p, buf, mb, 60);
    dLR = 0;
    for (int i = 0; i < 256; ++i) dLR += std::fabs(buf.getSample(0, i) - buf.getSample(1, i));
    check("hybrid.pure_ssm_is_centered", dLR < 1e-6, juce::String(dLR, 8));
    p.requestMidiReset();
    run(p, buf, mb, 2);

    // ---- presets: factory and user files
    check("preset.factory_count", p.getNumPrograms() >= 5, juce::String(p.getNumPrograms()));
    p.setCurrentProgram(4);  // Glass Bell Morph
    check("preset.factory_applies_values", std::fabs(getParam(p, "morph") - 0.8f) < 1e-3f && std::fabs(getParam(p, "add") - 0.9f) < 1e-3f && std::fabs(getParam(p, "ratio3")) < 1e-6f,
          juce::String(getParam(p, "morph"), 3) + " / " + juce::String(getParam(p, "add"), 3));
    setParam(p, "bright", 0.91f);
    setParam(p, "pamp5", 0.33f);
    const auto tmp = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("pssm_smoke_" + juce::String(juce::Time::currentTimeMillis()));
    tmp.createDirectory();
    const auto pf = tmp.getChildFile("RoundTrip.pssmpreset");
    check("preset.user_save", p.saveUserPreset(pf) && pf.existsAsFile());
    setParam(p, "bright", 0.1f);
    setParam(p, "pamp5", 1.0f);
    check("preset.user_load_restores", p.loadUserPreset(pf) && std::fabs(getParam(p, "bright") - 0.91f) < 1e-3f && std::fabs(getParam(p, "pamp5") - 0.33f) < 1e-3f,
          juce::String(getParam(p, "bright"), 3));
    p.setCurrentProgram(1);

    // ---- WAV recording, 16 and 24 bit, content verified against what the processor produced
    for (int bits : {16, 24}) {
        const auto wav = tmp.getChildFile("rec" + juce::String(bits) + ".wav");
        juce::String err;
        const int blocks = 80;
        const bool started = p.startRecording(wav, bits, err);
        juce::AudioBuffer<float> all(2, blocks * 256);
        mb.addEvent(juce::MidiMessage::noteOn(1, 64, (juce::uint8)110), 0);
        for (int b = 0; b < blocks; ++b) {
            p.processBlock(buf, mb);
            mb.clear();
            for (int c = 0; c < 2; ++c) all.copyFrom(c, b * 256, buf, c, 0, 256);
        }
        const bool wasRec = p.isRecording();
        p.stopRecording();
        check(("record.start_" + juce::String(bits) + "bit").toRawUTF8(), started && wasRec && !p.isRecording(), err);
        juce::WavAudioFormat fmt;
        std::unique_ptr<juce::AudioFormatReader> rd(fmt.createReaderFor(wav.createInputStream().release(), true));
        bool ok = rd != nullptr;
        double maxErr = 0, peak = 0;
        if (ok) {
            ok = rd->bitsPerSample == (unsigned)bits && rd->numChannels == 2 && (int)rd->sampleRate == 44100 && rd->lengthInSamples == (juce::int64)blocks * 256;
            juce::AudioBuffer<float> back(2, (int)rd->lengthInSamples);
            rd->read(&back, 0, (int)rd->lengthInSamples, 0, true, true);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < back.getNumSamples(); ++i) {
                    maxErr = juce::jmax(maxErr, (double)std::fabs(back.getSample(c, i) - juce::jlimit(-1.f, 1.f, all.getSample(c, i))));
                    peak = juce::jmax(peak, (double)std::fabs(back.getSample(c, i)));
                }
        }
        const double tol = bits == 16 ? 1.0 / 32768.0 : 1.0 / 8388608.0 * 2.0;
        check(("record.wav_" + juce::String(bits) + "bit_valid_and_matches").toRawUTF8(), ok && peak > 1e-3 && maxErr <= tol,
              "bits=" + juce::String(rd ? (int)rd->bitsPerSample : -1) + " len=" + juce::String(rd ? (juce::int64)rd->lengthInSamples : -1) +
              " peak=" + juce::String(peak, 4) + " maxErr=" + juce::String(maxErr, 9));
        p.requestMidiReset();
        run(p, buf, mb, 2);
    }
    {
        juce::String err;
        check("record.rejects_bad_bit_depth", !p.startRecording(tmp.getChildFile("bad.wav"), 32, err) && err.isNotEmpty());
    }
    tmp.deleteRecursively();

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
