#include "dsp/envelope.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace dsp {

bool UpdateLevels(const std::vector<float>& raw,
                  float gain,
                  float dtSeconds,
                  std::uint64_t nowMs,
                  std::vector<float>& display,
                  std::vector<float>& peak,
                  std::vector<std::uint64_t>& peakAt) {
    dtSeconds = std::clamp(dtSeconds, 0.001f, 0.1f);

    if (display.size() != raw.size() || peak.size() != raw.size() ||
        peakAt.size() != raw.size()) {
        display.assign(raw.size(), 0.0f);
        peak.assign(raw.size(), 0.0f);
        peakAt.assign(raw.size(), 0);
    }

    const float attack = 1.0f - std::exp(-dtSeconds / kAttackSeconds);
    const float release = 1.0f - std::exp(-dtSeconds / kReleaseSeconds);
    const std::uint64_t holdMs = static_cast<std::uint64_t>(
        kPeakHoldSeconds * 1000.0f);

    bool active = false;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const float target = std::clamp(raw[i] * gain, 0.0f, 1.0f);
        const float factor = target > display[i] ? attack : release;

        display[i] += (target - display[i]) * factor;
        if (display[i] < kLevelZeroThreshold) {
            display[i] = 0.0f;
        }

        if (display[i] >= peak[i]) {
            peak[i] = display[i];
            peakAt[i] = nowMs;
        } else if (nowMs >= peakAt[i] && nowMs - peakAt[i] > holdMs) {
            peak[i] = std::max(display[i],
                               peak[i] - kPeakFallPerSecond * dtSeconds);
        }
        if (peak[i] < 0.00001f) {
            peak[i] = 0.0f;
        }

        active = active || display[i] > kActiveThreshold ||
                 peak[i] > kActiveThreshold;
    }
    return active;
}

}  // namespace dsp
