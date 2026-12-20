#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include <array>
#include <atomic>
#include <memory>
#include <vector>

#include "cpu_features.h"
#include "synth.h"

// The audio/MIDI side shared by Standalone and VST3. All DSP lives in pssm::Synth (src/core); this class only
// adapts it to JUCE: model discovery relative to the binary, lock-free model hot-swap, MIDI conversion,
// master volume and the numbers the LCD displays.
class PianoProcessor : public juce::AudioProcessor {
public:
    struct ModelInfo {
        juce::String name;   // e.g. PianoSSM_XL_MH_maestro_all_44100
        juce::File file;
        int sampleRate = 0;
    };

    PianoProcessor();
    ~PianoProcessor() override;

    // AudioProcessor
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "PianoSynth"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    // ---- message-thread API (GUI) ----
    const std::vector<ModelInfo>& models() const { return models_; }
    int selectedModel() const { return selectedModel_; }
    bool selectModel(int index);   // loads off the audio thread, then swaps atomically
    juce::File modelsDirectory() const { return modelsDir_; }
    void requestMidiReset();       // GUI "MIDI RESET": keys + pedals only, tails keep decaying

    // ---- live status for the LCD (written by the audio thread) ----
    enum class Status { Loading, Ready, Error };
    std::atomic<int> status{static_cast<int>(Status::Loading)};
    std::atomic<int> activeKeys{0};
    std::atomic<int> lastNote{-1};
    std::atomic<int> lastVelocity{0};
    std::atomic<float> cpuLoad{0.f};      // 0..1 of the buffer deadline, smoothed
    std::atomic<float> lastBlockMs{0.f};
    std::atomic<float> maxBlockMs{0.f};
    std::atomic<int> underruns{0};
    std::atomic<int> hostBlockSize{0};
    std::atomic<int> engineSampleRate{0};
    std::atomic<bool> usingSimd{false};
    juce::String errorText;               // only touched on the message thread

    juce::MidiKeyboardState keyboardState;
    juce::AudioProcessorValueTreeState apvts;
    pssm::Kernel activeKernel() const { return kernel_; }

private:
    struct Engine {
        pssm::Model model;
        pssm::Synth synth;
        bool ready = false;
        int modelIndex = -1;
    };
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static juce::File findModelsDirectory();
    void scanModels();
    int pickDefaultModel(double hostRate) const;
    bool loadInto(int slot, int modelIndex);

    std::vector<ModelInfo> models_;
    juce::File modelsDir_;
    int selectedModel_ = -1;
    double hostRate_ = 44100.0;
    pssm::Kernel kernel_ = pssm::Kernel::Scalar;

    // Two engine slots. The audio thread uses engines_[active_]; the message thread only ever writes to the
    // other slot and only when the audio thread is not inside it (inUse_).
    std::array<Engine, 2> engines_;
    std::atomic<int> active_{-1};
    std::atomic<int> inUse_{-1};
    std::atomic<bool> midiReset_{false};
    juce::CriticalSection loadLock_;  // serialises message-thread loads only; never taken on the audio thread

    static constexpr int kMaxEvents = 1024;
    std::array<pssm::MidiEvent, kMaxEvents> events_{};
    juce::HeapBlock<float> mono_;
    int monoCapacity_ = 0;
    juce::SmoothedValue<float> masterGain_;
    std::atomic<float>* masterParam_ = nullptr;
    std::atomic<float>* headParam_ = nullptr;
    float cpuSmoothed_ = 0.f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PianoProcessor)
};
