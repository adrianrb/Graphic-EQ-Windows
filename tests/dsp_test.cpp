// Teste de host do DSP (sem Win32): FFT, bandas e escala.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "dsp/band_plan.h"
#include "dsp/envelope.h"
#include "dsp/spectrum.h"

namespace {

int gFailures = 0;

void check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FALHOU: %s\n", message);
        ++gFailures;
    }
}

void testBandPlan() {
    const auto c15 = dsp::BandPlan::centers(15);
    check(c15.size() == 15, "15 centros");
    check(std::fabs(c15.front() - 25.0f) < 0.001f, "primeiro centro = 25 Hz");
    check(std::fabs(c15.back() - 16000.0f) < 0.001f, "ultimo centro = 16 kHz");

    const auto e15 = dsp::BandPlan::edges(c15);
    check(e15.size() == 16, "16 bordas");
    for (size_t i = 1; i < e15.size(); ++i) {
        check(e15[i] > e15[i - 1], "bordas monotonas");
    }

    check(dsp::BandPlan::label(25.0f) == L"25", "label 25");
    check(dsp::BandPlan::label(1000.0f) == L"1k", "label 1k");
    check(dsp::BandPlan::label(2500.0f) == L"2,5k", "label 2,5k");
    check(dsp::BandPlan::label(16000.0f) == L"16k", "label 16k");

    check(dsp::BandPlan::clampBands(1) == 3, "clamp minimo");
    check(dsp::BandPlan::clampBands(99) == 19, "clamp maximo");
}

void testSine() {
    constexpr int rate = 48000;
    constexpr int total = rate;   // 1 segundo
    std::vector<float> samples(static_cast<size_t>(total));
    for (int i = 0; i < total; ++i) {
        samples[static_cast<size_t>(i)] =
            0.5f * std::sin(2.0f * 3.14159265358979323846f * 1000.0f * i /
                            rate);
    }

    dsp::SpectrumAnalyzer analyzer(rate, 15);
    std::vector<float> levels;
    bool produced = false;
    for (int pos = 0; pos < total; pos += 480) {
        const int n = std::min(480, total - pos);
        if (analyzer.feed(samples.data() + pos, static_cast<size_t>(n),
                          levels)) {
            produced = true;
        }
    }

    check(produced, "seno produz quadro de FFT");
    check(levels.size() == 15, "15 niveis");
    if (levels.size() == 15) {
        const auto maxIt = std::max_element(levels.begin(), levels.end());
        const int maxBand = static_cast<int>(maxIt - levels.begin());
        std::printf("seno 1 kHz: banda=%d nivel=%.3f\n", maxBand,
                    static_cast<double>(*maxIt));
        check(maxBand == 8, "1 kHz cai na banda 8");
        check(*maxIt > 0.5f, "nivel do seno > 0,5");
        check(levels.front() < *maxIt, "25 Hz menor que o pico");
        check(levels.back() < *maxIt, "16 kHz menor que o pico");
    }

    // Silencio: todos os níveis devem voltar a zero.
    analyzer.reset(rate);
    std::vector<float> silence(static_cast<size_t>(480), 0.0f);
    for (int i = 0; i < 120; ++i) {
        analyzer.feed(silence.data(), silence.size(), levels);
    }
    float maxSilence = 0.0f;
    for (float v : levels) {
        maxSilence = std::max(maxSilence, v);
    }
    check(maxSilence < 0.001f, "silencio zera os niveis");
}

void testEnvelope() {
    const std::vector<float> rawOn = { 1.0f, 0.0f };
    const std::vector<float> rawOff = { 0.0f, 0.0f };
    std::vector<float> display;
    std::vector<float> peak;
    std::vector<std::uint64_t> peakAt;

    bool active = dsp::UpdateLevels(rawOn, 1.0f, 0.035f, 1000, display, peak,
                                    peakAt);
    check(active, "ataque ativa o envelope");
    check(display.size() == 2, "envelope dimensiona display");
    check(std::fabs(display[0] - 0.632f) < 0.02f, "ataque de 35 ms ~ 63%");
    check(display[1] == 0.0f, "banda sem sinal fica em zero");

    for (int i = 1; i <= 20; ++i) {
        active = dsp::UpdateLevels(rawOn, 1.0f, 0.035f,
                                   1000 + static_cast<std::uint64_t>(i) * 35,
                                   display, peak, peakAt);
    }
    check(active, "sinal continuo mantem o envelope ativo");
    check(display[0] > 0.99f, "ataque converge para 1");
    check(peak[0] > 0.99f, "pico acompanha o ataque");

    // Hold de 350 ms: tres passos de 100 ms ainda seguram o pico.
    std::uint64_t now = 1700;
    for (int i = 0; i < 3; ++i) {
        now += 100;
        active = dsp::UpdateLevels(rawOff, 1.0f, 0.1f, now, display, peak,
                                   peakAt);
        check(active, "pico mantem o envelope ativo durante o hold");
        check(peak[0] > 0.99f, "pico fica em hold por 350 ms");
    }
    check(display[0] < 0.37f, "queda de 100 ms passa por ~37%");

    // Depois do hold, o pico cai 0.55/s e o nivel some.
    bool fell = false;
    for (int i = 0; i < 30; ++i) {
        now += 100;
        active = dsp::UpdateLevels(rawOff, 1.0f, 0.1f, now, display, peak,
                                   peakAt);
        if (peak[0] < 0.99f) {
            fell = true;
        }
    }
    check(fell, "pico comeca a cair depois do hold");
    check(!active, "silencio desativa o envelope");
    check(display[0] == 0.0f, "nivel zera no silencio");
    check(peak[0] == 0.0f, "pico zera no silencio");

    // Redimensionamento: display/peak/peakAt menores que raw.
    std::vector<float> raw3(3, 0.5f);
    display.resize(2);
    peak.resize(2);
    peakAt.resize(2);
    active = dsp::UpdateLevels(raw3, 1.0f, 0.035f, now + 35, display, peak,
                               peakAt);
    check(active, "redimensionamento continua ativo");
    check(display.size() == 3 && peak.size() == 3 && peakAt.size() == 3,
          "envelope redimensiona os tres vetores");
}

void testSampleRates() {
    constexpr float kSineHz = 1000.0f;
    constexpr float kAmplitude = 0.5f;
    const int rates[] = { 44100, 96000, 48000 };
    const int bandCounts[] = { 15, 3, 19 };

    for (int rate : rates) {
        for (int bands : bandCounts) {
            std::vector<float> samples(static_cast<size_t>(rate));
            for (int i = 0; i < rate; ++i) {
                samples[static_cast<size_t>(i)] =
                    kAmplitude * std::sin(2.0f * 3.14159265358979323846f *
                                          kSineHz * i / rate);
            }

            dsp::SpectrumAnalyzer analyzer(rate, bands);
            std::vector<float> levels;
            bool produced = false;
            const int chunk = std::max(1, rate / 100);
            for (int pos = 0; pos < rate; pos += chunk) {
                const int n = std::min(chunk, rate - pos);
                if (analyzer.feed(samples.data() + pos,
                                  static_cast<size_t>(n), levels)) {
                    produced = true;
                }
            }

            check(produced, "taxa de amostragem produz FFT");
            check(levels.size() == static_cast<size_t>(bands),
                  "taxa de amostragem mantem as bandas");
            if (levels.size() == static_cast<size_t>(bands)) {
                const auto maxIt = std::max_element(levels.begin(),
                                                    levels.end());
                const int maxBand = static_cast<int>(maxIt - levels.begin());
                check(*maxIt > 0.5f, "seno de 1 kHz tem nivel > 0,5");

                const auto centers = dsp::BandPlan::centers(bands);
                const auto edges = dsp::BandPlan::edges(centers);
                bool found = false;
                for (size_t i = 0; i + 1 < edges.size(); ++i) {
                    if (edges[i] <= kSineHz && kSineHz < edges[i + 1]) {
                        found = true;
                        check(maxBand == static_cast<int>(i),
                              "1 kHz cai na banda esperada");
                    }
                }
                check(found, "1 kHz esta dentro do plano de bandas");
            }
        }
    }
}

void testBacklog() {
    constexpr int rate = 48000;
    std::vector<float> samples(static_cast<size_t>(rate));
    for (int i = 0; i < rate; ++i) {
        samples[static_cast<size_t>(i)] =
            0.5f * std::sin(2.0f * 3.14159265358979323846f * 1000.0f * i /
                            rate);
    }

    dsp::SpectrumAnalyzer analyzer(rate, 15);
    std::vector<float> levels;
    const bool produced = analyzer.feed(samples.data(), samples.size(), levels);
    check(produced, "backlog grande ainda produz FFT");
    check(levels.size() == 15, "backlog mantem 15 bandas");
    if (levels.size() == 15) {
        check(*std::max_element(levels.begin(), levels.end()) > 0.5f,
              "backlog mantem o pico do seno");
    }
}

void testLabelBoundaries() {
    check(dsp::BandPlan::label(994.0f) == L"994", "label 994");
    check(dsp::BandPlan::label(995.0f) == L"1k", "label 995");
    check(dsp::BandPlan::label(9999.0f) == L"10k", "label 9999");
}

}  // namespace

int main() {
    testBandPlan();
    testSine();
    testEnvelope();
    testSampleRates();
    testBacklog();
    testLabelBoundaries();
    if (gFailures == 0) {
        std::printf("OK: testes de DSP passaram\n");
        return EXIT_SUCCESS;
    }
    std::fprintf(stderr, "%d teste(s) falharam\n", gFailures);
    return EXIT_FAILURE;
}
