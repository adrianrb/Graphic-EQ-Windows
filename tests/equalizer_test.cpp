// Teste de host do equalizador de 15 bandas (Graphic-EQ-Windows).
//
// Compilação (ver Makefile, alvo `test`):
//   g++ -std=c++17 -O2 -Wall -Wextra -I src
//       tests/equalizer_test.cpp src/dsp/equalizer.cpp src/dsp/band_plan.cpp
//       -o build/equalizer_test
//
// Sem frameworks, sem windows.h. main() próprio com contador de falhas e
// mensagens em português.

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

#include "dsp/equalizer.h"

namespace {

int g_failures = 0;

void check(bool cond, const char* msg) {
    if (cond) {
        std::printf("  [OK]   %s\n", msg);
    } else {
        std::printf("  [FALHA] %s\n", msg);
        ++g_failures;
    }
}

// Gera um seno interleaved (mesma onda em todos os canais).
std::vector<float> makeSine(int rate, float freq, float amp, int frames) {
    std::vector<float> out(static_cast<std::size_t>(frames) * 2u);
    const double w = 2.0 * M_PI * static_cast<double>(freq) / static_cast<double>(rate);
    for (int i = 0; i < frames; ++i) {
        const float v = amp * static_cast<float>(std::sin(w * static_cast<double>(i)));
        out[static_cast<std::size_t>(i) * 2u + 0u] = v;
        out[static_cast<std::size_t>(i) * 2u + 1u] = v;
    }
    return out;
}

// Gera um seno mono.
std::vector<float> makeMonoSine(int rate, float freq, float amp, int frames) {
    std::vector<float> out(static_cast<std::size_t>(frames));
    const double w = 2.0 * M_PI * static_cast<double>(freq) / static_cast<double>(rate);
    for (int i = 0; i < frames; ++i) {
        out[static_cast<std::size_t>(i)] =
            amp * static_cast<float>(std::sin(w * static_cast<double>(i)));
    }
    return out;
}

// RMS de um único canal (interleaved) a partir de `start`.
float rmsAt(const std::vector<float>& buf, int ch, int start, int frames) {
    if (frames <= 0) return 0.0f;
    double acc = 0.0;
    for (int i = 0; i < frames; ++i) {
        const float v = buf[static_cast<std::size_t>(start + i) * 2u +
                             static_cast<std::size_t>(ch)];
        acc += static_cast<double>(v) * static_cast<double>(v);
    }
    return static_cast<float>(std::sqrt(acc / static_cast<double>(frames)));
}

// RMS de um único canal (interleaved, passo = 2).
float rms(const std::vector<float>& buf, int ch, int frames) {
    return rmsAt(buf, ch, 0, frames);
}

// Pico (máx |amostra|) de um único canal.
float peak(const std::vector<float>& buf, int ch, int frames) {
    float m = 0.0f;
    for (int i = 0; i < frames; ++i) {
        const float v = buf[static_cast<std::size_t>(i) * 2u + static_cast<std::size_t>(ch)];
        const float a = std::fabs(v);
        if (a > m) m = a;
    }
    return m;
}

// Preenche um buffer interleaved com zeros.
std::vector<float> makeZeros(int frames) {
    return std::vector<float>(static_cast<std::size_t>(frames) * 2u, 0.0f);
}

void testPrepareInvalid() {
    std::printf("\n[1] prepare inválido\n");

    {
        dsp::Equalizer eq;
        eq.prepare(0, 2);
        check(!eq.prepared(), "prepare(0,2) -> prepared()==false");
        float buf[4] = {0.1f, 0.1f, 0.1f, 0.1f};
        check(!eq.process(buf, 2), "process() em eq não preparado -> false");
    }
    {
        dsp::Equalizer eq;
        eq.prepare(48000, 0);
        check(!eq.prepared(), "prepare(48000,0) -> prepared()==false");
        float buf[4] = {0.1f, 0.1f, 0.1f, 0.1f};
        check(!eq.process(buf, 2), "process() em eq não preparado -> false");
    }
    {
        dsp::Equalizer eq;
        eq.prepare(48000, 9);
        check(!eq.prepared(), "prepare(48000,9) -> prepared()==false");
        float buf[18] = {};
        check(!eq.process(buf, 2), "process() em eq não preparado -> false");
    }
}

void testFlat() {
    std::printf("\n[2] Flat (ganho 0 dB)\n");
    dsp::Equalizer eq;
    eq.prepare(48000, 2);
    const std::array<float, dsp::Equalizer::kBands> zero = {};
    eq.setGains(zero);
    eq.setAutoHeadroom(false);

    const int rate = 48000;
    const int block = 480;
    const int total = rate; // 1 s
    std::vector<float> in = makeSine(rate, 1000.0f, 0.25f, total);
    std::vector<float> out = in;

    bool anyClip = false;
    for (int off = 0; off < total; off += block) {
        if (eq.process(out.data() + static_cast<std::size_t>(off) * 2u, block))
            anyClip = true;
    }

    const float inRms = rms(in, 0, total);
    const float outRms = rms(out, 0, total);
    const double ratio = (inRms > 0.0f) ? static_cast<double>(outRms) / static_cast<double>(inRms) : 0.0;
    check(!anyClip, "flat: sem clip");
    check(std::fabs(ratio - 1.0) < 0.01,
          ("flat: RMS saída ≈ RMS entrada (razão=" + std::to_string(ratio) + ")").c_str());
}

void testBoost() {
    std::printf("\n[3] Boost +12 dB na banda 8\n");
    dsp::Equalizer eq;
    eq.prepare(48000, 2);
    std::array<float, dsp::Equalizer::kBands> boost = {};
    boost[8] = 12.0f;
    eq.setGains(boost);
    eq.setAutoHeadroom(false);

    const int rate = 48000;
    const int block = 480;
    const int total = rate; // 1 s
    std::vector<float> in = makeSine(rate, 1000.0f, 0.1f, total);
    std::vector<float> out = in;

    bool anyClip = false;
    for (int off = 0; off < total; off += block) {
        if (eq.process(out.data() + static_cast<std::size_t>(off) * 2u, block))
            anyClip = true;
    }

    const int tail = rate / 10; // último 0,1 s
    const float inRms = rmsAt(in, 0, total - tail, tail);
    const float outRms = rmsAt(out, 0, total - tail, tail);
    const double ratio = (inRms > 0.0f) ? static_cast<double>(outRms) / static_cast<double>(inRms) : 0.0;
    check(!anyClip, "boost: sem clip (amplitude 0.1)");
    check(ratio > 3.0 && ratio < 4.5,
          ("boost: ganho entre 3x e 4,5x (razão=" + std::to_string(ratio) + ")").c_str());
}

void testCut() {
    std::printf("\n[4] Cut -120 dB na banda 8\n");
    dsp::Equalizer eq;
    eq.prepare(48000, 2);
    std::array<float, dsp::Equalizer::kBands> cut = {};
    cut[8] = -120.0f;
    eq.setGains(cut);
    eq.setAutoHeadroom(false);

    const int rate = 48000;
    const int block = 480;
    const int total = rate; // 1 s
    // 1 kHz: centro da banda 8, onde o corte de -120 dB deve agir.
    std::vector<float> in = makeSine(rate, 1000.0f, 0.25f, total);
    std::vector<float> out = in;

    for (int off = 0; off < total; off += block) {
        eq.process(out.data() + static_cast<std::size_t>(off) * 2u, block);
    }

    const int tail = rate / 10; // último 0,1 s
    const float inRms = rmsAt(in, 0, total - tail, tail);
    const float outRms = rmsAt(out, 0, total - tail, tail);
    const double ratio = (inRms > 0.0f) ? static_cast<double>(outRms) / static_cast<double>(inRms) : 0.0;
    check(ratio < 0.02,
          ("cut: RMS saída < 2% da entrada (razão=" + std::to_string(ratio) + ")").c_str());
}

void testClip() {
    std::printf("\n[5] Clip com +12 dB e amplitude 0.9\n");
    dsp::Equalizer eq;
    eq.prepare(48000, 2);
    std::array<float, dsp::Equalizer::kBands> boost = {};
    boost[8] = 12.0f;
    eq.setGains(boost);
    eq.setAutoHeadroom(false);

    const int rate = 48000;
    const int block = 480;
    const int total = rate; // 1 s
    std::vector<float> out = makeSine(rate, 1000.0f, 0.9f, total);

    bool anyClip = false;
    for (int off = 0; off < total; off += block) {
        if (eq.process(out.data() + static_cast<std::size_t>(off) * 2u, block))
            anyClip = true;
    }

    bool inRange = true;
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (!(out[i] >= -1.0f && out[i] <= 1.0f)) { inRange = false; break; }
    }

    check(anyClip, "clip: process() retornou true em algum bloco");
    check(inRange, "clip: todas as amostras de saída em [-1,1]");
}

void testHeadroom() {
    std::printf("\n[6] Headroom (preamp) evita clip\n");
    dsp::Equalizer eq;
    eq.prepare(48000, 2);
    std::array<float, dsp::Equalizer::kBands> boost = {};
    boost[8] = 12.0f;
    eq.setGains(boost);
    eq.setAutoHeadroom(true);

    const int rate = 48000;
    const int block = 480;
    const int total = rate * 3 / 10; // 300 ms
    std::vector<float> out = makeSine(rate, 1000.0f, 0.9f, total);

    bool anyClip = false;
    for (int off = 0; off < total; off += block) {
        if (eq.process(out.data() + static_cast<std::size_t>(off) * 2u, block))
            anyClip = true;
    }

    const float pk = peak(out, 0, total);
    check(!anyClip, "headroom: process() não clipou após 300 ms");
    check(pk <= 1.0f,
          ("headroom: pico <= 1,0 (pico=" + std::to_string(pk) + ")").c_str());
}

void testSmoothing() {
    std::printf("\n[7] Suavização do ganho\n");
    dsp::Equalizer eq;
    eq.prepare(48000, 2);
    const std::array<float, dsp::Equalizer::kBands> zero = {};
    eq.setGains(zero);
    eq.setAutoHeadroom(false);

    const int rate = 48000;
    const int block = 480; // 10 ms
    const int total = rate / 2; // 500 ms
    std::vector<float> out = makeSine(rate, 1000.0f, 0.1f, total);

    // Processa o primeiro bloco com ganho 0 (estado inicial).
    eq.process(out.data(), block);
    const float firstRms = rms(out, 0, block);

    // Aplica +12 dB e continua processando; mede o RMS após 200 ms.
    std::array<float, dsp::Equalizer::kBands> boost = {};
    boost[8] = 12.0f;
    eq.setGains(boost);

    for (int off = block; off < total; off += block) {
        eq.process(out.data() + static_cast<std::size_t>(off) * 2u, block);
    }
    const float laterRms = rmsAt(out, 0, total - block, block);

    check(firstRms < laterRms,
          ("suavização: RMS do 1º bloco < RMS após 200 ms (" +
           std::to_string(firstRms) + " < " + std::to_string(laterRms) + ")").c_str());
}

void testNullAudio() {
    std::printf("\n[8] Áudio nulo\n");
    dsp::Equalizer eq;
    eq.prepare(48000, 2);
    const std::array<float, dsp::Equalizer::kBands> zero = {};
    eq.setGains(zero);

    check(!eq.process(nullptr, 10), "process(nullptr,10) -> false");

    std::vector<float> buf(4, 0.1f);
    check(!eq.process(buf.data(), 0), "process(buffer,0) -> false");
}

void testReset() {
    std::printf("\n[9] Reset limpa o estado\n");
    dsp::Equalizer eq;
    eq.prepare(48000, 2);
    const std::array<float, dsp::Equalizer::kBands> zero = {};
    eq.setGains(zero);
    eq.setAutoHeadroom(false);

    // Processa um seno para carregar o estado dos filtros.
    std::vector<float> sine = makeSine(48000, 1000.0f, 0.25f, 480);
    eq.process(sine.data(), 480);

    eq.reset();

    // Após reset, zeros de entrada devem produzir exatamente zero na saída.
    std::vector<float> zeros = makeZeros(480);
    eq.process(zeros.data(), 480);

    bool allZero = true;
    for (std::size_t i = 0; i < zeros.size(); ++i) {
        if (zeros[i] != 0.0f) { allZero = false; break; }
    }
    check(allZero, "reset: saída exatamente zero após reset + zeros");
}

void test32kMono() {
    std::printf("\n[10] 32 kHz mono, todos os ganhos +12 dB\n");
    dsp::Equalizer eq;
    eq.prepare(32000, 1);
    std::array<float, dsp::Equalizer::kBands> boost = {};
    for (int i = 0; i < dsp::Equalizer::kBands; ++i) boost[i] = 12.0f;
    eq.setGains(boost);
    eq.setAutoHeadroom(false);

    const int rate = 32000;
    const int block = 320; // 10 ms
    const int total = rate / 2; // 0,5 s
    std::vector<float> out = makeMonoSine(rate, 1000.0f, 0.05f, total);

    for (int off = 0; off < total; off += block) {
        eq.process(out.data() + static_cast<std::size_t>(off), block);
    }

    bool finite = true;
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (!std::isfinite(out[i])) { finite = false; break; }
    }
    check(finite, "32k mono: todas as amostras finitas (sem NaN/Inf)");
}

void testClamp() {
    std::printf("\n[11] Clamp de setGains\n");
    dsp::Equalizer eq;
    eq.prepare(48000, 2);

    std::array<float, dsp::Equalizer::kBands> g = {};
    g[0] = -999.0f;
    g[1] = 999.0f;
    eq.setGains(g);

    const auto got = eq.gains();
    check(std::fabs(got[0] - dsp::Equalizer::kMinGainDb) < 1e-3f,
          "clamp: -999 -> -120 dB");
    check(std::fabs(got[1] - dsp::Equalizer::kMaxGainDb) < 1e-3f,
          "clamp: +999 -> +12 dB");
}

void testChannel2() {
    std::printf("\n[12] Canal 2 (L/R)\n");
    dsp::Equalizer eq;
    eq.prepare(48000, 2);
    const std::array<float, dsp::Equalizer::kBands> zero = {};
    eq.setGains(zero);
    eq.setAutoHeadroom(false);

    const int rate = 48000;
    const int block = 480;
    const int total = rate / 2; // 500 ms

    // L com seno, R com zero: valida ausência de vazamento entre canais.
    std::vector<float> buf(static_cast<std::size_t>(total) * 2u, 0.0f);
    const double w = 2.0 * M_PI * 1000.0 / static_cast<double>(rate);
    for (int i = 0; i < total; ++i) {
        buf[static_cast<std::size_t>(i) * 2u + 0u] =
            0.25f * static_cast<float>(std::sin(w * static_cast<double>(i)));
        buf[static_cast<std::size_t>(i) * 2u + 1u] = 0.0f;
    }

    for (int off = 0; off < total; off += block) {
        eq.process(buf.data() + static_cast<std::size_t>(off) * 2u, block);
    }

    const float lRms = rms(buf, 0, total);
    const float rRms = rms(buf, 1, total);
    check(lRms > 0.0f, "canal 2: L tem sinal (RMS > 0)");
    check(rRms < 1e-6f,
          ("canal 2: R continua zero (RMS=" + std::to_string(rRms) + ")").c_str());

    // Mesmo sinal em L e R: RMS parecidos (mesmo tratamento por canal).
    eq.reset();
    std::vector<float> both = makeSine(rate, 1000.0f, 0.25f, total);
    for (int off = 0; off < total; off += block) {
        eq.process(both.data() + static_cast<std::size_t>(off) * 2u, block);
    }
    const float lRms2 = rms(both, 0, total);
    const float rRms2 = rms(both, 1, total);
    const double diff = std::fabs(static_cast<double>(lRms2) - static_cast<double>(rRms2));
    check(diff < 1e-4,
          ("canal 2: L e R recebem o mesmo tratamento (|ΔRMS|=" + std::to_string(diff) + ")").c_str());
}

}  // namespace

int main() {
    std::printf("=== Testes do equalizador de 15 bandas ===\n");

    testPrepareInvalid();
    testFlat();
    testBoost();
    testCut();
    testClip();
    testHeadroom();
    testSmoothing();
    testNullAudio();
    testReset();
    test32kMono();
    testClamp();
    testChannel2();

    std::printf("\n=== Resultado: %d falha(s) ===\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
