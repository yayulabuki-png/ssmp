#include "synth.h"

#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#include <xmmintrin.h>
#define PSSM_X86 1
#endif

namespace pssm {

namespace {
// Flush-to-zero / denormals-are-zero for the duration of a process() call (restored afterwards).
struct DenormalGuard {
#ifdef PSSM_X86
    unsigned saved;
    DenormalGuard() : saved(_mm_getcsr()) { _mm_setcsr(saved | 0x8040u); }
    ~DenormalGuard() { _mm_setcsr(saved); }
#endif
};
}  // namespace

bool Synth::prepare(const Model* model, Kernel kernel) {
    model_ = model;
    if (!net_.init(model, kernel)) return false;
    if (head_ >= model->nHeads) head_ = model->nHeads - 1;
    if (hybridParams_) hybrid_.prepare(model->sampleRate, hybridParams_);
    reset();
    return true;
}

void Synth::reset() {
    net_.reset();
    midi_.reset();
    if (hybridParams_) hybrid_.reset();
    framePos_ = 0;
    frames_ = 0;
}

void Synth::setHybridParams(const HybridParams* p) {
    hybridParams_ = p;
    if (p && model_) hybrid_.prepare(model_->sampleRate, p);
}

void Synth::process(float* out, int numSamples, const MidiEvent* events, int numEvents, float* outR) {
    DenormalGuard guard;
    const int frame = model_->frameSamples;
    const float mean = model_->audioMean, stdv = model_->audioStd;
    const bool hybridOn = outR != nullptr && hybridParams_ != nullptr;
    int pos = 0, ei = 0;
    while (pos < numSamples) {
        if (framePos_ == 0) {
            // control-frame boundary: everything that happened up to this sample is visible to the model
            while (ei < numEvents && events[ei].sampleOffset <= pos) {
                midi_.handleMessage(events[ei].status, events[ei].data1, events[ei].data2);
                ++ei;
            }
            midi_.snapshot(u_);
            net_.beginFrame(u_);
            if (hybridOn) hybrid_.setKeys(u_);
            ++frames_;
        }
        int chunk = frame - framePos_;
        if (chunk > numSamples - pos) chunk = numSamples - pos;
        net_.run(chunk, head_, raw_);
        for (int i = 0; i < chunk; ++i) out[pos + i] = raw_[i] * stdv + mean;
        if (hybridOn) hybrid_.render(out + pos, outR + pos, chunk);
        framePos_ += chunk;
        if (framePos_ == frame) framePos_ = 0;
        pos += chunk;
    }
    // events after the last frame boundary of this block are applied now; the next boundary snapshots them
    while (ei < numEvents) {
        midi_.handleMessage(events[ei].status, events[ei].data1, events[ei].data2);
        ++ei;
    }
}

}  // namespace pssm
