#include "PluginProcessor.h"

#include "PluginEditor.h"

static const char* kYears[] = {"2004", "2006", "2008", "2009", "2011", "2013", "2014", "2015", "2017", "2018"};

juce::AudioProcessorValueTreeState::ParameterLayout PianoProcessor::createLayout() {
    using juce::NormalisableRange;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    int ver = 1;
    auto f = [&](const char* id, const char* name, float lo, float hi, float def, float skewMid = -1.f, float step = 0.0001f) {
        NormalisableRange<float> r(lo, hi, step);
        if (skewMid > 0.f) r.setSkewForCentre(skewMid);
        l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{id, ver}, name, r, def));
    };
    f("master", "Master Volume", 0.f, 1.5f, 1.f, -1.f, 0.001f);
    l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"head", ver}, "Recording Year (MAESTRO head)", juce::StringArray(kYears, 10), 3));
    // source mix
    f("ssm", "Piano-SSM Level", 0.f, 1.5f, 1.f);
    f("add", "Inharmonic Additive Level", 0.f, 1.5f, 0.f);
    f("res", "Resonance Layer Level", 0.f, 1.5f, 0.f);
    // additive layer
    f("inharm", "Inharmonicity B", 0.f, 0.02f, 0.0004f, 0.002f, 0.00001f);
    l.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{"partials", ver}, "Partial Count", 1, 32, 12));
    f("bright", "Brightness", 0.f, 1.f, 0.5f);
    f("thick", "Thickness", 0.f, 1.f, 0.5f);
    f("hard", "Hammer Hardness", 0.f, 1.f, 0.5f);
    f("decay", "String Decay (s)", 0.3f, 30.f, 6.f, 5.f, 0.01f);
    f("attack", "Attack (ms)", 0.5f, 100.f, 2.f, 8.f, 0.1f);
    f("release", "Release Tail (ms)", 20.f, 3000.f, 250.f, 300.f, 1.f);
    f("hammer", "Hammer Transient", 0.f, 1.f, 0.2f);
    f("noise", "Noise Component", 0.f, 0.3f, 0.02f);
    f("detune", "Detune (cents)", -100.f, 100.f, 0.f, -1.f, 0.01f);
    f("beat", "Beating (Hz)", 0.f, 5.f, 0.4f);
    f("morph", "Experimental Morph", 0.f, 1.f, 0.f);
    f("width", "Stereo Width", 0.f, 1.f, 0.4f);
    // resonance
    f("lowres", "Low Resonance", 0.f, 1.5f, 0.3f);
    f("highres", "High Resonance", 0.f, 1.5f, 0.2f);
    f("strres", "String Resonance", 0.f, 1.5f, 0.3f);
    // per-partial controls (first 16 partials)
    for (int i = 1; i <= kEditablePartials; ++i) {
        const juce::String n(i);
        l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"ratio" + n, ver}, "Partial " + n + " Ratio (0=auto)", NormalisableRange<float>(0.f, 40.f, 0.001f), 0.f));
        l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"pamp" + n, ver}, "Partial " + n + " Amplitude", NormalisableRange<float>(0.f, 2.f, 0.001f), 1.f));
        l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"pphase" + n, ver}, "Partial " + n + " Phase", NormalisableRange<float>(0.f, 6.2831853f, 0.001f), 0.f));
        l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"pdet" + n, ver}, "Partial " + n + " Detune (cents)", NormalisableRange<float>(-100.f, 100.f, 0.01f), 0.f));
    }
    return l;
}

void PianoProcessor::bindHybrid() {
    auto bind = [&](const char* id, std::atomic<float>& dst) { hybridBindings_.push_back({apvts.getRawParameterValue(id), &dst}); };
    bind("ssm", hybrid_.ssmLevel); bind("add", hybrid_.additiveLevel); bind("res", hybrid_.resonanceLevel);
    bind("inharm", hybrid_.inharmonicity); bind("bright", hybrid_.brightness); bind("thick", hybrid_.thickness);
    bind("hard", hybrid_.hardness); bind("decay", hybrid_.decaySeconds); bind("attack", hybrid_.attackMs);
    bind("release", hybrid_.releaseMs); bind("hammer", hybrid_.hammer); bind("noise", hybrid_.noise);
    bind("detune", hybrid_.detuneCentsAll); bind("beat", hybrid_.beatingHz); bind("morph", hybrid_.morph);
    bind("width", hybrid_.width); bind("lowres", hybrid_.lowRes); bind("highres", hybrid_.highRes); bind("strres", hybrid_.stringRes);
    for (int i = 1; i <= kEditablePartials; ++i) {
        const juce::String n(i);
        bind(("ratio" + n).toRawUTF8(), hybrid_.ratio[i - 1]);
        bind(("pamp" + n).toRawUTF8(), hybrid_.amp[i - 1]);
        bind(("pphase" + n).toRawUTF8(), hybrid_.phase[i - 1]);
        bind(("pdet" + n).toRawUTF8(), hybrid_.detuneCents[i - 1]);
    }
    partialsParam_ = apvts.getRawParameterValue("partials");
}

void PianoProcessor::syncHybrid() {
    for (const auto& b : hybridBindings_) b.dst->store(b.src->load(std::memory_order_relaxed), std::memory_order_relaxed);
    hybrid_.partials.store(static_cast<int>(partialsParam_->load(std::memory_order_relaxed) + 0.5f), std::memory_order_relaxed);
}

const std::vector<PianoProcessor::FactoryPreset>& PianoProcessor::factoryPresets() {
    static const std::vector<FactoryPreset> p = {
        {"Piano-SSM Pure", {{"ssm", 1.f}, {"add", 0.f}, {"res", 0.f}}},
        {"Concert Hybrid", {{"ssm", 1.f}, {"add", 0.22f}, {"res", 0.6f}, {"inharm", 0.0004f}, {"bright", 0.5f}, {"hammer", 0.15f}, {"width", 0.5f}}},
        {"Bright Upright", {{"ssm", 0.8f}, {"add", 0.45f}, {"res", 0.4f}, {"inharm", 0.0009f}, {"bright", 0.8f}, {"hard", 0.8f}, {"hammer", 0.35f}, {"decay", 3.5f}}},
        {"Felt Piano", {{"ssm", 0.9f}, {"add", 0.3f}, {"res", 0.5f}, {"bright", 0.2f}, {"hard", 0.15f}, {"hammer", 0.08f}, {"thick", 0.8f}, {"attack", 8.f}}},
        {"Glass Bell Morph", {{"ssm", 0.35f}, {"add", 0.9f}, {"res", 0.7f}, {"inharm", 0.003f}, {"morph", 0.8f}, {"bright", 0.75f}, {"decay", 12.f}, {"beat", 1.2f}, {"width", 0.8f}}},
        {"Inharmonic Lab", {{"ssm", 0.5f}, {"add", 0.7f}, {"res", 0.3f}, {"inharm", 0.006f}, {"beat", 2.5f}, {"detune", 8.f}, {"partials", 20.f}, {"decay", 8.f}}},
    };
    return p;
}

void PianoProcessor::setCurrentProgram(int i) {
    const auto& ps = factoryPresets();
    if (i < 0 || i >= static_cast<int>(ps.size())) return;
    // defaults first so a preset always defines the full sound, then its own values
    for (auto* param : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*>(param)) {
            const juce::String id = rp->paramID;
            if (id == "master" || id == "head") continue;
            rp->setValueNotifyingHost(rp->getDefaultValue());
        }
    for (const auto& kv : ps[(size_t)i].values)
        if (auto* rp = apvts.getParameter(kv.first)) rp->setValueNotifyingHost(rp->convertTo0to1(kv.second));
    currentProgram_ = i;
    presetName_ = ps[(size_t)i].name;
}

juce::File PianoProcessor::defaultRecordingDirectory() const {
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("PianoSynth").getChildFile("Recordings");
}

bool PianoProcessor::startRecording(const juce::File& file, int bits, juce::String& error) {
    if (isRecording()) { error = "already recording"; return false; }
    if (bits != 16 && bits != 24) { error = "bit depth must be 16 or 24"; return false; }
    if (hostRate_ <= 0.0) { error = "audio engine not prepared"; return false; }
    file.getParentDirectory().createDirectory();
    file.deleteFile();
    auto stream = std::make_unique<juce::FileOutputStream>(file);
    if (!stream->openedOk()) { error = "cannot open " + file.getFullPathName(); return false; }
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w(wav.createWriterFor(stream.get(), hostRate_, 2u, bits, {}, 0));
    if (!w) { error = "cannot create WAV writer"; return false; }
    stream.release();  // owned by the writer now
    if (!writerThread_.isThreadRunning()) writerThread_.startThread(juce::Thread::Priority::normal);
    recordedSamples_.store(0);
    recordDropped_.store(0);
    recordFile_ = file;
    writer_ = std::make_unique<juce::AudioFormatWriter::ThreadedWriter>(w.release(), writerThread_, 1 << 17);
    activeWriter_.store(writer_.get(), std::memory_order_seq_cst);
    return true;
}

void PianoProcessor::stopRecording() {
    activeWriter_.store(nullptr, std::memory_order_seq_cst);
    while (recBusy_.load(std::memory_order_seq_cst)) juce::Thread::sleep(1);  // audio thread left the writer
    writer_.reset();                                                          // flushes the FIFO and closes the file
}

const juce::String PianoProcessor::getProgramName(int i) {
    const auto& ps = factoryPresets();
    return i >= 0 && i < static_cast<int>(ps.size()) ? juce::String(ps[(size_t)i].name) : juce::String();
}

juce::File PianoProcessor::userPresetDirectory() const {
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("PianoSynth").getChildFile("Presets");
}

bool PianoProcessor::saveUserPreset(const juce::File& f) {
    auto state = apvts.copyState();
    state.setProperty("presetName", f.getFileNameWithoutExtension(), nullptr);
    if (auto xml = state.createXml()) {
        f.getParentDirectory().createDirectory();
        if (xml->writeTo(f)) { presetName_ = f.getFileNameWithoutExtension(); return true; }
    }
    return false;
}

bool PianoProcessor::loadUserPreset(const juce::File& f) {
    if (auto xml = juce::XmlDocument::parse(f)) {
        auto state = juce::ValueTree::fromXml(*xml);
        if (!state.isValid()) return false;
        // apply each stored value through the parameter itself (host notified, audio sees it on the next block)
        int applied = 0;
        for (int i = 0; i < state.getNumChildren(); ++i) {
            const auto c = state.getChild(i);
            if (!c.hasProperty("id") || !c.hasProperty("value")) continue;
            if (auto* rp = apvts.getParameter(c["id"].toString())) {
                rp->setValueNotifyingHost(rp->convertTo0to1((float)(double)c["value"]));
                ++applied;
            }
        }
        if (applied == 0) return false;
        presetName_ = f.getFileNameWithoutExtension();
        return true;
    }
    return false;
}

PianoProcessor::PianoProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMS", createLayout()) {
    masterParam_ = apvts.getRawParameterValue("master");
    headParam_ = apvts.getRawParameterValue("head");
    bindHybrid();
    kernel_ = pssm::cpuFeatures().usable() ? pssm::Kernel::AVX2FMA3 : pssm::Kernel::Scalar;
    usingSimd = kernel_ == pssm::Kernel::AVX2FMA3;
    modelsDir_ = findModelsDirectory();
    scanModels();
}

PianoProcessor::~PianoProcessor() { stopRecording(); writerThread_.stopThread(2000); }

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
    syncHybrid();
    e.synth.setHybridParams(&hybrid_);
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
    monoR_.allocate((size_t)monoCapacity_, true);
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

    syncHybrid();
    masterGain_.setTargetValue(masterParam_->load());
    float* ch0 = buffer.getWritePointer(0);
    float* ch1 = numCh > 1 ? buffer.getWritePointer(1) : nullptr;
    int done = 0, ei = 0;
    while (done < n) {
        const int c = juce::jmin(monoCapacity_, n - done);
        const int es = ei;
        while (ei < ne && events_[(size_t)ei].sampleOffset < done + c) {
            events_[(size_t)ei].sampleOffset -= done;
            ++ei;
        }
        synth.process(mono_.get(), c, events_.data() + es, ei - es, monoR_.get());
        for (int i = 0; i < c; ++i) {
            const float g = masterGain_.getNextValue();
            float l = mono_[i] * g, r = monoR_[i] * g;
            if (!std::isfinite(l)) l = 0.f;
            if (!std::isfinite(r)) r = 0.f;
            if (ch1) { ch0[done + i] = l; ch1[done + i] = r; }
            else ch0[done + i] = 0.5f * (l + r);
        }
        done += c;
    }
    for (int ch = 2; ch < numCh; ++ch) buffer.copyFrom(ch, 0, buffer, 0, 0, n);
    recBusy_.store(true, std::memory_order_seq_cst);
    if (auto* w = activeWriter_.load(std::memory_order_seq_cst)) {
        const float* chans[2] = {ch0, ch1 ? ch1 : ch0};
        if (w->write(chans, n)) recordedSamples_.fetch_add(n, std::memory_order_relaxed);
        else recordDropped_.fetch_add(1, std::memory_order_relaxed);
    }
    recBusy_.store(false, std::memory_order_seq_cst);
    {
        bool su = false, so = false, sf = false;
        for (int c = 0; c < 16; ++c) { su |= synth.midi().sustainPedal(c); so |= synth.midi().sostenutoPedal(c); sf |= synth.midi().softPedal(c); }
        sustainDown.store(su, std::memory_order_relaxed);
        sostenutoDown.store(so, std::memory_order_relaxed);
        softDown.store(sf, std::memory_order_relaxed);
    }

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
