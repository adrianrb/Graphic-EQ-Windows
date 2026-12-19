#pragma once
#include <cstddef>

namespace audio {

enum class SampleFormat { Float32, Int16, Int24, Int32, Unsupported };

std::size_t BytesPerSample(SampleFormat format);

// Decodifica `frames * channels` amostras interleaved para float (-1..1).
// Se o formato for inválido ou `src` for nulo, preenche `dst` com zeros.
// `src` e `dst` não podem se sobrepor.
void Decode(SampleFormat format, const unsigned char* src,
            std::size_t frames, int channels, float* dst);

// Codifica `frames * channels` amostras float (-1..1) para o formato.
// Valores fora de -1..1 são clampados; arredondamento para o inteiro mais próximo.
// Se `src` for nulo, preenche `dst` com zeros. Formato inválido não grava nada.
// `src` e `dst` não podem se sobrepor.
void Encode(SampleFormat format, const float* src,
            std::size_t frames, int channels, unsigned char* dst);

// Converte qualquer número de canais para estéreo interleaved:
// 1 canal -> duplica; 2 canais -> copia; >2 -> usa os dois primeiros.
void ToStereo(const float* src, int channels, std::size_t frames, float* dst);

// Converte estéreo interleaved para `channels` canais:
// 1 canal -> média (L+R)/2; 2 canais -> copia; >2 -> L/R e demais canais zero.
void FromStereo(const float* src, std::size_t frames, int channels, float* dst);

// Mono para análise: por frame, o canal de maior valor absoluto (preserva o sinal).
void StereoToMono(const float* src, std::size_t frames, float* dst);

}  // namespace audio
