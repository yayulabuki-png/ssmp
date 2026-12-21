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
    int getNumPrograms() override { return static_cast<int>(factoryPresets().size()); }
    int getCurrentProgram() override { return currentProgram_; }
    void setCurrentProgram(int) override;
    const juce::String getProgramName(int i) override;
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

    // ---- presets ----
    struct FactoryPreset { const char* name; std::vector<std::pair<const char*, float>> values; };
    static const std::vector<FactoryPreset>& factoryPresets();
    juce::File userPresetDirectory() const;
    bool saveUserPreset(const juce::File& f);
    bool loadUserPreset(const juce::File& f);
    juce::String presetName() const { return presetName_; }
    static constexpr int kEditablePartials = 16;

    // ---- WAV recording (post master volume, 16 or 24 bit PCM) ----
    // start/stop run on the message thread; the audio thread only pushes samples into a lock-free FIFO that a
    // background thread drains to disk.
    bool startRecording(const juce::File& file, int bitsPerSample, juce::String& error);
    void stopRecording();
    bool isRecording() const { return activeWriter_.load() != nullptr; }
    double recordedSeconds() const { return hostRate_ > 0 ? (double)recordedSamples_.load() / hostRate_ : 0.0; }
    int recordDroppedBlocks() const { return recordDropped_.load(); }
    juce::File recordingFile() const { return recordFile_; }
    juce::File defaultRecordingDirectory() const;

    // pedal state for the MIDI tab (any channel)
    std::atomic<bool> sustainDown{false}, sostenutoDown{false}, softDown{false};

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
    pssm::HybridParams hybrid_;
    struct HybridBinding { std::atomic<float>* src; std::atomic<float>* dst; };
    std::vector<HybridBinding> hybridBindings_;
    std::atomic<float>* partialsParam_ = nullptr;
    void bindHybrid();
    void syncHybrid();
    int currentProgram_ = 0;
    juce::String presetName_ = "Piano-SSM Pure";
    juce::HeapBlock<float> monoR_;
    float cpuSmoothed_ = 0.f;

    juce::TimeSliceThread writerThread_{"PianoSynth WAV writer"};
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> writer_;
    std::atomic<juce::AudioFormatWriter::ThreadedWriter*> activeWriter_{nullptr};
    std::atomic<bool> recBusy_{false};
    std::atomic<juce::int64> recordedSamples_{0};
    std::atomic<int> recordDropped_{0};
    juce::File recordFile_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PianoProcessor)
};
