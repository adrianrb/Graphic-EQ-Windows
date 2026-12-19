// Reamostrador estéreo com correção de drift para o motor do equalizador.
//
// A taxa de captura e a de reprodução vêm de relógios diferentes. Mesmo quando
// ambas são 48 kHz, elas derivam lentamente. O motor ajusta `ratio` com base no
// preenchimento da fila e este módulo faz a interpolação cúbica (Catmull-Rom)
// entre amostras. O buffer é reservado em Reset(); no caminho normal Process()
// não aloca.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace audio {

class DriftResampler {
public:
    static constexpr int kMaxChannels = 2;
    static constexpr double kMinRatio = 0.25;
    static constexpr double kMaxRatio = 4.0;

    DriftResampler() = default;

    // Reinicia o estado. `ratio` é saída/entrada (ex.: 44100/48000 = 0.91875).
    void Reset(int channels, double ratio = 1.0);

    // Ajuste suave do ratio (o motor chama a cada callback de render).
    void SetRatio(double ratio);
    double ratio() const { return ratio_; }

    int channels() const { return channels_; }

    // Atraso fixo em quadros introduzido pela interpolação cúbica.
    std::size_t LatencyFrames() const { return 3; }

    // Consome `inFrames` quadros interleaved e escreve até `maxOutFrames`.
    // Retorna a quantidade de quadros escritos. Pode guardar posição fracionária
    // (e amostras ainda não consumidas) para a próxima chamada. `in` e `out` não
    // podem se sobrepor; `in` pode ser nulo para apenas drenar o que sobrou.
    std::size_t Process(const float* in, std::size_t inFrames,
                        float* out, std::size_t maxOutFrames);

private:
    float SampleAt(std::uint64_t index, int channel) const;
    float Interpolate(std::uint64_t index, double frac, int channel) const;

    int channels_ = 0;
    double ratio_ = 1.0;
    double nextPos_ = 1.0;       // posição absoluta do próximo quadro de saída
    std::uint64_t pendingStart_ = 0;  // índice absoluto de pending_[0]
    std::vector<float> pending_;      // amostras ainda não descartadas
};

}  // namespace audio
