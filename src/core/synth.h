#pragma once
#include "hybrid.h"
#include "midi_state.h"
#include "ssm_net.h"

namespace pssm {

struct MidiEvent {
    int sampleOffset = 0;  // position inside the current block, events must be sorted ascending
    uint8_t status = 0, data1 = 0, data2 = 0;
};

// Real-time safe synthesiser core shared by the Standalone app and the VST3 plug-in:
// MIDI events -> MidiState -> 88-channel input, latched once per control frame (zero-order hold,
// frameSamples audio samples per frame, integer phase counter that survives buffer boundaries) -> SsmNet.
class Synth {
public:
    bool prepare(const Model* model, Kernel kernel);
    void reset();                 // clears network state AND MIDI state
    void resetMidi() { midi_.reset(); }  // GUI MIDI RESET: keys/pedals only, tails keep decaying

    void setHead(int head) { head_ = head < 0 ? 0 : (head >= model_->nHeads ? model_->nHeads - 1 : head); }
    int head() const { return head_; }

    // Renders numSamples of audio (de-normalised: raw * std + mean). Events must be sorted by sampleOffset.
    // Never allocates, never locks.
    // With outR == nullptr: mono Piano-SSM only (bit-identical to before the hybrid layer existed).
    // With outR != nullptr and hybrid parameters set: stereo mix of Piano-SSM + additive + resonance layers.
    void process(float* out, int numSamples, const MidiEvent* events, int numEvents, float* outR = nullptr);

    void setHybridParams(const HybridParams* p);

    const MidiState& midi() const { return midi_; }
    const SsmNet& net() const { return net_; }
    SsmNet& net() { return net_; }
    int framePhase() const { return framePos_; }
    uint64_t framesProcessed() const { return frames_; }

private:
    const Model* model_ = nullptr;
    SsmNet net_;
    Hybrid hybrid_;
    const HybridParams* hybridParams_ = nullptr;
    MidiState midi_;
    int head_ = 3;  // MAESTRO 2009 head, the one used by the original demo script
    int framePos_ = 0;  // integer phase accumulator: samples already rendered in the current control frame
    uint64_t frames_ = 0;
    float u_[96] = {};
    float raw_[kMaxChunk] = {};
};

}  // namespace pssm
