// Motor do equalizador global: captura o cabo virtual, aplica 15 biquads e
// reproduz no dispositivo físico escolhido. Roda em uma thread própria.
#pragma once
#include <array>
#include <cstddef>
#include <string>

namespace audio {

inline constexpr int kEqBands = 15;

struct EqEngineConfig {
    std::wstring inputId;
    std::wstring outputId;
    std::array<float, kEqBands> gains{};
    bool enabled = true;
};

// Abre os streams e inicia a thread. Bloqueia até o motor estar pronto (ou
// falhar). Em caso de erro, devolve false e preenche `error`.
bool EqStart(const EqEngineConfig& config, std::wstring* error);
void EqStop();

bool EqRunning();
bool EqEnabled();

// Thread-safe: o motor aplica os ganhos suavemente no próximo bloco.
void EqSetGains(const std::array<float, kEqBands>& gains);
void EqSetEnabled(bool enabled);

// Latch de clip de ~1 s, atualizado na thread de áudio.
bool EqClipLatched();

// Último erro do motor (vazio se nunca falhou).
std::wstring EqLastError();

int EqCaptureRate();
int EqRenderRate();

// Consome amostras mono pós-EQ para o display (SPSC; chamar na thread da UI).
// Retorna quantas amostras foram escritas em `mono`.
std::size_t EqReadTap(float* mono, std::size_t maxFrames);

}  // namespace audio
