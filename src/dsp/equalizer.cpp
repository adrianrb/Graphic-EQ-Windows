#include "dsp/equalizer.h"

#include "dsp/band_plan.h"

#include <algorithm>
#include <cmath>

namespace dsp {

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kMinQ = 0.5f;
constexpr float kMaxQ = 10.0f;
constexpr float kNyquistRatio = 0.45f;
constexpr float kSmoothTimeSec = 0.050f;
constexpr float kGainSnapThresholdDb = 0.001f;

// Calcula os coeficientes de um biquad peaking RBJ normalizados por a0.
// Retorna {b0, b1, b2, a1, a2}.
std::array<float, 5> computePeakingCoeffs(float centerHz, float sampleRate,
                                          float gainDb, float q) {
    const float w0 = 2.0f * kPi * centerHz / static_cast<float>(sampleRate);
    const float cosW0 = std::cos(w0);
    const float sinW0 = std::sin(w0);

    // A = 10^(gainDb/40)
    const float A = std::pow(10.0f, gainDb / 40.0f);

    // alpha = sin(w0) / (2 * Q)
    const float alpha = sinW0 / (2.0f * q);

    // Coeficientes RBJ Peaking:
    // b0 = 1 + alpha * A
    // b1 = -2 * cos(w0)
    // b2 = 1 - alpha * A
    // a0 = 1 + alpha / A
    // a1 = -2 * cos(w0)
    // a2 = 1 - alpha / A
    
    const float b0 = 1.0f + alpha * A;
    const float b1 = -2.0f * cosW0;
    const float b2 = 1.0f - alpha * A;
    const float a0 = 1.0f + alpha / A;
    const float a1 = -2.0f * cosW0;
    const float a2 = 1.0f - alpha / A;

    // Normalizar por a0
    return {b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0};
}

}  // namespace

Equalizer::Equalizer()
    : sampleRate_(0), channels_(0), prepared_(false) {
    for (int i = 0; i < kBands; ++i) {
        targetDb_[i].store(0.0f, std::memory_order_relaxed);
        currentDb_[i] = 0.0f;
    }
    autoHeadroom_.store(false, std::memory_order_relaxed);
}

void Equalizer::prepare(int sampleRate, int channels) {
    if (sampleRate < 8000 || channels < 1 || channels > kMaxChannels) {
        prepared_ = false;
        sampleRate_ = 0;
        channels_ = 0;
        states_.clear();
        coeffs_.clear();
        return;
    }

    sampleRate_ = sampleRate;
    channels_ = channels;
    prepared_ = true;

    // Aloca estados: kBands * channels * 2 (s1, s2)
    states_.assign(static_cast<std::size_t>(kBands) * static_cast<std::size_t>(channels_) * 2, 0.0f);

    // Aloca coeficientes: kBands * 5
    coeffs_.assign(static_cast<std::size_t>(kBands) * 5, 0.0f);

    // Centros e Q dependem só das bandas e da taxa: calcula uma vez aqui,
    // fora do caminho de tempo real.
    const std::vector<float> centers = BandPlan::centers(kBands);
    const std::vector<float> edges = BandPlan::edges(centers);
    for (int i = 0; i < kBands; ++i) {
        centers_[i] = centers[static_cast<std::size_t>(i)];
        float bandwidth =
            edges[static_cast<std::size_t>(i) + 1] -
            edges[static_cast<std::size_t>(i)];
        if (bandwidth <= 0.0f) {
            bandwidth = 1.0f;
        }
        q_[i] = std::clamp(centers_[i] / bandwidth, kMinQ, kMaxQ);
    }

    // Copia alvo para atual
    for (int i = 0; i < kBands; ++i) {
        currentDb_[i] = targetDb_[i].load(std::memory_order_relaxed);
    }

    // Calcula coeficientes iniciais
    computeCoefficients();
}

void Equalizer::reset() {
    if (!prepared_) return;

    // Zera estados
    std::fill(states_.begin(), states_.end(), 0.0f);

    // Iguala currentDb aos targets
    for (int i = 0; i < kBands; ++i) {
        currentDb_[i] = targetDb_[i].load(std::memory_order_relaxed);
    }

    // Recalcula coeficientes
    computeCoefficients();
}

void Equalizer::setGains(const std::array<float, Equalizer::kBands>& db) {
    for (int i = 0; i < kBands; ++i) {
        float g = db[i];
        if (g < kMinGainDb) g = kMinGainDb;
        if (g > kMaxGainDb) g = kMaxGainDb;
        targetDb_[i].store(g, std::memory_order_relaxed);
    }
}

std::array<float, Equalizer::kBands> Equalizer::gains() const {
    std::array<float, kBands> result;
    for (int i = 0; i < kBands; ++i) {
        result[i] = targetDb_[i].load(std::memory_order_relaxed);
    }
    return result;
}

void Equalizer::setAutoHeadroom(bool enabled) {
    autoHeadroom_.store(enabled, std::memory_order_relaxed);
}

bool Equalizer::autoHeadroom() const {
    return autoHeadroom_.load(std::memory_order_relaxed);
}

bool Equalizer::process(float* samples, std::size_t frames) {
    if (!prepared_ || frames == 0 || !samples) {
        return false;
    }

    const float sr = static_cast<float>(sampleRate_);
    const int ch = channels_;

    // Suavização por bloco
    const float alpha = 1.0f - std::exp(-static_cast<float>(frames) / (sr * kSmoothTimeSec));

    bool anyGainChanged = false;
    for (int i = 0; i < kBands; ++i) {
        const float target = targetDb_[i].load(std::memory_order_relaxed);
        const float diff = target - currentDb_[i];
        if (std::abs(diff) < kGainSnapThresholdDb) {
            if (currentDb_[i] != target) {
                currentDb_[i] = target;
                anyGainChanged = true;
            }
        } else {
            currentDb_[i] += diff * alpha;
            anyGainChanged = true;
        }
    }

    // Recalcula coeficientes se necessário
    if (anyGainChanged) {
        computeCoefficients();
    }

    // Auto-headroom
    float preamp = 1.0f;
    if (autoHeadroom_.load(std::memory_order_relaxed)) {
        float maxGain = 0.0f;
        for (int i = 0; i < kBands; ++i) {
            if (currentDb_[i] > maxGain) maxGain = currentDb_[i];
        }
        if (maxGain > 0.0f) {
            preamp = std::pow(10.0f, -maxGain / 20.0f);
        }
    }

    bool clipped = false;

    // Processa cada frame e canal
    for (std::size_t f = 0; f < frames; ++f) {
        for (int c = 0; c < ch; ++c) {
            float x = samples[f * static_cast<std::size_t>(ch) + c];

            // Aplica preamp
            x *= preamp;

            // Aplica os 15 biquads em série
            for (int b = 0; b < kBands; ++b) {
                float& s1 = states_[(static_cast<std::size_t>(b) * static_cast<std::size_t>(ch) + c) * 2];
                float& s2 = states_[(static_cast<std::size_t>(b) * static_cast<std::size_t>(ch) + c) * 2 + 1];

                const float* coeff = &coeffs_[static_cast<std::size_t>(b) * 5];
                
                // Direct Form II Transposed:
                // y[n] = b0*x[n] + s1
                // s1 = b1*x[n] - a1*y[n] + s2
                // s2 = b2*x[n] - a2*y[n]
                
                float y = coeff[0] * x + s1;
                s1 = coeff[1] * x - coeff[3] * y + s2;
                s2 = coeff[2] * x - coeff[4] * y;
                x = y;
            }

            // Clip
            if (x > 1.0f) {
                x = 1.0f;
                clipped = true;
            } else if (x < -1.0f) {
                x = -1.0f;
                clipped = true;
            }

            samples[f * static_cast<std::size_t>(ch) + c] = x;
        }
    }

    return clipped;
}

int Equalizer::sampleRate() const {
    return sampleRate_;
}

int Equalizer::channels() const {
    return channels_;
}

bool Equalizer::prepared() const {
    return prepared_;
}

void Equalizer::computeCoefficients() {
    if (!prepared_) return;

    for (int i = 0; i < kBands; ++i) {
        float* coeff = &coeffs_[static_cast<std::size_t>(i) * 5];

        // Bandas acima de 45% da taxa ficam em bypass para não chegar perto
        // de Nyquist, onde o biquad perde precisão.
        if (centers_[i] >= kNyquistRatio * static_cast<float>(sampleRate_)) {
            coeff[0] = kBypassCoeffs[0];
            coeff[1] = kBypassCoeffs[1];
            coeff[2] = kBypassCoeffs[2];
            coeff[3] = kBypassCoeffs[3];
            coeff[4] = kBypassCoeffs[4];
            continue;
        }

        const std::array<float, 5> c = computePeakingCoeffs(
            centers_[i], sampleRate_, currentDb_[i], q_[i]);
        coeff[0] = c[0];
        coeff[1] = c[1];
        coeff[2] = c[2];
        coeff[3] = c[3];
        coeff[4] = c[4];
    }
}

}  // namespace dsp
