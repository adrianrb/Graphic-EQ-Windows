#include "audio/drift_resampler.h"

#include <algorithm>
#include <cmath>

namespace audio {

namespace {
// Reserva para blocos de captura típicos (10 ms a 192 kHz = 1920 quadros).
constexpr std::size_t kReserveFrames = 4096;
}  // namespace

void DriftResampler::Reset(int channels, double ratio) {
    channels_ = std::clamp(channels, 0, kMaxChannels);
    ratio_ = std::clamp(ratio, kMinRatio, kMaxRatio);
    nextPos_ = 1.0;
    pendingStart_ = 0;
    pending_.clear();
    if (channels_ > 0) {
        pending_.reserve(kReserveFrames * static_cast<std::size_t>(channels_));
    }
}

void DriftResampler::SetRatio(double ratio) {
    ratio_ = std::clamp(ratio, kMinRatio, kMaxRatio);
}

float DriftResampler::SampleAt(std::uint64_t index, int channel) const {
    const std::uint64_t offset = index - pendingStart_;
    const std::size_t pos =
        static_cast<std::size_t>(offset) * static_cast<std::size_t>(channels_) +
        static_cast<std::size_t>(channel);
    return pos < pending_.size() ? pending_[pos] : 0.0f;
}

float DriftResampler::Interpolate(std::uint64_t index, double frac,
                                  int channel) const {
    // Catmull-Rom entre b (index) e c (index+1), usando a e d como tangentes.
    const float a = SampleAt(index - 1, channel);
    const float b = SampleAt(index, channel);
    const float c = SampleAt(index + 1, channel);
    const float d = SampleAt(index + 2, channel);

    const float t = static_cast<float>(frac);
    const float t2 = t * t;
    const float t3 = t2 * t;

    return 0.5f * ((2.0f * b) + (-a + c) * t +
                   (2.0f * a - 5.0f * b + 4.0f * c - d) * t2 +
                   (-a + 3.0f * b - 3.0f * c + d) * t3);
}

std::size_t DriftResampler::Process(const float* in, std::size_t inFrames,
                                    float* out, std::size_t maxOutFrames) {
    if (channels_ <= 0 || out == nullptr || maxOutFrames == 0) {
        return 0;
    }

    if (in != nullptr && inFrames > 0) {
        const std::size_t samples =
            inFrames * static_cast<std::size_t>(channels_);
        pending_.insert(pending_.end(), in, in + samples);
    }

    const std::uint64_t available =
        pendingStart_ +
        static_cast<std::uint64_t>(pending_.size() /
                                   static_cast<std::size_t>(channels_));

    const double step = 1.0 / ratio_;
    std::size_t produced = 0;

    // Para interpolar em [i, i+1) com Catmull-Rom são necessários i-1..i+2.
    while (produced < maxOutFrames &&
           nextPos_ < static_cast<double>(available) - 2.0) {
        const std::uint64_t index = static_cast<std::uint64_t>(nextPos_);
        const double frac = nextPos_ - static_cast<double>(index);
        for (int c = 0; c < channels_; ++c) {
            out[produced * static_cast<std::size_t>(channels_) +
                static_cast<std::size_t>(c)] =
                Interpolate(index, frac, c);
        }
        ++produced;
        nextPos_ += step;
    }

    // Descarta o que não será mais lido, preservando i-1 para a próxima janela.
    if (nextPos_ > 1.0) {
        const std::uint64_t keepFrom =
            static_cast<std::uint64_t>(nextPos_) - 1;
        if (keepFrom > pendingStart_) {
            const std::size_t dropFrames = static_cast<std::size_t>(
                keepFrom - pendingStart_);
            const std::size_t dropSamples =
                dropFrames * static_cast<std::size_t>(channels_);
            if (dropSamples >= pending_.size()) {
                pending_.clear();
            } else {
                pending_.erase(
                    pending_.begin(),
                    pending_.begin() + static_cast<std::ptrdiff_t>(
                                            dropSamples));
            }
            pendingStart_ = keepFrom;
        }
    }

    return produced;
}

}  // namespace audio
