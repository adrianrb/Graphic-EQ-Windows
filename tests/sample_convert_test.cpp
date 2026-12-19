// Teste de host da conversão de amostras do WASAPI shared mode.
//
// Compilação (ver Makefile, alvo `test`):
//   g++ -std=c++17 -O2 -Wall -Wextra -I src
//       tests/sample_convert_test.cpp src/audio/sample_convert.cpp
//       -o build/sample_convert_test

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "audio/sample_convert.h"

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

void CheckNear(float got, float want, float tol, const char* what) {
    const bool ok = std::fabs(got - want) <= tol;
    ++gChecks;
    if (!ok) {
        ++gFailures;
        std::printf("FALHA: %s (got %.9f, want %.9f, tol %.9f)\n", what, got,
                    want, tol);
    }
}

std::int16_t ReadI16(const unsigned char* p) {
    std::int16_t v = 0;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

std::int32_t ReadI32(const unsigned char* p) {
    std::int32_t v = 0;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

void TestBytesPerSample() {
    using audio::SampleFormat;
    Check(audio::BytesPerSample(SampleFormat::Float32) == 4, "Float32 = 4 bytes");
    Check(audio::BytesPerSample(SampleFormat::Int16) == 2, "Int16 = 2 bytes");
    Check(audio::BytesPerSample(SampleFormat::Int24) == 3, "Int24 = 3 bytes");
    Check(audio::BytesPerSample(SampleFormat::Int32) == 4, "Int32 = 4 bytes");
    Check(audio::BytesPerSample(SampleFormat::Unsupported) == 0,
          "Unsupported = 0 bytes");
}

void TestFloat32RoundTrip() {
    const float input[] = {-1.0f, -0.75f, -0.5f, -0.125f, 0.0f,
                           0.125f, 0.5f, 0.75f, 1.0f};
    const std::size_t frames = sizeof(input) / sizeof(input[0]);
    std::vector<unsigned char> raw(frames * sizeof(float));
    std::vector<float> output(frames, 0.0f);

    audio::Encode(audio::SampleFormat::Float32, input, frames, 1, raw.data());
    Check(std::memcmp(raw.data(), input, sizeof(input)) == 0,
          "Float32 encode copia os bits");
    audio::Decode(audio::SampleFormat::Float32, raw.data(), frames, 1,
                  output.data());
    Check(std::memcmp(output.data(), input, sizeof(input)) == 0,
          "Float32 decode copia os bits");
}

void TestInt16() {
    const float in[] = {-1.0f, 1.0f, 0.5f, -0.5f};
    unsigned char raw[sizeof(in) / sizeof(in[0]) * 2] = {};
    audio::Encode(audio::SampleFormat::Int16, in, 4, 1, raw);

    Check(ReadI16(raw) == -32768, "Int16 -1.0 -> -32768");
    Check(ReadI16(raw + 2) == 32767, "Int16 1.0 -> 32767");
    Check(ReadI16(raw + 4) == 16384, "Int16 0.5 -> 16384");
    Check(ReadI16(raw + 6) == -16384, "Int16 -0.5 -> -16384");

    const unsigned char maxRaw[2] = {0xFF, 0x7F};
    float out = 0.0f;
    audio::Decode(audio::SampleFormat::Int16, maxRaw, 1, 1, &out);
    CheckNear(out, 1.0f, 1e-4f, "Int16 32767 decodifica ~1.0");
}

void TestInt24() {
    const float in[] = {0.5f, 0.25f, -1.0f};
    unsigned char raw[9] = {};
    audio::Encode(audio::SampleFormat::Int24, in, 3, 1, raw);

    Check(raw[0] == 0x00 && raw[1] == 0x00 && raw[2] == 0x40,
          "Int24 0.5 -> 0x400000 little-endian");
    Check(raw[3] == 0x00 && raw[4] == 0x00 && raw[5] == 0x20,
          "Int24 0.25 -> 0x200000 little-endian");
    Check(raw[6] == 0x00 && raw[7] == 0x00 && raw[8] == 0x80,
          "Int24 -1.0 -> 0x800000 little-endian");

    const unsigned char negOne[3] = {0xFF, 0xFF, 0xFF};
    float out = 0.0f;
    audio::Decode(audio::SampleFormat::Int24, negOne, 1, 1, &out);
    CheckNear(out, -1.0f / 8388608.0f, 1e-10f,
              "Int24 0xFFFFFF sign-extend = -1 LSB");

    const unsigned char minRaw[3] = {0x00, 0x00, 0x80};
    audio::Decode(audio::SampleFormat::Int24, minRaw, 1, 1, &out);
    CheckNear(out, -1.0f, 1e-6f, "Int24 0x800000 = -1.0");
}

void TestInt32() {
    const float in[] = {-1.0f, 1.0f, 0.0f};
    unsigned char raw[12] = {};
    audio::Encode(audio::SampleFormat::Int32, in, 3, 1, raw);

    Check(ReadI32(raw) == -2147483648, "Int32 -1.0 -> -2147483648");
    Check(ReadI32(raw + 4) == 2147483647, "Int32 1.0 -> 2147483647");
    Check(ReadI32(raw + 8) == 0, "Int32 0.0 -> 0");

    std::vector<float> out(3, 0.0f);
    audio::Decode(audio::SampleFormat::Int32, raw, 3, 1, out.data());
    CheckNear(out[0], -1.0f, 1e-6f, "Int32 decode -1.0");
    CheckNear(out[1], 1.0f, 1e-6f, "Int32 decode 1.0");
    CheckNear(out[2], 0.0f, 1e-6f, "Int32 decode 0.0");
}

void TestClamp() {
    const float in[] = {2.0f, -2.0f};
    unsigned char raw16[4] = {};
    unsigned char raw24[6] = {};
    unsigned char raw32[8] = {};

    audio::Encode(audio::SampleFormat::Int16, in, 2, 1, raw16);
    Check(ReadI16(raw16) == 32767, "Int16 clamp +2.0");
    Check(ReadI16(raw16 + 2) == -32768, "Int16 clamp -2.0");

    audio::Encode(audio::SampleFormat::Int24, in, 2, 1, raw24);
    Check(raw24[0] == 0xFF && raw24[1] == 0xFF && raw24[2] == 0x7F,
          "Int24 clamp +2.0");
    Check(raw24[3] == 0x00 && raw24[4] == 0x00 && raw24[5] == 0x80,
          "Int24 clamp -2.0");

    audio::Encode(audio::SampleFormat::Int32, in, 2, 1, raw32);
    Check(ReadI32(raw32) == 2147483647, "Int32 clamp +2.0");
    Check(ReadI32(raw32 + 4) == -2147483648, "Int32 clamp -2.0");
}

void TestChannelMaps() {
    const float mono[] = {0.1f, 0.2f};
    float stereo[4] = {};
    audio::ToStereo(mono, 1, 2, stereo);
    Check(stereo[0] == 0.1f && stereo[1] == 0.1f && stereo[2] == 0.2f &&
              stereo[3] == 0.2f,
          "ToStereo mono duplica");

    const float inStereo[] = {0.3f, -0.3f};
    audio::ToStereo(inStereo, 2, 1, stereo);
    Check(stereo[0] == 0.3f && stereo[1] == -0.3f, "ToStereo estéreo copia");

    const float surround[] = {1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f};
    audio::ToStereo(surround, 6, 1, stereo);
    Check(stereo[0] == 1.0f && stereo[1] == 2.0f,
          "ToStereo 5.1 usa os dois primeiros");

    const float lr[] = {0.5f, -0.25f, 0.75f, 0.125f};
    float monoOut[2] = {};
    audio::FromStereo(lr, 2, 1, monoOut);
    CheckNear(monoOut[0], 0.125f, 1e-6f, "FromStereo mono = média");
    CheckNear(monoOut[1], 0.4375f, 1e-6f, "FromStereo mono = média 2");

    float stereoOut[4] = {};
    audio::FromStereo(lr, 2, 2, stereoOut);
    Check(stereoOut[0] == 0.5f && stereoOut[1] == -0.25f &&
              stereoOut[2] == 0.75f && stereoOut[3] == 0.125f,
          "FromStereo estéreo copia");

    float surroundOut[12] = {};
    audio::FromStereo(lr, 2, 6, surroundOut);
    Check(surroundOut[0] == 0.5f && surroundOut[1] == -0.25f &&
              surroundOut[2] == 0.0f && surroundOut[3] == 0.0f &&
              surroundOut[4] == 0.0f && surroundOut[5] == 0.0f,
          "FromStereo 5.1 preenche o resto com zero");
}

void TestStereoToMono() {
    const float outOfPhase[] = {0.5f, -0.5f, 0.25f, 0.125f};
    float mono[2] = {};
    audio::StereoToMono(outOfPhase, 2, mono);
    Check(mono[0] == 0.5f, "StereoToMono L=-R preserva |L|");
    Check(mono[1] == 0.25f, "StereoToMono escolhe o maior absoluto");
}

void TestUnsupportedAndNull() {
    const unsigned char garbage[8] = {0xAA, 0xAA, 0xAA, 0xAA,
                                      0xAA, 0xAA, 0xAA, 0xAA};
    float out[2] = {1.0f, 1.0f};
    audio::Decode(audio::SampleFormat::Unsupported, garbage, 2, 1, out);
    Check(out[0] == 0.0f && out[1] == 0.0f,
          "Decode Unsupported zera o destino");

    unsigned char untouched[8];
    std::memset(untouched, 0xAA, sizeof(untouched));
    audio::Encode(audio::SampleFormat::Unsupported, out, 2, 1, untouched);
    bool unchanged = true;
    for (unsigned char b : untouched) {
        if (b != 0xAA) unchanged = false;
    }
    Check(unchanged, "Encode Unsupported não grava nada");

    float zero[2] = {1.0f, 1.0f};
    audio::Decode(audio::SampleFormat::Float32, nullptr, 2, 1, zero);
    Check(zero[0] == 0.0f && zero[1] == 0.0f,
          "Decode com src nulo zera o destino");

    unsigned char raw16[4];
    std::memset(raw16, 0xAA, sizeof(raw16));
    audio::Encode(audio::SampleFormat::Int16, nullptr, 2, 1, raw16);
    Check(raw16[0] == 0 && raw16[1] == 0 && raw16[2] == 0 && raw16[3] == 0,
          "Encode com src nulo zera o destino");

    // Ponteiros nulos não podem causar escrita/crash.
    audio::Decode(audio::SampleFormat::Int16, nullptr, 2, 1, nullptr);
    audio::Encode(audio::SampleFormat::Int16, nullptr, 2, 1, nullptr);
    audio::ToStereo(nullptr, 2, 2, nullptr);
    audio::FromStereo(nullptr, 2, 2, nullptr);
    audio::StereoToMono(nullptr, 2, nullptr);
    Check(true, "funções aceitam ponteiros nulos sem crashar");
}

}  // namespace

int main() {
    TestBytesPerSample();
    TestFloat32RoundTrip();
    TestInt16();
    TestInt24();
    TestInt32();
    TestClamp();
    TestChannelMaps();
    TestStereoToMono();
    TestUnsupportedAndNull();

    std::printf("%d verificações, %d falha(s)\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
