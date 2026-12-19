#include "audio/wasapi_stream.h"

#include <algorithm>
#include <cstring>

#include "audio/win_util.h"

// O ksmedia.h do MinGW-w64 não fornece esta definição (mesma nota do capture.cpp).
static const GUID GUID_KSDATAFORMAT_SUBTYPE_IEEE_FLOAT = {
    0x00000003, 0x0000, 0x0010,
    {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}
};

namespace audio {

WasapiStream::~WasapiStream() {
    Close();
}

void WasapiStream::Close() {
    Stop();

    if (captureClient_) {
        captureClient_->Release();
        captureClient_ = nullptr;
    }
    if (renderClient_) {
        renderClient_->Release();
        renderClient_ = nullptr;
    }
    if (client_) {
        client_->Release();
        client_ = nullptr;
    }
    if (mix_) {
        CoTaskMemFree(mix_);
        mix_ = nullptr;
    }
    if (device_) {
        device_->Release();
        device_ = nullptr;
    }
    if (event_) {
        CloseHandle(event_);
        event_ = nullptr;
    }

    capture_ = false;
    started_ = false;
    format_ = SampleFormat::Unsupported;
    channels_ = 0;
    sampleRate_ = 0;
    blockAlign_ = 0;
    bufferFrames_ = 0;
    scratch_.clear();
}

bool WasapiStream::Open(const std::wstring& deviceId, bool capture,
                        std::wstring* error) {
    Close();
    if (error) {
        error->clear();
    }
    if (deviceId.empty()) {
        if (error) {
            *error = L"Dispositivo não selecionado.";
        }
        return false;
    }

    capture_ = capture;

    IMMDeviceEnumerator* enumerator = nullptr;
    HRESULT hr = CoCreateInstance(
        __uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
        __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&enumerator));
    if (FAILED(hr) || !enumerator) {
        if (error) {
            *error = L"Falha ao enumerar os dispositivos: " +
                     HresultMessage(hr);
        }
        return false;
    }

    hr = enumerator->GetDevice(deviceId.c_str(), &device_);
    enumerator->Release();
    if (FAILED(hr) || !device_) {
        if (error) {
            *error = std::wstring(capture ? L"Entrada indisponível: "
                                          : L"Output unavailable: ") +
                     HresultMessage(hr);
        }
        Close();
        return false;
    }

    hr = device_->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                           reinterpret_cast<void**>(&client_));
    if (FAILED(hr) || !client_) {
        if (error) {
            *error = L"Falha ao abrir o cliente de áudio: " +
                     HresultMessage(hr);
        }
        Close();
        return false;
    }

    hr = client_->GetMixFormat(&mix_);
    if (FAILED(hr) || !mix_) {
        if (error) {
            *error = L"Falha ao obter o formato do dispositivo: " +
                     HresultMessage(hr);
        }
        Close();
        return false;
    }

    if (!ParseFormat(error)) {
        Close();
        return false;
    }

    // Shared mode com callback por evento usa a duração padrão do motor.
    hr = client_->Initialize(AUDCLNT_SHAREMODE_SHARED,
                             AUDCLNT_STREAMFLAGS_EVENTCALLBACK, 0, 0, mix_,
                             nullptr);
    if (FAILED(hr)) {
        if (error) {
            *error = L"Falha ao inicializar o stream: " + HresultMessage(hr);
        }
        Close();
        return false;
    }

    hr = client_->GetBufferSize(&bufferFrames_);
    if (FAILED(hr) || bufferFrames_ == 0) {
        if (error) {
            *error = L"Falha ao obter o tamanho do buffer: " +
                     HresultMessage(hr);
        }
        Close();
        return false;
    }

    event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!event_) {
        if (error) {
            *error = L"Falha ao criar o evento do áudio: " +
                     HresultMessage(HRESULT_FROM_WIN32(GetLastError()));
        }
        Close();
        return false;
    }
    hr = client_->SetEventHandle(event_);
    if (FAILED(hr)) {
        if (error) {
            *error = L"Falha ao registrar o evento do áudio: " +
                     HresultMessage(hr);
        }
        Close();
        return false;
    }

    if (capture_) {
        hr = client_->GetService(__uuidof(IAudioCaptureClient),
                                 reinterpret_cast<void**>(&captureClient_));
    } else {
        hr = client_->GetService(__uuidof(IAudioRenderClient),
                                 reinterpret_cast<void**>(&renderClient_));
    }
    if (FAILED(hr)) {
        if (error) {
            *error = L"Falha ao obter a interface de fluxo: " +
                     HresultMessage(hr);
        }
        Close();
        return false;
    }

    scratch_.assign(
        static_cast<std::size_t>(bufferFrames_) *
            static_cast<std::size_t>(channels_),
        0.0f);
    return true;
}

bool WasapiStream::ParseFormat(std::wstring* error) {
    channels_ = mix_->nChannels;
    sampleRate_ = static_cast<int>(mix_->nSamplesPerSec);
    blockAlign_ = mix_->nBlockAlign;

    format_ = SampleFormat::Unsupported;
    if (mix_->wFormatTag == WAVE_FORMAT_EXTENSIBLE) {
        const auto* ext = reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(mix_);
        if (IsEqualGUID(ext->SubFormat, GUID_KSDATAFORMAT_SUBTYPE_IEEE_FLOAT)) {
            format_ = SampleFormat::Float32;
        } else {
            switch (mix_->wBitsPerSample) {
                case 16: format_ = SampleFormat::Int16; break;
                case 24: format_ = SampleFormat::Int24; break;
                case 32: format_ = SampleFormat::Int32; break;
                default: break;
            }
        }
    } else if (mix_->wFormatTag == WAVE_FORMAT_IEEE_FLOAT) {
        format_ = SampleFormat::Float32;
    } else if (mix_->wFormatTag == WAVE_FORMAT_PCM) {
        switch (mix_->wBitsPerSample) {
            case 16: format_ = SampleFormat::Int16; break;
            case 24: format_ = SampleFormat::Int24; break;
            case 32: format_ = SampleFormat::Int32; break;
            default: break;
        }
    }

    if (format_ == SampleFormat::Unsupported || channels_ <= 0 ||
        sampleRate_ <= 0 || blockAlign_ <= 0) {
        if (error) {
            *error = L"Formato de áudio não suportado pelo dispositivo.";
        }
        return false;
    }
    return true;
}

bool WasapiStream::Start(std::wstring* error) {
    if (!client_ || started_) {
        return client_ != nullptr;
    }
    const HRESULT hr = client_->Start();
    if (FAILED(hr)) {
        if (error) {
            *error = L"Falha ao iniciar o áudio: " + HresultMessage(hr);
        }
        return false;
    }
    started_ = true;
    return true;
}

void WasapiStream::Stop() {
    if (client_ && started_) {
        client_->Stop();
        started_ = false;
    }
}

UINT32 WasapiStream::RenderAvailable() const {
    if (!client_ || !renderClient_) {
        return 0;
    }
    UINT32 padding = 0;
    if (FAILED(client_->GetCurrentPadding(&padding))) {
        return 0;
    }
    return padding < bufferFrames_ ? bufferFrames_ - padding : 0;
}

bool WasapiStream::CapturePacket(float* stereo, std::size_t maxFrames,
                                 std::size_t* frames, bool* silent,
                                 std::wstring* error) {
    if (frames) {
        *frames = 0;
    }
    if (silent) {
        *silent = false;
    }
    if (error) {
        error->clear();
    }
    if (!captureClient_ || !stereo || !frames) {
        if (error) {
            *error = L"Captura não inicializada.";
        }
        return false;
    }

    UINT32 packet = 0;
    HRESULT hr = captureClient_->GetNextPacketSize(&packet);
    if (FAILED(hr)) {
        if (error) {
            *error = L"Falha ao consultar o pacote de captura: " +
                     HresultMessage(hr);
        }
        return false;
    }
    if (packet == 0) {
        return true;
    }

    BYTE* data = nullptr;
    UINT32 packetFrames = 0;
    DWORD flags = 0;
    hr = captureClient_->GetBuffer(&data, &packetFrames, &flags, nullptr,
                                   nullptr);
    if (FAILED(hr)) {
        if (error) {
            *error = L"Falha ao ler o pacote de captura: " +
                     HresultMessage(hr);
        }
        return false;
    }

    if (packetFrames > maxFrames) {
        // Não pode acontecer com o buffer dimensionado por BufferFrames();
        // libera o pacote para não travar o fluxo.
        captureClient_->ReleaseBuffer(packetFrames);
        if (error) {
            *error = L"Pacote de captura maior que o buffer reservado.";
        }
        return false;
    }

    const bool isSilent = (flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0;
    if (silent) {
        *silent = isSilent;
    }

    if (isSilent || !data) {
        std::fill(stereo, stereo + packetFrames * 2, 0.0f);
    } else {
        Decode(format_, data, packetFrames, channels_, scratch_.data());
        ToStereo(scratch_.data(), channels_, packetFrames, stereo);
    }

    captureClient_->ReleaseBuffer(packetFrames);
    *frames = packetFrames;
    return true;
}

std::size_t WasapiStream::Render(const float* stereo, std::size_t frames,
                                 std::wstring* error) {
    if (error) {
        error->clear();
    }
    if (!renderClient_ || !stereo) {
        if (error) {
            *error = L"Reprodução não inicializada.";
        }
        return 0;
    }
    if (frames == 0) {
        return 0;
    }

    UINT32 padding = 0;
    HRESULT hr = client_->GetCurrentPadding(&padding);
    if (FAILED(hr)) {
        if (error) {
            *error = L"Falha ao consultar o buffer de reprodução: " +
                     HresultMessage(hr);
        }
        return 0;
    }
    const UINT32 available =
        padding < bufferFrames_ ? bufferFrames_ - padding : 0;
    if (available == 0) {
        return 0;
    }
    const std::size_t toWrite =
        std::min<std::size_t>(frames, static_cast<std::size_t>(available));

    BYTE* data = nullptr;
    hr = renderClient_->GetBuffer(static_cast<UINT32>(toWrite), &data);
    if (FAILED(hr) || !data) {
        if (error) {
            *error = L"Falha ao obter o buffer de reprodução: " +
                     HresultMessage(hr);
        }
        return 0;
    }

    FromStereo(stereo, toWrite, channels_, scratch_.data());
    Encode(format_, scratch_.data(), toWrite, channels_, data);
    renderClient_->ReleaseBuffer(static_cast<UINT32>(toWrite), 0);
    return toWrite;
}

}  // namespace audio
