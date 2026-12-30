#include "ui/main_window.h"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "app/config.h"
#include "app/ids.h"
#include "app/state.h"
#include "app/version.h"
#include "audio/capture.h"
#include "audio/engine.h"
#include "dsp/envelope.h"
#include "dsp/spectrum.h"
#include "gfx/render.h"
#include "ui/eq_window.h"
#include "ui/menu.h"
#include "ui/options_window.h"
#include "ui/tray.h"

namespace {

dsp::SpectrumAnalyzer gAnalyzer(48000, 15);
std::vector<float> gMono;
std::vector<float> gLevels;

bool gDragging = false;
POINT gDragStart = {};
RECT gDragRect = {};
bool gWasActive = false;
bool gWasAudioStatus = false;
bool gWasCaptureStatus = false;
bool gHoverHidden = false;      // janela já oculta ao final do fade-out
float gHoverAlpha = 1.0f;       // alpha atual do fade de hover (0..1)
ULONGLONG gHoverTickMs = 0;

LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);

void ResetAnalyzerLevels() {
    ResetLevels(gState.bands);
    gLevels.assign(static_cast<size_t>(gState.bands), 0.0f);
    gWasActive = false;
}

void UpdateAudio(ULONGLONG now) {
    if (audio::EqRunning()) {
        // O equalizador já converteu o áudio para mono pós-EQ.
        gCaptureReady = true;
        const int rate = audio::EqCaptureRate();
        if (rate > 0 && rate != gAnalyzer.sampleRate()) {
            gAnalyzer.reset(rate);
            gLevels.assign(static_cast<size_t>(gState.bands), 0.0f);
        }
        gMono.assign(16384, 0.0f);
        const std::size_t got =
            audio::EqReadTap(gMono.data(), gMono.size());
        gMono.resize(got);
    } else {
        gAudio.Poll(gMono);
        gCaptureReady = gAudio.Ready();

        if (gCaptureReady) {
            const int rate = gAudio.SampleRate();
            if (rate > 0 && rate != gAnalyzer.sampleRate()) {
                gAnalyzer.reset(rate);
                gLevels.assign(static_cast<size_t>(gState.bands), 0.0f);
            }
        }
    }

    if (gAnalyzer.bandCount() != gState.bands) {
        gAnalyzer.setBandCount(gState.bands);
    }

    const bool produced =
        gAnalyzer.feed(gMono.data(), gMono.size(), gLevels);
    if (produced && gLevels.size() == gRaw.size()) {
        std::copy(gLevels.begin(), gLevels.end(), gRaw.begin());
        gLastAudioMs = now;
    } else if (gLastAudioMs == 0 || now - gLastAudioMs > 300) {
        std::fill(gRaw.begin(), gRaw.end(), 0.0f);
    }

    if (gLastTickMs == 0) {
        gLastTickMs = now;
    }
    const float dt = static_cast<float>(std::clamp(
        (now - gLastTickMs) / 1000.0, 0.001, 0.1));
    gLastTickMs = now;

    const float gain = GainFromSensitivity(gState.sensitivity);
    const bool active = dsp::UpdateLevels(
        gRaw, gain, dt, static_cast<std::uint64_t>(now), gDisplay, gPeak,
        gPeakAt);

    const bool audioStatus =
        gCaptureReady &&
        (gLastAudioMs != 0 && now - gLastAudioMs <= 1500);
    const bool statusChanged =
        audioStatus != gWasAudioStatus || gCaptureReady != gWasCaptureStatus;
    gWasAudioStatus = audioStatus;
    gWasCaptureStatus = gCaptureReady;

    if (active || gWasActive || statusChanged) {
        RequestRepaint();
    }
    gWasActive = active;
}

void StartDrag(HWND hwnd) {
    gDragging = true;
    GetCursorPos(&gDragStart);
    GetWindowRect(hwnd, &gDragRect);
    SetCapture(hwnd);
}

void UpdateDrag(HWND hwnd) {
    if (!gDragging) {
        return;
    }
    POINT p;
    GetCursorPos(&p);
    SetWindowPos(hwnd, nullptr,
                 gDragRect.left + (p.x - gDragStart.x),
                 gDragRect.top + (p.y - gDragStart.y),
                 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void UpdateHoverFade(ULONGLONG now) {
    if (!gMain) {
        return;
    }

    bool wantHidden = false;
    if (gState.hideOnHover && !gDragging) {
        POINT p = {};
        RECT rc = {};
        if (GetCursorPos(&p) && GetWindowRect(gMain, &rc)) {
            wantHidden = PtInRect(&rc, p) != FALSE;
        }
    }

    if (!wantHidden && gHoverHidden) {
        gHoverHidden = false;
        ShowWindow(gMain, SW_SHOWNOACTIVATE);
    }

    const float target = wantHidden ? 0.0f : 1.0f;
    if (gHoverTickMs == 0) {
        gHoverTickMs = now;
    }
    const float dt = static_cast<float>(std::clamp(
        (now - gHoverTickMs) / 1000.0, 0.0, 0.1));
    gHoverTickMs = now;

    if (gHoverAlpha == target) {
        return;
    }

    const float step = dt / 0.2f;   // fade completo em 200 ms
    if (gHoverAlpha < target) {
        gHoverAlpha = std::min(target, gHoverAlpha + step);
    } else {
        gHoverAlpha = std::max(target, gHoverAlpha - step);
    }

    if (gHoverAlpha <= 0.0f && wantHidden) {
        gHoverAlpha = 0.0f;
        if (IsWindowVisible(gMain)) {
            ShowWindow(gMain, SW_HIDE);
        }
        gHoverHidden = true;
    }

    SetRenderFade(gHoverAlpha);
    if (IsWindowVisible(gMain)) {
        RequestRepaint();
    }
}

}  // namespace

bool RegisterMainWindowClass(HINSTANCE hInst, HICON big, HICON small) {
    WNDCLASSEX wc = { sizeof(wc) };
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = MAIN_CLASS;
    wc.hIcon = big;
    wc.hIconSm = small;
    return RegisterClassEx(&wc) != 0;
}

void ApplyTopmost() {
    if (!gMain) {
        return;
    }
    SetWindowPos(gMain, gState.topmost ? HWND_TOPMOST : HWND_NOTOPMOST,
                 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void ApplyWidth(int width) {
    const int w = std::clamp(width, MIN_WIDTH, MaxPanelWidth());
    const int h = std::max(80, static_cast<int>(
                                   std::lround(w * PANEL_ASPECT)));
    gState.width = w;
    if (gMain) {
        SetWindowPos(gMain, nullptr, 0, 0, DpiScale(w), DpiScale(h),
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    RequestRepaint();
}

int CurrentScalePct() {
    return static_cast<int>(std::lround(
        gState.width * 100.0 / DEFAULT_WIDTH));
}

void ApplyScale(int pct) {
    ApplyWidth(DEFAULT_WIDTH * std::max(25, pct) / 100);
}

void ApplyBandCount(int bands) {
    const int n = std::clamp(bands, 3, 19);
    if (n == gState.bands && static_cast<int>(gRaw.size()) == n) {
        return;
    }
    gState.bands = n;
    gAnalyzer.setBandCount(n);
    ResetAnalyzerLevels();
    RequestRepaint();
}

void ToggleTopmost() {
    gState.topmost = !gState.topmost;
    ApplyTopmost();
    SaveIni();
    SyncOptions();
}

void ShowAbout() {
    std::wstring msg = std::wstring(APP_NAME) + L" \u2014 Default Output\nVersion ";
    msg += APP_VERSION;
    msg += L"\n\nSpectrum visualizer and optional 15-band equalizer.\n"
           L"Captures the default output via WASAPI; with EQ enabled, "
           L"it processes the virtual cable and renders to the physical output.\n\n"
           L"(2026) Copyleft by adrian.barbosa@gmail.com";
    MessageBoxW(gMain, msg.c_str(), L"About...", MB_OK | MB_ICONINFORMATION);
}

namespace {

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (TrayHandleMessage(hwnd, msg, wParam, lParam)) {
        return 0;
    }

    switch (msg) {
    case WM_CREATE:
        TrayAdd(hwnd);
        ResetAnalyzerLevels();
        gAnalyzer.setBandCount(gState.bands);
        gLastTickMs = GetTickCount64();
        SetTimer(hwnd, IDT_AUDIO, 10, nullptr);
        return 0;

    case WM_TIMER:
        if (wParam == IDT_AUDIO) {
            const ULONGLONG now = GetTickCount64();
            UpdateAudio(now);
            UpdateHoverFade(now);
        }
        return 0;

    case WM_SIZE:
        RequestRepaint();
        return 0;

    case WM_DPICHANGED: {
        // O painel é redesenhado em tamanho físico; mantém a largura lógica.
        gDpi = HIWORD(wParam);
        const RECT* suggested = reinterpret_cast<const RECT*>(lParam);
        const int w = DpiScale(gState.width);
        const int h = DpiScale(std::max(
            80, static_cast<int>(std::lround(gState.width * PANEL_ASPECT))));
        SetWindowPos(hwnd, nullptr, suggested->left, suggested->top, w, h,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        EndPaint(hwnd, &ps);
        RenderLayered();
        return 0;
    }

    case WM_LBUTTONDOWN:
        if (IsEqButtonAt(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam))) {
            ShowEqWindow();
            return 0;
        }
        StartDrag(hwnd);
        return 0;

    case WM_LBUTTONDBLCLK:
        ShowOptions();
        return 0;

    case WM_MOUSEMOVE:
        if (gDragging && (wParam & MK_LBUTTON)) {
            UpdateDrag(hwnd);
        }
        return 0;

    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED:
        if (gDragging) {
            gDragging = false;
            if (msg == WM_LBUTTONUP && GetCapture() == hwnd) {
                ReleaseCapture();
            }
            SaveIni();
        }
        return 0;

    case WM_RBUTTONUP:
        ShowContextMenu(hwnd);
        return 0;

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case IDM_OPTIONS:
            ShowOptions();
            return 0;
        case IDM_EQ:
            ShowEqWindow();
            return 0;
        case IDM_TOPMOST:
            ToggleTopmost();
            return 0;
        case IDM_ABOUT:
            ShowAbout();
            return 0;
        case IDM_EXIT:
            DestroyWindow(hwnd);
            return 0;
        default:
            if (LOWORD(wParam) >= IDM_SIZE &&
                LOWORD(wParam) < IDM_SIZE + SCALE_COUNT) {
                ApplyScale(SCALES[LOWORD(wParam) - IDM_SIZE]);
                SaveIni();
                return 0;
            }
            break;
        }
        break;

    case WM_DESTROY:
        SaveIni();
        TrayRemove();
        KillTimer(hwnd, IDT_AUDIO);
        gAudio.Shutdown();
        FreeRender();
        if (gOpts) {
            DestroyWindow(gOpts);
            gOpts = nullptr;
        }
        DestroyEqWindow();
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProc(hwnd, msg, wParam, lParam);
}

}  // namespace
