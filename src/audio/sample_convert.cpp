// Conversão de amostras PCM/float do WASAPI shared mode.
// Sem dependências externas e sem windows.h para poder ser testado no host.

#include "sample_convert.h"

#include <cmath>
#include <cstdint>
#include <cstring>

namespace audio {

std::size_t BytesPerSample(SampleFormat format) {
    switch (format) {
        case SampleFormat::Float32: return 4;
        case SampleFormat::Int16:   return 2;
        case SampleFormat::Int24:   return 3;
        case SampleFormat::Int32:   return 4;
        default:                    return 0;
    }
}

void Decode(SampleFormat format, const unsigned char* src,
            std::size_t frames, int channels, float* dst) {
    if (frames == 0 || channels <= 0 || dst == nullptr) return;

    const std::size_t total = frames * static_cast<std::size_t>(channels);

    // Sem origem válida, o destino vira silêncio.
    if (src == nullptr) {
        std::memset(dst, 0, total * sizeof(float));
        return;
    }

    switch (format) {
        case SampleFormat::Float32: {
            // O WASAPI usa float32 nativo; copia bit a bit.
            std::memcpy(dst, src, total * sizeof(float));
            break;
        }
        case SampleFormat::Int16: {
            for (std::size_t i = 0; i < total; ++i) {
                const int16_t v = static_cast<int16_t>(
                    static_cast<uint16_t>(src[i * 2]) |
                    (static_cast<uint16_t>(src[i * 2 + 1]) << 8));
                dst[i] = static_cast<float>(v) / 32768.0f;
            }
            break;
        }
        case SampleFormat::Int24: {
            for (std::size_t i = 0; i < total; ++i) {
                const unsigned char* p = src + i * 3;
                int32_t v = static_cast<int32_t>(p[0]) |
                            (static_cast<int32_t>(p[1]) << 8) |
                            (static_cast<int32_t>(p[2]) << 16);
                // Sign-extend de 24 para 32 bits.
                if (v & 0x800000) v |= ~0xFFFFFF;
                dst[i] = static_cast<float>(v) / 8388608.0f;
            }
            break;
        }
        case SampleFormat::Int32: {
            for (std::size_t i = 0; i < total; ++i) {
                const int32_t v = static_cast<int32_t>(
                    static_cast<uint32_t>(src[i * 4]) |
                    (static_cast<uint32_t>(src[i * 4 + 1]) << 8) |
                    (static_cast<uint32_t>(src[i * 4 + 2]) << 16) |
                    (static_cast<uint32_t>(src[i * 4 + 3]) << 24));
                dst[i] = static_cast<float>(v) / 2147483648.0f;
            }
            break;
        }
        default: {
            std::memset(dst, 0, total * sizeof(float));
            break;
        }
    }
}

void Encode(SampleFormat format, const float* src,
            std::size_t frames, int channels, unsigned char* dst) {
    if (frames == 0 || channels <= 0 || dst == nullptr) return;

    const std::size_t total = frames * static_cast<std::size_t>(channels);

    // Sem origem válida, nada é escrito e o destino continua silêncio.
    if (src == nullptr) {
        const std::size_t bytes = total * BytesPerSample(format);
        if (bytes > 0) std::memset(dst, 0, bytes);
        return;
    }

    switch (format) {
        case SampleFormat::Float32: {
            std::memcpy(dst, src, total * sizeof(float));
            break;
        }
        case SampleFormat::Int16: {
            for (std::size_t i = 0; i < total; ++i) {
                float v = src[i];
                if (v > 1.0f) v = 1.0f;
                if (v < -1.0f) v = -1.0f;
                // Escala 32768 (inversa do decode); o positivo satura em 32767.
                int32_t iv = static_cast<int32_t>(std::lround(v * 32768.0f));
                if (iv > 32767) iv = 32767;
                if (iv < -32768) iv = -32768;
                const int16_t s = static_cast<int16_t>(iv);
                dst[i * 2]     = static_cast<unsigned char>(s & 0xFF);
                dst[i * 2 + 1] = static_cast<unsigned char>((s >> 8) & 0xFF);
            }
            break;
        }
        case SampleFormat::Int24: {
            for (std::size_t i = 0; i < total; ++i) {
                float v = src[i];
                if (v > 1.0f) v = 1.0f;
                if (v < -1.0f) v = -1.0f;
                int32_t iv = static_cast<int32_t>(std::lround(v * 8388608.0f));
                if (iv > 8388607) iv = 8388607;
                if (iv < -8388608) iv = -8388608;
                unsigned char* p = dst + i * 3;
                p[0] = static_cast<unsigned char>(iv & 0xFF);
                p[1] = static_cast<unsigned char>((iv >> 8) & 0xFF);
                p[2] = static_cast<unsigned char>((iv >> 16) & 0xFF);
            }
            break;
        }
        case SampleFormat::Int32: {
            for (std::size_t i = 0; i < total; ++i) {
                double v = static_cast<double>(src[i]);
                if (v > 1.0) v = 1.0;
                if (v < -1.0) v = -1.0;
                int64_t iv =
                    static_cast<int64_t>(std::lround(v * 2147483648.0));
                if (iv > 2147483647LL) iv = 2147483647LL;
                if (iv < -2147483648LL) iv = -2147483648LL;
                const int32_t s = static_cast<int32_t>(iv);
                dst[i * 4]     = static_cast<unsigned char>(s & 0xFF);
                dst[i * 4 + 1] = static_cast<unsigned char>((s >> 8) & 0xFF);
                dst[i * 4 + 2] = static_cast<unsigned char>((s >> 16) & 0xFF);
                dst[i * 4 + 3] = static_cast<unsigned char>((s >> 24) & 0xFF);
            }
            break;
        }
        default:
            // Formato desconhecido: não há tamanho de amostra para gravar.
            break;
    }
}

void ToStereo(const float* src, int channels, std::size_t frames, float* dst) {
    if (src == nullptr || dst == nullptr || channels <= 0) return;

    for (std::size_t f = 0; f < frames; ++f) {
        const float* s = src + f * static_cast<std::size_t>(channels);
        // 1 canal duplica; 2 ou mais usam os dois primeiros.
        const float l = s[0];
        const float r = (channels == 1) ? s[0] : s[1];
        dst[f * 2]     = l;
        dst[f * 2 + 1] = r;
    }
}

void FromStereo(const float* src, std::size_t frames, int channels, float* dst) {
    if (src == nullptr || dst == nullptr || channels <= 0) return;

    for (std::size_t f = 0; f < frames; ++f) {
        const float l = src[f * 2];
        const float r = src[f * 2 + 1];
        float* d = dst + f * static_cast<std::size_t>(channels);
        if (channels == 1) {
            d[0] = (l + r) * 0.5f;
        } else {
            d[0] = l;
            d[1] = r;
            for (int c = 2; c < channels; ++c) d[c] = 0.0f;
        }
    }
}

void StereoToMono(const float* src, std::size_t frames, float* dst) {
    if (src == nullptr || dst == nullptr) return;

    for (std::size_t f = 0; f < frames; ++f) {
        const float l = src[f * 2];
        const float r = src[f * 2 + 1];
        // Preserva o sinal: um estéreo fora de fase não vira silêncio.
        dst[f] = (std::fabs(l) >= std::fabs(r)) ? l : r;
    }
}

}  // namespace audio
