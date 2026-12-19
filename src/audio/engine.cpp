#include "audio/engine.h"

#include <windows.h>
#include <process.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "audio/drift_resampler.h"
#include "audio/wasapi_stream.h"
#include "dsp/equalizer.h"

namespace audio {

namespace {

constexpr double kTargetLatencySec = 0.030;
constexpr double kMaxRatioAdjust = 0.01;
constexpr std::size_t kTapFrames = 192000;

SRWLOCK gErrorLock = SRWLOCK_INIT;
std::wstring gLastError;

HANDLE gThread = nullptr;
HANDLE gStopEvent = nullptr;

std::atomic<bool> gRunning{false};
std::atomic<bool> gEnabled{true};
std::atomic<float> gGainDb[kEqBands] = {};
std::atomic<std::uint64_t> gClipUntil{0};
std::atomic<int> gCaptureRate{0};
std::atomic<int> gRenderRate{0};

// Tap SPSC para o display: a thread de áudio escreve, a UI lê.
std::vector<float> gTap;
std::atomic<std::uint64_t> gTapWrite{0};
std::atomic<std::uint64_t> gTapRead{0};

struct StartResult {
    HANDLE event = nullptr;
    bool ok = false;
};

struct ThreadContext {
    EqEngineConfig config;
    HANDLE stopEvent = nullptr;
    StartResult* result = nullptr;
};

void SetError(const std::wstring& text) {
    AcquireSRWLockExclusive(&gErrorLock);
    gLastError = text;
    ReleaseSRWLockExclusive(&gErrorLock);
}

void TapPush(const float* stereo, std::size_t frames) {
    const std::uint64_t write = gTapWrite.load(std::memory_order_relaxed);
    const std::uint64_t read = gTapRead.load(std::memory_order_acquire);
    const std::uint64_t used = write - read;
    if (used >= kTapFrames) {
        // A UI ficou para trás: descarta amostras novas para preservar a ordem.
        return;
    }
    const std::size_t room = kTapFrames - static_cast<std::size_t>(used);
    const std::size_t count = std::min(frames, room);
    for (std::size_t i = 0; i < count; ++i) {
        const float l = stereo[i * 2];
        const float r = stereo[i * 2 + 1];
        gTap[static_cast<std::size_t>((write + i) % kTapFrames)] =
            (std::fabs(l) >= std::fabs(r)) ? l : r;
    }
    gTapWrite.store(write + count, std::memory_order_release);
}

class StereoQueue {
public:
    void Reset(std::size_t frames) {
        capacity_ = std::max<std::size_t>(frames, 1);
        data_.assign(capacity_ * 2, 0.0f);
        head_ = 0;
        size_ = 0;
    }

    std::size_t Frames() const { return size_; }

    void Push(const float* src, std::size_t frames) {
        if (!src || frames == 0 || capacity_ == 0) {
            return;
        }
        if (frames >= capacity_) {
            src += (frames - capacity_) * 2;
            frames = capacity_;
            head_ = 0;
            size_ = 0;
        }

        const std::size_t overflow =
            size_ + frames > capacity_ ? size_ + frames - capacity_ : 0;
        head_ = (head_ + overflow) % capacity_;
        size_ -= overflow;

        for (std::size_t i = 0; i < frames; ++i) {
            const std::size_t slot = (head_ + size_) % capacity_;
            data_[slot * 2] = src[i * 2];
            data_[slot * 2 + 1] = src[i * 2 + 1];
            ++size_;
        }
    }

    std::size_t Pop(float* dst, std::size_t frames) {
        if (!dst || frames == 0 || size_ == 0) {
            return 0;
        }
        const std::size_t count = std::min(frames, size_);
        for (std::size_t i = 0; i < count; ++i) {
            const std::size_t slot = (head_ + i) % capacity_;
            dst[i * 2] = data_[slot * 2];
            dst[i * 2 + 1] = data_[slot * 2 + 1];
        }
        head_ = (head_ + count) % capacity_;
        size_ -= count;
        return count;
    }

private:
    std::vector<float> data_;
    std::size_t capacity_ = 0;
    std::size_t head_ = 0;
    std::size_t size_ = 0;
};

void AudioThread(EqEngineConfig config, HANDLE stopEvent,
                 StartResult* result) {
    const bool comInitialized =
        SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));

    bool signaled = false;
    auto finish = [&](bool ok) {
        if (!signaled) {
            signaled = true;
            result->ok = ok;
            SetEvent(result->event);
        }
    };

    auto fail = [&](const std::wstring& text) {
        SetError(text);
        gRunning.store(false);
        finish(false);
    };

    WasapiStream capture;
    WasapiStream render;
    std::wstring error;

    if (!capture.Open(config.inputId, true, &error)) {
        fail(L"Entrada: " + error);
        if (comInitialized) CoUninitialize();
        return;
    }
    if (!render.Open(config.outputId, false, &error)) {
        fail(L"Output: " + error);
        if (comInitialized) CoUninitialize();
        return;
    }

    const int captureRate = capture.SampleRate();
    const int renderRate = render.SampleRate();
    if (captureRate <= 0 || renderRate <= 0) {
        fail(L"Taxa de amostragem inválida.");
        if (comInitialized) CoUninitialize();
        return;
    }

    dsp::Equalizer equalizer;
    equalizer.prepare(captureRate, 2);
    if (!equalizer.prepared()) {
        fail(L"Formato de captura não suportado pelo equalizador.");
        if (comInitialized) CoUninitialize();
        return;
    }
    equalizer.setAutoHeadroom(true);

    std::array<float, kEqBands> gains = {};
    for (int i = 0; i < kEqBands; ++i) {
        gains[static_cast<std::size_t>(i)] =
            gGainDb[i].load(std::memory_order_relaxed);
    }
    equalizer.setGains(gains);

    const double baseRatio =
        static_cast<double>(renderRate) / static_cast<double>(captureRate);
    DriftResampler resampler;
    resampler.Reset(2, baseRatio);

    const std::size_t captureFrames = capture.BufferFrames();
    std::vector<float> captureStereo(captureFrames * 2, 0.0f);
    const std::size_t resampleCapacity = captureFrames * 4 + 64;
    std::vector<float> resampled(resampleCapacity, 0.0f);

    StereoQueue queue;
    queue.Reset(static_cast<std::size_t>(renderRate) / 2 + 4096);

    std::vector<float> renderStereo(render.BufferFrames() * 2, 0.0f);

    gCaptureRate.store(captureRate);
    gRenderRate.store(renderRate);

    auto drainCapture = [&](std::wstring* err) -> bool {
        for (;;) {
            std::size_t frames = 0;
            bool silent = false;
            if (!capture.CapturePacket(captureStereo.data(), captureFrames,
                                       &frames, &silent, err)) {
                return false;
            }
            if (frames == 0) {
                return true;
            }

            if (gEnabled.load(std::memory_order_relaxed)) {
                for (int i = 0; i < kEqBands; ++i) {
                    gains[static_cast<std::size_t>(i)] =
                        gGainDb[i].load(std::memory_order_relaxed);
                }
                equalizer.setGains(gains);
                if (equalizer.process(captureStereo.data(), frames)) {
                    gClipUntil.store(GetTickCount64() + 1000,
                                     std::memory_order_relaxed);
                }
            }

            TapPush(captureStereo.data(), frames);

            const std::size_t produced = resampler.Process(
                captureStereo.data(), frames, resampled.data(),
                resampleCapacity);
            if (produced > 0) {
                queue.Push(resampled.data(), produced);
            }
        }
    };

    if (!capture.Start(&error)) {
        fail(L"Iniciar captura: " + error);
        if (comInitialized) CoUninitialize();
        return;
    }

    // Pré-carrega a fila para começar sem underrun audível.
    const std::size_t targetFrames = static_cast<std::size_t>(
        static_cast<double>(renderRate) * kTargetLatencySec);
    const ULONGLONG prefillDeadline = GetTickCount64() + 300;
    while (queue.Frames() < targetFrames &&
           GetTickCount64() < prefillDeadline) {
        if (WaitForSingleObject(stopEvent, 0) == WAIT_OBJECT_0) {
            finish(false);
            if (comInitialized) CoUninitialize();
            return;
        }
        if (WaitForSingleObject(capture.Event(), 10) == WAIT_OBJECT_0) {
            if (!drainCapture(&error)) {
                fail(L"Captura: " + error);
                if (comInitialized) CoUninitialize();
                return;
            }
        }
    }

    if (!render.Start(&error)) {
        fail(L"Iniciar reprodução: " + error);
        if (comInitialized) CoUninitialize();
        return;
    }

    SetError(L"");
    gClipUntil.store(0, std::memory_order_relaxed);
    gRunning.store(true, std::memory_order_release);
    finish(true);

    double ratioAdjust = 0.0;
    ULONGLONG lastRenderMs = GetTickCount64();

    for (;;) {
        HANDLE events[3] = { stopEvent, capture.Event(), render.Event() };
        const DWORD wait = WaitForMultipleObjects(3, events, FALSE, 20);

        if (wait == WAIT_OBJECT_0) {
            break;
        }
        if (wait == WAIT_OBJECT_0 + 1) {
            if (!drainCapture(&error)) {
                SetError(L"Captura: " + error);
                break;
            }
            continue;
        }
        if (wait != WAIT_OBJECT_0 + 2) {
            // Timeout: o render deveria sinalizar a cada período. Se ficar
            // mudo por muito tempo, o endpoint foi removido ou travou.
            if (GetTickCount64() - lastRenderMs > 500) {
                SetError(L"A reprodução parou; verifique a saída escolhida.");
                break;
            }
            continue;
        }

        lastRenderMs = GetTickCount64();

        // Controlador lento do drift: ±1% no máximo, com constante de ~200 ms.
        const double target = static_cast<double>(renderRate) *
                              kTargetLatencySec;
        const double fill = static_cast<double>(queue.Frames());
        const double relative =
            target > 0.0 ? (fill - target) / target : 0.0;
        const double wanted =
            std::clamp(relative * 0.02, -kMaxRatioAdjust, kMaxRatioAdjust);
        ratioAdjust += (wanted - ratioAdjust) * 0.05;
        resampler.SetRatio(baseRatio * (1.0 - ratioAdjust));

        const UINT32 available = render.RenderAvailable();
        if (available == 0) {
            continue;
        }

        const std::size_t popped = queue.Pop(renderStereo.data(), available);
        if (popped < available) {
            std::fill(renderStereo.begin() +
                          static_cast<std::ptrdiff_t>(popped * 2),
                      renderStereo.begin() +
                          static_cast<std::ptrdiff_t>(available * 2),
                      0.0f);
        }

        bool clipped = false;
        for (std::size_t i = 0; i < static_cast<std::size_t>(available) * 2;
             ++i) {
            if (std::fabs(renderStereo[i]) > 1.0f) {
                clipped = true;
                break;
            }
        }
        if (clipped) {
            gClipUntil.store(GetTickCount64() + 1000,
                             std::memory_order_relaxed);
        }

        const std::size_t wrote =
            render.Render(renderStereo.data(), available, &error);
        if (wrote == 0) {
            SetError(L"Reprodução: " + error);
            break;
        }
    }

    gRunning.store(false, std::memory_order_release);
    capture.Stop();
    render.Stop();

    if (comInitialized) {
        CoUninitialize();
    }
}

unsigned __stdcall AudioThreadProc(void* param) {
    ThreadContext* context = static_cast<ThreadContext*>(param);
    AudioThread(context->config, context->stopEvent, context->result);
    delete context;
    return 0;
}

}  // namespace

bool EqStart(const EqEngineConfig& config, std::wstring* error) {
    EqStop();

    SetError(L"");
    gRunning.store(false);
    gEnabled.store(config.enabled);
    gClipUntil.store(0);
    gCaptureRate.store(0);
    gRenderRate.store(0);
    for (int i = 0; i < kEqBands; ++i) {
        gGainDb[i].store(config.gains[static_cast<std::size_t>(i)],
                         std::memory_order_relaxed);
    }

    gTap.assign(kTapFrames, 0.0f);
    gTapWrite.store(0);
    gTapRead.store(0);

    if (config.inputId.empty() || config.outputId.empty()) {
        const wchar_t* text =
            L"Escolha a entrada (CABLE Output) e a saída física.";
        SetError(text);
        if (error) {
            *error = text;
        }
        return false;
    }

    gStopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    StartResult result;
    result.event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!gStopEvent || !result.event) {
        if (gStopEvent) {
            CloseHandle(gStopEvent);
            gStopEvent = nullptr;
        }
        if (result.event) {
            CloseHandle(result.event);
        }
        const std::wstring text =
            L"Falha ao criar os eventos de controle do motor.";
        SetError(text);
        if (error) {
            *error = text;
        }
        return false;
    }

    ThreadContext* context = new ThreadContext{config, gStopEvent, &result};
    gThread = reinterpret_cast<HANDLE>(_beginthreadex(
        nullptr, 0, AudioThreadProc, context, 0, nullptr));
    if (!gThread) {
        delete context;
        CloseHandle(result.event);
        CloseHandle(gStopEvent);
        gStopEvent = nullptr;
        const std::wstring text =
            L"Falha ao criar a thread de áudio.";
        SetError(text);
        if (error) {
            *error = text;
        }
        return false;
    }

    const DWORD waited = WaitForSingleObject(result.event, 5000);
    if (waited != WAIT_OBJECT_0) {
        SetEvent(gStopEvent);
        WaitForSingleObject(gThread, INFINITE);
        CloseHandle(gThread);
        gThread = nullptr;
        CloseHandle(gStopEvent);
        gStopEvent = nullptr;
        CloseHandle(result.event);
        const std::wstring text =
            L"Tempo esgotado ao abrir os dispositivos de áudio.";
        SetError(text);
        if (error) {
            *error = text;
        }
        return false;
    }
    CloseHandle(result.event);

    if (!result.ok) {
        WaitForSingleObject(gThread, INFINITE);
        CloseHandle(gThread);
        gThread = nullptr;
        CloseHandle(gStopEvent);
        gStopEvent = nullptr;
        if (error) {
            *error = EqLastError();
            if (error->empty()) {
                *error = L"Could not start the equalizer engine.";
            }
        }
        return false;
    }

    if (error) {
        error->clear();
    }
    return true;
}

void EqStop() {
    if (gStopEvent) {
        SetEvent(gStopEvent);
    }
    if (gThread) {
        WaitForSingleObject(gThread, INFINITE);
        CloseHandle(gThread);
        gThread = nullptr;
    }
    if (gStopEvent) {
        CloseHandle(gStopEvent);
        gStopEvent = nullptr;
    }
    gRunning.store(false);
    gCaptureRate.store(0);
    gRenderRate.store(0);
}

bool EqRunning() {
    return gRunning.load(std::memory_order_acquire);
}

bool EqEnabled() {
    return gEnabled.load(std::memory_order_relaxed);
}

void EqSetGains(const std::array<float, kEqBands>& gains) {
    for (int i = 0; i < kEqBands; ++i) {
        gGainDb[i].store(gains[static_cast<std::size_t>(i)],
                         std::memory_order_relaxed);
    }
}

void EqSetEnabled(bool enabled) {
    gEnabled.store(enabled, std::memory_order_relaxed);
}

bool EqClipLatched() {
    const std::uint64_t until = gClipUntil.load(std::memory_order_relaxed);
    return until != 0 && GetTickCount64() < until;
}

std::wstring EqLastError() {
    AcquireSRWLockShared(&gErrorLock);
    std::wstring copy = gLastError;
    ReleaseSRWLockShared(&gErrorLock);
    return copy;
}

int EqCaptureRate() {
    return gCaptureRate.load(std::memory_order_relaxed);
}

int EqRenderRate() {
    return gRenderRate.load(std::memory_order_relaxed);
}

std::size_t EqReadTap(float* mono, std::size_t maxFrames) {
    if (!mono || maxFrames == 0 || gTap.empty()) {
        return 0;
    }

    const std::uint64_t read = gTapRead.load(std::memory_order_acquire);
    const std::uint64_t write = gTapWrite.load(std::memory_order_acquire);
    if (write <= read) {
        return 0;
    }

    const std::size_t available =
        static_cast<std::size_t>(write - read);
    const std::size_t count = std::min(maxFrames, available);
    for (std::size_t i = 0; i < count; ++i) {
        mono[i] = gTap[static_cast<std::size_t>((read + i) % kTapFrames)];
    }
    gTapRead.store(read + count, std::memory_order_release);
    return count;
}

}  // namespace audio
