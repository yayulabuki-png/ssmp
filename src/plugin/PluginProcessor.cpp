#include "PluginProcessor.h"

#include "PluginEditor.h"

static const char* kYears[] = {"2004", "2006", "2008", "2009", "2011", "2013", "2014", "2015", "2017", "2018"};

juce::AudioProcessorValueTreeState::ParameterLayout PianoProcessor::createLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"master", 1}, "Master Volume",
        juce::NormalisableRange<float>(0.f, 1.5f, 0.001f), 1.0f));
    l.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"head", 1}, "Recording Year (MAESTRO head)", juce::StringArray(kYears, 10), 3));
    return l;
}

PianoProcessor::PianoProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMS", createLayout()) {
    masterParam_ = apvts.getRawParameterValue("master");
    headParam_ = apvts.getRawParameterValue("head");
    kernel_ = pssm::cpuFeatures().usable() ? pssm::Kernel::AVX2FMA3 : pssm::Kernel::Scalar;
    usingSimd = kernel_ == pssm::Kernel::AVX2FMA3;
    modelsDir_ = findModelsDirectory();
    scanModels();
}

PianoProcessor::~PianoProcessor() = default;

// Models are located relative to the real location of this binary, never the working directory:
//   Standalone:  <dir of PianoSynth.exe>/models
//   VST3:        PianoSynth.vst3/Contents/Resources/models   (binary is in Contents/x86_64-win/)
juce::File PianoProcessor::findModelsDirectory() {
    const juce::File exe = juce::File::getSpecialLocation(juce::File::currentExecutableFile);
    const juce::File candidates[] = {
        exe.getSiblingFile("models"),
        exe.getParentDirectory().getSiblingFile("Resources").getChildFile("models"),
        exe.getParentDirectory().getChildFile("Resources").getChildFile("models"),
    };
    for (const auto& c : candidates)
        if (c.isDirectory()) return c;
    return candidates[0];
}

void PianoProcessor::scanModels() {
    models_.clear();
    auto files = modelsDir_.findChildFiles(juce::File::findFiles, false, "*.ssmw");
    files.sort();
    for (const auto& f : files) {
        ModelInfo mi;
        mi.file = f;
        mi.name = f.getFileNameWithoutExtension();
        mi.sampleRate = mi.name.contains("_44100") ? 44100 : mi.name.contains("_24000") ? 24000 : mi.name.contains("_16000") ? 16000 : 0;
        models_.push_back(mi);
    }
}

int PianoProcessor::pickDefaultModel(double hostRate) const {
    // default: Piano-SSM XL at the host rate (44.1 kHz is the primary target)
    int best = -1;
    for (int i = 0; i < static_cast<int>(models_.size()); ++i) {
        if (models_[(size_t)i].sampleRate != static_cast<int>(hostRate + 0.5)) continue;
        if (models_[(size_t)i].name.contains("_XL_")) return i;
        if (best < 0) best = i;
    }
    return best;
}

bool PianoProcessor::loadInto(int slot, int modelIndex) {
    Engine& e = engines_[(size_t)slot];
    e.ready = false;
    std::string err;
    if (!pssm::Model::load(models_[(size_t)modelIndex].file.getFullPathName().toStdString(), e.model, err)) {
        errorText = juce::String(err);
        return false;
    }
    if (!e.synth.prepare(&e.model, kernel_)) {
        errorText = "engine init failed";
        return false;
    }
    e.modelIndex = modelIndex;
    e.ready = true;
    return true;
}

bool PianoProcessor::selectModel(int index) {
    juce::ScopedLock sl(loadLock_);
    if (index < 0 || index >= static_cast<int>(models_.size())) {
        errorText = "no model files in " + modelsDir_.getFullPathName();
        status = static_cast<int>(Status::Error);
        return false;
    }
    if (models_[(size_t)index].sampleRate != static_cast<int>(hostRate_ + 0.5)) {
        errorText = "model is " + juce::String(models_[(size_t)index].sampleRate) + " Hz, host runs " + juce::String(hostRate_, 0) + " Hz";
        status = static_cast<int>(Status::Error);
        selectedModel_ = index;
        active_.store(-1, std::memory_order_release);
        return false;
    }
    status = static_cast<int>(Status::Loading);
    const int cur = active_.load(std::memory_order_acquire);
    const int slot = cur == 1 ? 0 : 1;
    // never touch a slot the audio thread may still be inside
    for (int i = 0; i < 2000 && inUse_.load(std::memory_order_seq_cst) == slot; ++i) juce::Thread::sleep(1);
    if (!loadInto(slot, index)) {
        status = static_cast<int>(Status::Error);
        return false;
    }
    engines_[(size_t)slot].synth.setHead(static_cast<int>(headParam_->load()));
    selectedModel_ = index;
    errorText.clear();
    engineSampleRate = engines_[(size_t)slot].model.sampleRate;
    active_.store(slot, std::memory_order_seq_cst);
    status = static_cast<int>(Status::Ready);
    return true;
}

void PianoProcessor::requestMidiReset() {
    keyboardState.allNotesOff(0);
    midiReset_.store(true, std::memory_order_release);
}

void PianoProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    hostRate_ = sampleRate;
    hostBlockSize = samplesPerBlock;
    monoCapacity_ = juce::jmax(samplesPerBlock, 8192);
    mono_.allocate((size_t)monoCapacity_, true);
    masterGain_.reset(sampleRate, 0.02);
    masterGain_.setCurrentAndTargetValue(masterParam_->load());
    // (re)load for the host sample rate; this runs on the message/prepare thread, not inside processBlock
    int idx = selectedModel_ >= 0 && selectedModel_ < static_cast<int>(models_.size()) &&
                      models_[(size_t)selectedModel_].sampleRate == static_cast<int>(sampleRate + 0.5)
                  ? selectedModel_
                  : pickDefaultModel(sampleRate);
    if (idx < 0) {
        errorText = models_.empty() ? "no model files in " + modelsDir_.getFullPathName()
                                    : "no model for " + juce::String(sampleRate, 0) + " Hz (supported: 16000, 24000, 44100)";
        status = static_cast<int>(Status::Error);
        active_.store(-1, std::memory_order_release);
        return;
    }
    selectModel(idx);
}

bool PianoProcessor::isBusesLayoutSupported(const BusesLayout& l) const {
    const auto out = l.getMainOutputChannelSet();
    return l.getMainInputChannelSet().isDisabled() && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void PianoProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    const juce::int64 t0 = juce::Time::getHighResolutionTicks();
    const int n = buffer.getNumSamples();
    const int numCh = buffer.getNumChannels();

    keyboardState.processNextMidiBuffer(midi, 0, n, true);  // virtual keyboard -> same MIDI path as a real device

    // pick the engine for this block; publish it in inUse_ so the message thread never rewrites it underneath us
    int slot = active_.load(std::memory_order_seq_cst);
    inUse_.store(slot, std::memory_order_seq_cst);
    const int again = active_.load(std::memory_order_seq_cst);
    if (again != slot) { slot = again; inUse_.store(slot, std::memory_order_seq_cst); }

    if (slot < 0 || !engines_[(size_t)slot].ready || n > monoCapacity_ * 64) {
        buffer.clear();
        inUse_.store(-1, std::memory_order_seq_cst);
        return;
    }
    Engine& eng = engines_[(size_t)slot];
    pssm::Synth& synth = eng.synth;

    if (midiReset_.exchange(false, std::memory_order_acquire)) synth.resetMidi();
    synth.setHead(static_cast<int>(headParam_->load()));

    int ne = 0;
    for (const auto meta : midi) {
        const auto msg = meta.getMessage();
        const auto* d = msg.getRawData();
        const int size = msg.getRawDataSize();
        if (size < 1 || size > 3 || d[0] < 0x80 || d[0] >= 0xF0 || ne >= kMaxEvents) continue;
        events_[(size_t)ne++] = {meta.samplePosition, d[0], size > 1 ? d[1] : uint8_t(0), size > 2 ? d[2] : uint8_t(0)};
        if (msg.isNoteOn()) { lastNote.store(msg.getNoteNumber()); lastVelocity.store(msg.getVelocity()); }
    }

    masterGain_.setTargetValue(masterParam_->load());
    float* ch0 = buffer.getWritePointer(0);
    int done = 0, ei = 0;
    while (done < n) {
        const int c = juce::jmin(monoCapacity_, n - done);
        const int es = ei;
        while (ei < ne && events_[(size_t)ei].sampleOffset < done + c) {
            events_[(size_t)ei].sampleOffset -= done;
            ++ei;
        }
        synth.process(mono_.get(), c, events_.data() + es, ei - es);
        for (int i = 0; i < c; ++i) {
            float v = mono_[i] * masterGain_.getNextValue();
            if (!std::isfinite(v)) v = 0.f;
            ch0[done + i] = v;
        }
        done += c;
    }
    for (int ch = 1; ch < numCh; ++ch) buffer.copyFrom(ch, 0, buffer, 0, 0, n);

    activeKeys.store(synth.midi().activeKeys(), std::memory_order_relaxed);

    const double ms = juce::Time::highResolutionTicksToSeconds(juce::Time::getHighResolutionTicks() - t0) * 1000.0;
    const double deadline = 1000.0 * n / hostRate_;
    cpuSmoothed_ = 0.9f * cpuSmoothed_ + 0.1f * static_cast<float>(ms / deadline);
    cpuLoad.store(cpuSmoothed_, std::memory_order_relaxed);
    lastBlockMs.store(static_cast<float>(ms), std::memory_order_relaxed);
    if (ms > maxBlockMs.load(std::memory_order_relaxed)) maxBlockMs.store(static_cast<float>(ms), std::memory_order_relaxed);
    if (ms > deadline) underruns.fetch_add(1, std::memory_order_relaxed);
    inUse_.store(-1, std::memory_order_seq_cst);
}

void PianoProcessor::getStateInformation(juce::MemoryBlock& dest) {
    auto state = apvts.copyState();
    if (selectedModel_ >= 0 && selectedModel_ < static_cast<int>(models_.size()))
        state.setProperty("model", models_[(size_t)selectedModel_].name, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, dest);
}

void PianoProcessor::setStateInformation(const void* data, int size) {
    if (auto xml = getXmlFromBinary(data, size)) {
        auto state = juce::ValueTree::fromXml(*xml);
        if (!state.isValid()) return;
        const juce::String model = state.getProperty("model").toString();
        apvts.replaceState(state);
        for (int i = 0; i < static_cast<int>(models_.size()); ++i)
            if (models_[(size_t)i].name == model && models_[(size_t)i].sampleRate == static_cast<int>(hostRate_ + 0.5)) {
                selectModel(i);
                break;
            }
    }
}

juce::AudioProcessorEditor* PianoProcessor::createEditor() { return new PianoEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PianoProcessor(); }
