// Stream WASAPI shared mode: captura um endpoint de entrada ou reproduz em um
// endpoint de saída, sempre convertendo para/de estéreo float interleaved.
#pragma once
#include <windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <mmreg.h>

#include <cstddef>
#include <string>
#include <vector>

#include "audio/sample_convert.h"

namespace audio {

class WasapiStream {
public:
    WasapiStream() = default;
    ~WasapiStream();

    WasapiStream(const WasapiStream&) = delete;
    WasapiStream& operator=(const WasapiStream&) = delete;

    // Abre o endpoint com callback por evento. `capture` escolhe a direção.
    bool Open(const std::wstring& deviceId, bool capture, std::wstring* error);
    void Close();

    bool Start(std::wstring* error);
    void Stop();

    bool IsOpen() const { return client_ != nullptr; }
    bool IsCapture() const { return capture_; }
    HANDLE Event() const { return event_; }

    int SampleRate() const { return sampleRate_; }
    int Channels() const { return channels_; }
    SampleFormat Format() const { return format_; }
    UINT32 BufferFrames() const { return bufferFrames_; }

    // Quantos quadros o render aceita agora (buffer - padding).
    UINT32 RenderAvailable() const;

    // Captura um pacote e entrega estéreo float. Retorna false em erro.
    // `frames` pode ser 0 quando não há pacote disponível.
    bool CapturePacket(float* stereo, std::size_t maxFrames,
                       std::size_t* frames, bool* silent,
                       std::wstring* error);

    // Reproduz até o espaço disponível. Retorna os quadros efetivamente escritos.
    std::size_t Render(const float* stereo, std::size_t frames,
                       std::wstring* error);

private:
    bool ParseFormat(std::wstring* error);

    IMMDevice* device_ = nullptr;
    IAudioClient* client_ = nullptr;
    IAudioCaptureClient* captureClient_ = nullptr;
    IAudioRenderClient* renderClient_ = nullptr;
    WAVEFORMATEX* mix_ = nullptr;
    HANDLE event_ = nullptr;

    bool capture_ = false;
    bool started_ = false;
    SampleFormat format_ = SampleFormat::Unsupported;
    int channels_ = 0;
    int sampleRate_ = 0;
    int blockAlign_ = 0;
    UINT32 bufferFrames_ = 0;
    std::vector<float> scratch_;
};

}  // namespace audio
