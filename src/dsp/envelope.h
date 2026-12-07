// Envelope dos níveis exibidos: ataque, queda e pico com hold.
#pragma once

#include <cstdint>
#include <vector>

namespace dsp {

inline constexpr float kAttackSeconds = 0.035f;
inline constexpr float kReleaseSeconds = 0.100f;
inline constexpr float kPeakHoldSeconds = 0.350f;
inline constexpr float kPeakFallPerSecond = 0.55f;
inline constexpr float kLevelZeroThreshold = 0.002f;
inline constexpr float kActiveThreshold = 0.004f;

// Atualiza display/peak/peakAt a partir de raw (0..1). Devolve true se algum
// nível ou pico está acima de kActiveThreshold.
bool UpdateLevels(const std::vector<float>& raw,
                  float gain,
                  float dtSeconds,
                  std::uint64_t nowMs,
                  std::vector<float>& display,
                  std::vector<float>& peak,
                  std::vector<std::uint64_t>& peakAt);

}  // namespace dsp
