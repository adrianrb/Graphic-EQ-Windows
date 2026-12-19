#include "app/state.h"

#include <algorithm>

#include "app/ids.h"

AppState gState;
int gDpi = 96;

std::vector<float> gRaw;
std::vector<float> gDisplay;
std::vector<float> gPeak;
std::vector<std::uint64_t> gPeakAt;

bool      gCaptureReady = false;
ULONGLONG gLastAudioMs = 0;
ULONGLONG gLastTickMs = 0;

HWND gMain = nullptr;
HWND gOpts = nullptr;
HWND gEq = nullptr;

float GainFromSensitivity(int percent) {
    const int p = std::clamp(percent, 0, 100);
    return 0.45f + p / 100.0f * 1.1f;
}

void InitDpi() {
    gDpi = 96;
    HDC dc = GetDC(nullptr);
    if (dc) {
        const int dpi = GetDeviceCaps(dc, LOGPIXELSX);
        if (dpi > 0) {
            gDpi = dpi;
        }
        ReleaseDC(nullptr, dc);
    }
}

int DpiScale(int px) {
    return MulDiv(px, gDpi, 96);
}

int MaxPanelWidth() {
    RECT work = {};
    bool gotWork = false;

    // Usa a área de trabalho do monitor onde o painel está, quando já existe.
    if (gMain) {
        HMONITOR mon = MonitorFromWindow(gMain, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi = { sizeof(mi) };
        if (GetMonitorInfoW(mon, &mi)) {
            work = mi.rcWork;
            gotWork = true;
        }
    }
    if (!gotWork) {
        gotWork = SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0) != 0;
    }
    if (!gotWork) {
        return MAX_WIDTH;
    }

    const int physical = work.right - work.left - DpiScale(32);
    const int logical = physical > 0 ? physical * 96 / gDpi : MAX_WIDTH;
    return std::clamp(logical, MIN_WIDTH, MAX_WIDTH);
}

void ResetLevels(int bands) {
    const int n = std::max(0, bands);
    gRaw.assign(static_cast<size_t>(n), 0.0f);
    gDisplay.assign(static_cast<size_t>(n), 0.0f);
    gPeak.assign(static_cast<size_t>(n), 0.0f);
    gPeakAt.assign(static_cast<size_t>(n), 0);
}
