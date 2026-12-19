// Teste de host do reamostrador com correção de drift.
//
// Compilação (ver Makefile, alvo `test`):
//   g++ -std=c++17 -O2 -Wall -Wextra -I src
//       tests/drift_resampler_test.cpp src/audio/drift_resampler.cpp
//       -o build/drift_resampler_test

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "audio/drift_resampler.h"

namespace {

int gFailures = 0;
int gChecks = 0;

void Check(bool ok, const char* what) {
    ++gChecks;
    if (!ok) {
        ++gFailures;
        std::printf("FALHA: %s\n", what);
    }
}

void CheckNear(double got, double want, double tol, const char* what) {
    ++gChecks;
    if (std::fabs(got - want) > tol) {
        ++gFailures;
        std::printf("FALHA: %s (got %.9f, want %.9f, tol %.9f)\n", what, got,
                    want, tol);
    }
}

constexpr double kPi = 3.14159265358979323846;

std::vector<float> MakeSine(double hz, double rate, std::size_t frames,
                            float amplitude = 0.5f) {
    std::vector<float> out(frames);
    for (std::size_t n = 0; n < frames; ++n) {
        out[n] = amplitude * static_cast<float>(
                                std::sin(2.0 * kPi * hz * n / rate));
    }
    return out;
}

double Rms(const std::vector<float>& samples, std::size_t begin,
           std::size_t end) {
    double sum = 0.0;
    if (begin >= end || end > samples.size()) {
        return 0.0;
    }
    for (std::size_t i = begin; i < end; ++i) {
        sum += static_cast<double>(samples[i]) * samples[i];
    }
    return std::sqrt(sum / static_cast<double>(end - begin));
}

int CountUpwardZeroCrossings(const std::vector<float>& samples,
                             std::size_t count) {
    int crossings = 0;
    for (std::size_t i = 1; i < count; ++i) {
        if (samples[i - 1] <= 0.0f && samples[i] > 0.0f) {
            ++crossings;
        }
    }
    return crossings;
}

void TestUnityGain() {
    audio::DriftResampler resampler;
    resampler.Reset(1, 1.0);

    std::vector<float> in(100);
    for (std::size_t i = 0; i < in.size(); ++i) {
        in[i] = static_cast<float>(i) * 0.01f;
    }
    std::vector<float> out(200, -1.0f);

    const std::size_t frames = resampler.Process(in.data(), in.size(),
                                                 out.data(), out.size());
    Check(frames == 97, "ratio 1.0: 100 quadros de entrada -> 97 de saída");
    bool same = true;
    for (std::size_t i = 0; i < frames; ++i) {
        if (out[i] != in[i + 1]) {
            same = false;
        }
    }
    Check(same, "ratio 1.0: saída é a entrada deslocada (interpolação exata)");
}

void TestStereo() {
    audio::DriftResampler resampler;
    resampler.Reset(2, 1.0);

    std::vector<float> in(50 * 2);
    for (std::size_t f = 0; f < 50; ++f) {
        in[f * 2] = 0.25f;
        in[f * 2 + 1] = -0.75f;
    }
    std::vector<float> out(100 * 2, 0.0f);
    const std::size_t frames = resampler.Process(in.data(), 50, out.data(),
                                                 100);
    Check(frames == 47, "estéreo: 50 quadros -> 47");
    bool ok = true;
    for (std::size_t f = 0; f < frames; ++f) {
        if (out[f * 2] != 0.25f || out[f * 2 + 1] != -0.75f) {
            ok = false;
        }
    }
    Check(ok, "estéreo: canais independentes e sem mistura");
}

void TestDownsampleSine() {
    constexpr double kInRate = 48000.0;
    constexpr double kOutRate = 44100.0;
    const double ratio = kOutRate / kInRate;

    const std::vector<float> in = MakeSine(1000.0, kInRate, 48000);
    std::vector<float> out(50000, 0.0f);

    audio::DriftResampler resampler;
    resampler.Reset(1, ratio);

    std::size_t total = 0;
    for (std::size_t pos = 0; pos < in.size(); pos += 480) {
        const std::size_t n = std::min<std::size_t>(480, in.size() - pos);
        total += resampler.Process(in.data() + pos, n, out.data() + total,
                                   out.size() - total);
    }

    const double expected = ratio * (48000.0 - 3.0);
    CheckNear(static_cast<double>(total), expected, 4.0,
              "48k->44,1k: contagem de saída");
    CheckNear(Rms(out, 1000, total > 100 ? total - 100 : 0), 0.353553, 0.01,
              "48k->44,1k: RMS preservado");

    const int crossings = CountUpwardZeroCrossings(out, total);
    Check(crossings >= 998 && crossings <= 1002,
          "48k->44,1k: frequência de 1 kHz preservada");
}

void TestUpsampleSine() {
    constexpr double kInRate = 44100.0;
    constexpr double kOutRate = 48000.0;
    const double ratio = kOutRate / kInRate;

    const std::vector<float> in = MakeSine(1000.0, kInRate, 44100);
    std::vector<float> out(50000, 0.0f);

    audio::DriftResampler resampler;
    resampler.Reset(1, ratio);

    std::size_t total = 0;
    for (std::size_t pos = 0; pos < in.size(); pos += 441) {
        const std::size_t n = std::min<std::size_t>(441, in.size() - pos);
        total += resampler.Process(in.data() + pos, n, out.data() + total,
                                   out.size() - total);
    }

    const double expected = ratio * (44100.0 - 3.0);
    CheckNear(static_cast<double>(total), expected, 5.0,
              "44,1k->48k: contagem de saída");
    CheckNear(Rms(out, 1000, total > 100 ? total - 100 : 0), 0.353553, 0.01,
              "44,1k->48k: RMS preservado");

    const int crossings = CountUpwardZeroCrossings(out, total);
    Check(crossings >= 998 && crossings <= 1002,
          "44,1k->48k: frequência de 1 kHz preservada");
}

void TestDriftRatio() {
    audio::DriftResampler resampler;
    resampler.Reset(1, 1.001);

    std::vector<float> in(48000, 0.0f);
    std::vector<float> out(50000, 0.0f);
    std::size_t total = 0;
    for (std::size_t pos = 0; pos < in.size(); pos += 480) {
        const std::size_t n = std::min<std::size_t>(480, in.size() - pos);
        total += resampler.Process(in.data() + pos, n, out.data() + total,
                                   out.size() - total);
    }
    CheckNear(static_cast<double>(total), 1.001 * (48000.0 - 3.0), 5.0,
              "drift de +0,1%: contagem acompanha o ratio");
}

void TestPartialDrain() {
    audio::DriftResampler resampler;
    resampler.Reset(1, 1.0);

    std::vector<float> in(100);
    for (std::size_t i = 0; i < in.size(); ++i) {
        in[i] = static_cast<float>(i);
    }
    std::vector<float> out(200, 0.0f);

    // Alimenta tudo e drena em blocos pequenos: a posição fracionária precisa
    // sobreviver entre as chamadas.
    std::size_t total = 0;
    std::size_t got = resampler.Process(in.data(), in.size(), out.data() + total,
                                        10);
    total += got;
    while (got > 0 && total < out.size()) {
        got = resampler.Process(nullptr, 0, out.data() + total,
                                std::min<std::size_t>(10, out.size() - total));
        total += got;
    }

    Check(total == 97, "drenagem parcial: total continua 97");
    bool same = true;
    for (std::size_t i = 0; i < total; ++i) {
        if (out[i] != in[i + 1]) {
            same = false;
        }
    }
    Check(same, "drenagem parcial: saída contínua e sem repetição");
}

void TestReset() {
    audio::DriftResampler resampler;
    resampler.Reset(1, 1.0);

    std::vector<float> in(20, 1.0f);
    std::vector<float> out(40, 0.0f);
    (void)resampler.Process(in.data(), in.size(), out.data(), out.size());

    resampler.Reset(2, 1.0);
    std::vector<float> stereo(10 * 2, 0.0f);
    for (std::size_t f = 0; f < 10; ++f) {
        stereo[f * 2] = static_cast<float>(f);
        stereo[f * 2 + 1] = -static_cast<float>(f);
    }
    std::vector<float> outStereo(40, 0.0f);
    const std::size_t frames =
        resampler.Process(stereo.data(), 10, outStereo.data(), 40);
    Check(frames == 7, "Reset: 10 quadros -> 7");
    Check(outStereo[0] == 1.0f && outStereo[1] == -1.0f,
          "Reset: estado antigo descartado");
}

void TestClampAndNull() {
    audio::DriftResampler resampler;
    resampler.Reset(1, 1.0);

    resampler.SetRatio(0.0);
    CheckNear(resampler.ratio(), audio::DriftResampler::kMinRatio, 1e-12,
              "ratio mínimo é clampado");
    resampler.SetRatio(100.0);
    CheckNear(resampler.ratio(), audio::DriftResampler::kMaxRatio, 1e-12,
              "ratio máximo é clampado");

    float out[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    Check(resampler.Process(nullptr, 0, out, 4) == 0,
          "Process sem entrada e sem posição pendente devolve 0");
    Check(resampler.Process(nullptr, 0, nullptr, 4) == 0,
          "Process com saída nula devolve 0");

    audio::DriftResampler empty;
    Check(empty.Process(out, 4, out, 4) == 0,
          "resampler não inicializado devolve 0");
}

}  // namespace

int main() {
    TestUnityGain();
    TestStereo();
    TestDownsampleSine();
    TestUpsampleSine();
    TestDriftRatio();
    TestPartialDrain();
    TestReset();
    TestClampAndNull();

    std::printf("%d verificações, %d falha(s)\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
