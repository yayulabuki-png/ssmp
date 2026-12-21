#pragma once
#include <atomic>
#include <cstdint>

namespace pssm {

constexpr int kMaxPartials = 32;
constexpr int kMaxVoices = 24;
constexpr int kStringResonators = 8;
constexpr int kSoundboardModes = 12;

// All values are written by the UI/host thread and read (relaxed) by the audio thread.
// Parameters marked "per note" are latched when a note starts; the others follow live with smoothing.
struct HybridParams {
    HybridParams() {
        for (int i = 0; i < kMaxPartials; ++i) {
            ratio[i].store(0.f);        // 0 = use the inharmonicity formula
            amp[i].store(1.f);
            phase[i].store(0.f);        // radians
            detuneCents[i].store(0.f);
        }
    }
    // source mix (live, smoothed)
    std::atomic<float> ssmLevel{1.f};        // Piano-SSM raw audio
    std::atomic<float> additiveLevel{0.f};   // inharmonic additive layer
    std::atomic<float> resonanceLevel{0.f};  // resonance layer output
    // additive layer
    std::atomic<float> inharmonicity{0.0004f};  // B in f_n = n f0 sqrt(1 + B n^2)       (per note)
    std::atomic<int> partials{12};              // 1..32                                  (per note)
    std::atomic<float> brightness{0.5f};        // 0..1 spectral tilt                     (per note)
    std::atomic<float> thickness{0.5f};         // 0..1 weight of the lowest partials     (per note)
    std::atomic<float> hardness{0.5f};          // 0..1 hammer hardness / velocity-brightness (per note)
    std::atomic<float> decaySeconds{6.f};       // T60 of the fundamental of middle C     (per note)
    std::atomic<float> attackMs{2.f};           //                                         (per note)
    std::atomic<float> releaseMs{250.f};        // T60 after key release                  (per note)
    std::atomic<float> hammer{0.2f};            // hammer transient level                 (per note)
    std::atomic<float> noise{0.02f};            // sustained noise component              (per note)
    std::atomic<float> detuneCentsAll{0.f};     // global detune                           (per note)
    std::atomic<float> beatingHz{0.4f};         // two-string beating of the fundamental   (per note)
    std::atomic<float> morph{0.f};              // 0 = piano partials, 1 = chime/bell partial series (per note)
    std::atomic<float> width{0.4f};             // stereo spread of the keyboard          (per note)
    // per-partial overrides (1-based partial n uses index n-1)                          (per note)
    std::atomic<float> ratio[kMaxPartials];        // frequency ratio to f0, 0 = automatic
    std::atomic<float> amp[kMaxPartials];          // amplitude multiplier
    std::atomic<float> phase[kMaxPartials];        // start phase in radians
    std::atomic<float> detuneCents[kMaxPartials];  // per partial detune in cents
    // resonance layer (live)
    std::atomic<float> lowRes{0.3f};     // soundboard modes below 400 Hz
    std::atomic<float> highRes{0.2f};    // soundboard modes from 400 Hz
    std::atomic<float> stringRes{0.3f};  // resonators tuned to the sounding notes
};

// Additive + resonance layer. Driven by the same key state as the Piano-SSM input (so sustain, sostenuto and
// soft pedal act identically on both). Allocation free after prepare().
class Hybrid {
public:
    void prepare(double sampleRate, const HybridParams* params);
    void reset();
    // Called once per MIDI control frame with the 88-channel velocity vector (0 = key not sounding).
    void setKeys(const float* u88);
    // L and R hold the raw Piano-SSM output (identical) on entry; on exit they hold the final mix.
    void render(float* L, float* R, int n);
    int activeVoices() const;

private:
    struct Voice {
        bool active = false, releasing = false;
        int note = 0, nPart = 0;
        uint64_t age = 0;
        float vel = 0, gain = 0, attackGain = 0, attackInc = 0, relGain = 1, relMul = 1;
        float gl = 1, gr = 1;
        float hamEnv = 0, hamLp = 0, hamK = 0, noiseLevel = 0;
        float envFund = 0;  // amplitude of partial 1 (activity detector)
        uint32_t rng = 1;    // per-voice noise generator: output must not depend on how samples are chunked
        uint32_t count = 0;  // samples rendered; housekeeping runs at fixed sample positions so output never depends on buffer size
        float re[kMaxPartials][2], im[kMaxPartials][2];     // rotating phasors, two strings per partial
        float wr[kMaxPartials][2], wi[kMaxPartials][2];     // per-sample rotation
        float a[kMaxPartials];                             // current amplitude
        float dec[kMaxPartials];                           // per-sample decay multiplier
    };
    struct Biquad {
        double b0 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        void bandpass(double f, double q, double sr);
        inline double run(double x) {
            const double y = b0 * x + z1;
            z1 = -a1 * y + z2;       // b1 = 0
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    void startVoice(int key, float vel);
    void releaseVoice(int key);
    void retuneStringResonators();

    const HybridParams* p_ = nullptr;
    double sr_ = 44100.0;
    Voice voices_[kMaxVoices];
    bool keyOn_[88] = {};
    float keyVel_[88] = {};
    uint64_t clock_ = 0;
    float gSsm_ = 1.f, gAdd_ = 0.f, gRes_ = 0.f, gWidthMix_ = 0.f, gLow_ = 0.f, gHigh_ = 0.f, gStr_ = 0.f;
    Biquad board_[kSoundboardModes];
    float boardIsLow_[kSoundboardModes] = {};
    Biquad strRes_[kStringResonators];
    int strNote_[kStringResonators];
    int strCount_ = 0;
};

}  // namespace pssm
