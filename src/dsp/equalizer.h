#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <vector>

namespace dsp {

class Equalizer {
public:
    static constexpr int kBands = 15;
    static constexpr int kMaxChannels = 8;
    static constexpr float kMinGainDb = -120.0f; // -inf
    static constexpr float kMaxGainDb = 12.0f;

    Equalizer();

    void prepare(int sampleRate, int channels);
    void reset();
    void setGains(const std::array<float, kBands>& db);
    std::array<float, kBands> gains() const;
    void setAutoHeadroom(bool enabled);
    bool autoHeadroom() const;

    // Processa amostras interleaved float in-place. Retorna true se houve clip.
    bool process(float* samples, std::size_t frames);

    int sampleRate() const;
    int channels() const;
    bool prepared() const;

private:
    void computeCoefficients();

    // Parâmetros de configuração (thread-safe via atomics)
    std::atomic<float> targetDb_[kBands];
    std::atomic<bool> autoHeadroom_;

    // Estado do processamento
    int sampleRate_;
    int channels_;
    bool prepared_;

    // Coeficientes normalizados por a0 (b0, b1, b2, a1, a2)
    std::vector<float> coeffs_; // tamanho: kBands * 5

    // Estados do filtro (Direct Form II Transposed): s1, s2 por banda/canal
    std::vector<float> states_; // tamanho: kBands * channels_ * 2

    // Ganhos atuais suavizados (dB)
    std::array<float, kBands> currentDb_;

    // Centros e Q calculados uma única vez em prepare(), fora do áudio.
    std::array<float, kBands> centers_{};
    std::array<float, kBands> q_{};

    // Coeficientes de bypass (passa-tudo) para bandas inativas
    static constexpr float kBypassCoeffs[5] = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f};
};

}  // namespace dsp
