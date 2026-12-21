#include "hybrid.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace pssm {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr float kLn1000 = 6.907755278982137f;  // 60 dB
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
const float kBoardF[kSoundboardModes] = {58.f, 95.f, 140.f, 215.f, 310.f, 420.f, 560.f, 740.f, 1000.f, 1350.f, 1850.f, 2600.f};
const float kBoardQ[kSoundboardModes] = {18.f, 22.f, 24.f, 26.f, 28.f, 30.f, 28.f, 26.f, 24.f, 22.f, 20.f, 18.f};
}  // namespace

void Hybrid::Biquad::bandpass(double f, double q, double sr) {
    const double w0 = 2.0 * kPi * f / sr;
    const double alpha = std::sin(w0) / (2.0 * q);
    const double a0 = 1.0 + alpha;
    b0 = alpha / a0;
    b2 = -alpha / a0;
    a1 = -2.0 * std::cos(w0) / a0;
    a2 = (1.0 - alpha) / a0;
}

void Hybrid::prepare(double sampleRate, const HybridParams* params) {
    sr_ = sampleRate;
    p_ = params;
    for (int i = 0; i < kSoundboardModes; ++i) {
        board_[i].bandpass(kBoardF[i], kBoardQ[i], sr_);
        boardIsLow_[i] = kBoardF[i] < 400.f ? 1.f : 0.f;
    }
    reset();
}

void Hybrid::reset() {
    for (auto& v : voices_) v = Voice();
    std::memset(keyOn_, 0, sizeof(keyOn_));
    std::memset(keyVel_, 0, sizeof(keyVel_));
    for (auto& b : board_) b.z1 = b.z2 = 0;
    for (auto& b : strRes_) { b = Biquad(); }
    for (int i = 0; i < kStringResonators; ++i) strNote_[i] = -1;
    strCount_ = 0;
    clock_ = 0;
    gSsm_ = p_ ? p_->ssmLevel.load(std::memory_order_relaxed) : 1.f;
    gAdd_ = gRes_ = gLow_ = gHigh_ = gStr_ = 0.f;
}

int Hybrid::activeVoices() const {
    int n = 0;
    for (const auto& v : voices_) n += v.active ? 1 : 0;
    return n;
}

void Hybrid::startVoice(int key, float vel) {
    // free voice, else steal: quietest releasing voice, else the oldest
    int idx = -1;
    for (int i = 0; i < kMaxVoices; ++i)
        if (!voices_[i].active) { idx = i; break; }
    if (idx < 0) {
        float best = 1e9f;
        for (int i = 0; i < kMaxVoices; ++i)
            if (voices_[i].releasing && voices_[i].relGain < best) { best = voices_[i].relGain; idx = i; }
    }
    if (idx < 0) {
        uint64_t oldest = ~0ull;
        for (int i = 0; i < kMaxVoices; ++i)
            if (voices_[i].age < oldest) { oldest = voices_[i].age; idx = i; }
    }
    Voice& v = voices_[idx];
    v = Voice();
    v.active = true;
    v.age = ++clock_;
    v.rng = 0x9E3779B9u ^ (static_cast<uint32_t>(v.age) * 2654435761u) ^ static_cast<uint32_t>(key + 1) * 40503u;
    if (v.rng == 0) v.rng = 1;
    v.note = key + 21;
    v.vel = vel;

    const HybridParams& p = *p_;
    const float B = clampf(p.inharmonicity.load(std::memory_order_relaxed), 0.f, 0.05f);
    const int N = std::max(1, std::min(kMaxPartials, p.partials.load(std::memory_order_relaxed)));
    const float bright = clampf(p.brightness.load(std::memory_order_relaxed), 0.f, 1.f);
    const float thick = clampf(p.thickness.load(std::memory_order_relaxed), 0.f, 1.f);
    const float hard = clampf(p.hardness.load(std::memory_order_relaxed), 0.f, 1.f);
    const float morph = clampf(p.morph.load(std::memory_order_relaxed), 0.f, 1.f);
    const float decayS = clampf(p.decaySeconds.load(std::memory_order_relaxed), 0.05f, 60.f);
    const float globalDetune = p.detuneCentsAll.load(std::memory_order_relaxed);
    const float beat = clampf(p.beatingHz.load(std::memory_order_relaxed), 0.f, 20.f);
    const float width = clampf(p.width.load(std::memory_order_relaxed), 0.f, 1.f);
    const double f0 = 440.0 * std::pow(2.0, (v.note - 69) / 12.0);

    const float tilt = clampf(2.2f - 1.9f * bright - 0.8f * vel * hard, 0.1f, 3.f);
    const float noteDecay = decayS * std::pow(2.f, -(v.note - 60) / 36.f);
    const float damp = 0.35f * (1.3f - 0.6f * bright);

    v.nPart = N;
    float sumsq = 0.f;
    for (int n = 1; n <= N; ++n) {
        const int i = n - 1;
        const double autoRatio = n * std::sqrt(1.0 + double(B) * n * n);
        const double chime = std::pow(double(n), 1.4);
        double r = autoRatio + (chime - autoRatio) * morph;
        const float ov = p.ratio[i].load(std::memory_order_relaxed);
        if (ov > 0.f) r = ov;
        r *= std::pow(2.0, (globalDetune + p.detuneCents[i].load(std::memory_order_relaxed)) / 1200.0);
        const double f = f0 * r;
        float a = 0.f;
        if (f > 0.0 && f < 0.45 * sr_) {
            a = std::pow(float(n), -tilt) * p.amp[i].load(std::memory_order_relaxed);
            if (n <= 2) a *= 0.5f + thick;
        }
        v.a[i] = a;
        sumsq += a * a;
        const float t60 = std::max(0.01f, noteDecay / (1.f + damp * (n - 1)));
        v.dec[i] = std::exp(-kLn1000 / (t60 * float(sr_)));
        const double beatN = beat * (1.0 + 0.15 * (n - 1));
        const double ph = p.phase[i].load(std::memory_order_relaxed);
        for (int s = 0; s < 2; ++s) {
            const double fs = f + (s == 0 ? 0.5 : -0.5) * beatN;
            const double w = 2.0 * kPi * fs / sr_;
            v.wr[i][s] = static_cast<float>(std::cos(w));
            v.wi[i][s] = static_cast<float>(std::sin(w));
            v.re[i][s] = static_cast<float>(std::cos(ph));
            v.im[i][s] = static_cast<float>(std::sin(ph));
        }
    }
    const float norm = 0.5f / std::sqrt(std::max(sumsq, 1e-9f));  // each of the two strings carries half
    for (int i = 0; i < N; ++i) v.a[i] *= norm;
    v.envFund = v.a[0];

    v.gain = 0.35f * std::pow(vel, 1.4f);
    v.attackGain = 0.f;
    v.attackInc = 1.f / std::max(8.f, p.attackMs.load(std::memory_order_relaxed) * 0.001f * float(sr_));
    v.relMul = std::exp(-kLn1000 / (std::max(1.f, p.releaseMs.load(std::memory_order_relaxed)) * 0.001f * float(sr_)));
    v.hamEnv = p.hammer.load(std::memory_order_relaxed) * vel;
    const float fc = 300.f + 5500.f * hard * (0.3f + 0.7f * vel);
    v.hamK = 1.f - std::exp(-2.f * float(kPi) * fc / float(sr_));
    v.noiseLevel = p.noise.load(std::memory_order_relaxed) * vel;
    const float theta = clampf(0.5f + (v.note - 64.5f) / 88.f * width, 0.f, 1.f) * float(kPi) * 0.5f;
    v.gl = std::cos(theta) * 1.41421356f;
    v.gr = std::sin(theta) * 1.41421356f;
}

void Hybrid::releaseVoice(int key) {
    for (auto& v : voices_)
        if (v.active && !v.releasing && v.note == key + 21) v.releasing = true;
}

void Hybrid::retuneStringResonators() {
    for (int s = 0; s < kStringResonators; ++s)
        if (strNote_[s] >= 0 && !keyOn_[strNote_[s] - 21]) strNote_[s] = -1;  // the resonator keeps ringing out
    for (int k = 0; k < 88; ++k) {
        if (!keyOn_[k]) continue;
        const int note = k + 21;
        bool have = false;
        for (int s = 0; s < kStringResonators; ++s) have |= strNote_[s] == note;
        if (have) continue;
        for (int s = 0; s < kStringResonators; ++s) {
            if (strNote_[s] >= 0) continue;
            strNote_[s] = note;
            strRes_[s].bandpass(440.0 * std::pow(2.0, (note - 69) / 12.0), 120.0, sr_);
            strRes_[s].z1 = strRes_[s].z2 = 0;
            break;
        }
    }
}

void Hybrid::setKeys(const float* u) {
    const bool addOn = p_->additiveLevel.load(std::memory_order_relaxed) > 0.0005f || gAdd_ > 0.001f;
    bool changed = false;
    for (int k = 0; k < 88; ++k) {
        const float vel = u[k];
        if (vel > 0.f) {
            if (!keyOn_[k]) {
                keyOn_[k] = true;
                keyVel_[k] = vel;
                changed = true;
                if (addOn) startVoice(k, vel);
            } else if (vel != keyVel_[k]) {  // re-struck while still sounding (pedal)
                keyVel_[k] = vel;
                releaseVoice(k);
                if (addOn) startVoice(k, vel);
            }
        } else if (keyOn_[k]) {
            keyOn_[k] = false;
            changed = true;
            releaseVoice(k);
        }
    }
    if (changed) retuneStringResonators();
}

void Hybrid::render(float* L, float* R, int n) {
    const float kS = 1.f - std::exp(-1.f / (0.01f * float(sr_)));  // 10 ms smoothing
    const HybridParams& p = *p_;
    const float tSsm = p.ssmLevel.load(std::memory_order_relaxed);
    const float tAdd = p.additiveLevel.load(std::memory_order_relaxed);
    const float tRes = p.resonanceLevel.load(std::memory_order_relaxed);
    const float tLow = p.lowRes.load(std::memory_order_relaxed);
    const float tHigh = p.highRes.load(std::memory_order_relaxed);
    const float tStr = p.stringRes.load(std::memory_order_relaxed);
    const float hamDec = std::exp(-1.f / (0.006f * float(sr_)));

    float addL[64], addR[64];
    int done = 0;
    while (done < n) {
        const int c = std::min(64, n - done);
        std::memset(addL, 0, sizeof(float) * size_t(c));
        std::memset(addR, 0, sizeof(float) * size_t(c));
        for (auto& v : voices_) {
            if (!v.active) continue;
            const int N = v.nPart;
            for (int i = 0; i < c; ++i) {
                float s = 0.f;
                for (int q = 0; q < N; ++q) {
                    const float wr0 = v.wr[q][0], wi0 = v.wi[q][0], wr1 = v.wr[q][1], wi1 = v.wi[q][1];
                    const float r0 = v.re[q][0], m0 = v.im[q][0], r1 = v.re[q][1], m1 = v.im[q][1];
                    const float nr0 = r0 * wr0 - m0 * wi0, nm0 = r0 * wi0 + m0 * wr0;
                    const float nr1 = r1 * wr1 - m1 * wi1, nm1 = r1 * wi1 + m1 * wr1;
                    v.re[q][0] = nr0; v.im[q][0] = nm0; v.re[q][1] = nr1; v.im[q][1] = nm1;
                    s += v.a[q] * (nr0 + nr1);
                    v.a[q] *= v.dec[q];
                }
                // hammer transient and sustained noise share one low-passed noise source
                v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5;
                const float white = static_cast<int32_t>(v.rng) * (1.0f / 2147483648.0f);
                v.hamLp += v.hamK * (white - v.hamLp);
                v.hamEnv *= hamDec;
                s += (v.hamEnv + v.noiseLevel * (v.envFund > 0.f ? v.a[0] / v.envFund : 0.f)) * v.hamLp;

                if (v.attackGain < 1.f) v.attackGain = std::min(1.f, v.attackGain + v.attackInc);
                if (v.releasing) v.relGain *= v.relMul;
                const float g = v.gain * v.attackGain * v.relGain;
                addL[i] += s * g * v.gl;
                addR[i] += s * g * v.gr;
                if ((++v.count & 255u) == 0) {  // housekeeping at absolute sample positions (chunk independent)
                    float mx = 0.f;
                    for (int q = 0; q < N; ++q) {
                        mx = std::max(mx, v.a[q]);
                        for (int s2 = 0; s2 < 2; ++s2) {  // keep the phasors on the unit circle
                            const float mag = std::sqrt(v.re[q][s2] * v.re[q][s2] + v.im[q][s2] * v.im[q][s2]);
                            if (mag > 0.f) { const float inv = 1.f / mag; v.re[q][s2] *= inv; v.im[q][s2] *= inv; }
                        }
                    }
                    if ((v.releasing && v.relGain < 1e-4f) || (mx < 1e-6f && v.hamEnv < 1e-6f)) { v.active = false; break; }
                }
            }
        }

        for (int i = 0; i < c; ++i) {
            gSsm_ += kS * (tSsm - gSsm_);
            gAdd_ += kS * (tAdd - gAdd_);
            gRes_ += kS * (tRes - gRes_);
            gLow_ += kS * (tLow - gLow_);
            gHigh_ += kS * (tHigh - gHigh_);
            gStr_ += kS * (tStr - gStr_);
            const float ssm = L[done + i];
            const float mixL = ssm * gSsm_ + addL[i] * gAdd_;
            const float mixR = ssm * gSsm_ + addR[i] * gAdd_;
            float res = 0.f;
            if (gRes_ > 1e-5f || tRes > 0.f) {
                const double x = 0.5 * (double(mixL) + double(mixR));
                double lo = 0, hi = 0, st = 0;
                for (int m = 0; m < kSoundboardModes; ++m) {
                    const double y = board_[m].run(x);
                    if (boardIsLow_[m] > 0.5f) lo += y; else hi += y;
                }
                for (int s = 0; s < kStringResonators; ++s) st += strRes_[s].run(x);
                res = gRes_ * static_cast<float>(0.25 * (gLow_ * lo + gHigh_ * hi) + 0.5 * gStr_ * st);
            }
            L[done + i] = mixL + res;
            R[done + i] = mixR + res;
        }
        done += c;
    }
}

}  // namespace pssm
