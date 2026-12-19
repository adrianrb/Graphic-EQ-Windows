#include "ui/eq_window.h"

#include <windows.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <cwctype>
#include <string>
#include <vector>

#include "app/config.h"
#include "app/ids.h"
#include "app/state.h"
#include "audio/capture.h"
#include "audio/devices.h"
#include "audio/engine.h"
#include "dsp/band_plan.h"
#include "gfx/render.h"

namespace {

HINSTANCE gInst = nullptr;

HFONT gTitleFont = nullptr;
HFONT gTextFont = nullptr;
HFONT gValueFont = nullptr;

HDC gMemDC = nullptr;
HBITMAP gMemBmp = nullptr;
HGDIOBJ gMemOldBmp = nullptr;
int gMemW = 0;
int gMemH = 0;

bool gDragging = false;
int gDragBand = -1;
std::wstring gStartError;

constexpr int kPad = 14;
constexpr int kSliderTop = 86;
constexpr int kSliderBottom = 312;
// Curso simétrico: 0 dB fica exatamente no centro do trilho. O fundo do
// trilho representa -infinito (ganho -120 dB / bypass da banda).
constexpr float kMinDb = -12.0f;
constexpr float kMaxDb = 12.0f;

LRESULT CALLBACK EqProc(HWND, UINT, WPARAM, LPARAM);

COLORREF Accent() {
    return gState.traffic ? RGB(43, 224, 122) : gState.color;
}

COLORREF Dim(COLORREF color, float factor) {
    auto ch = [&](int v) {
        return static_cast<BYTE>(std::clamp(v * factor, 0.0f, 255.0f));
    };
    return RGB(ch(GetRValue(color)), ch(GetGValue(color)),
               ch(GetBValue(color)));
}

int BandLeft(int i) {
    return kPad + i * (EQ_CW - 2 * kPad) / EQ_BANDS;
}

int BandRight(int i) {
    return kPad + (i + 1) * (EQ_CW - 2 * kPad) / EQ_BANDS;
}

RECT InputRect() {
    const int w = (EQ_CW - 2 * kPad - 10) / 2;
    return { kPad, 42, kPad + w, 68 };
}

RECT OutputRect() {
    const int w = (EQ_CW - 2 * kPad - 10) / 2;
    return { kPad + w + 10, 42, kPad + 2 * w + 10, 68 };
}

RECT OnRect() { return { kPad, 366, kPad + 104, 396 }; }
RECT FlatRect() { return { kPad + 114, 366, kPad + 204, 396 }; }
RECT ClipRect() { return { EQ_CW - kPad - 74, 10, EQ_CW - kPad, 32 }; }

float GainToT(float db) {
    if (db <= -119.0f) {
        return 0.0f;
    }
    return std::clamp((db - kMinDb) / (kMaxDb - kMinDb), 0.0f, 1.0f);
}

float TToGain(float t) {
    if (t <= 0.012f) {
        return -120.0f;
    }
    float db = kMinDb + std::clamp(t, 0.0f, 1.0f) * (kMaxDb - kMinDb);
    db = std::round(db * 2.0f) / 2.0f;
    if (std::fabs(db) < 0.5f) {
        db = 0.0f;
    }
    return std::clamp(db, -120.0f, 12.0f);
}

int GainY(float db) {
    const float t = GainToT(db);
    return kSliderBottom -
           static_cast<int>(std::lround(t * (kSliderBottom - kSliderTop)));
}

int BandAt(POINT p) {
    if (p.y < 70 || p.y > kSliderBottom + 12) {
        return -1;
    }
    for (int i = 0; i < EQ_BANDS; ++i) {
        if (p.x >= BandLeft(i) && p.x < BandRight(i)) {
            return i;
        }
    }
    return -1;
}

POINT ToLogical(HWND h, LPARAM lParam) {
    RECT rc = {};
    GetClientRect(h, &rc);
    const int w = std::max(1, static_cast<int>(rc.right - rc.left));
    const int hh = std::max(1, static_cast<int>(rc.bottom - rc.top));
    POINT p = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
    p.x = MulDiv(p.x, EQ_CW, w);
    p.y = MulDiv(p.y, EQ_CH, hh);
    return p;
}

std::wstring StatusText() {
    if (audio::EqRunning()) {
        wchar_t buf[160];
        swprintf(buf, 160, L"EQ ativo \u00b7 %d Hz \u2192 %d Hz",
                 audio::EqCaptureRate(), audio::EqRenderRate());
        return buf;
    }
    if (!gState.eqEnabled) {
        const std::wstring err = audio::EqLastError();
        if (!err.empty()) {
            return err;
        }
        return L"EQ desligado \u00b7 o display segue a sa\u00edda padr\u00e3o";
    }
    const std::wstring err = audio::EqLastError();
    if (!err.empty()) {
        return err;
    }
    if (!gStartError.empty()) {
        return gStartError;
    }
    return L"EQ habilitado, mas o motor n\u00e3o est\u00e1 ativo";
}

bool HasCable(const std::vector<audio::DeviceInfo>& devices) {
    for (const auto& d : devices) {
        std::wstring lower = d.name;
        std::transform(lower.begin(), lower.end(), lower.begin(),
                       [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
        if (lower.find(L"cable") != std::wstring::npos) {
            return true;
        }
    }
    return false;
}

bool IdExists(const std::vector<audio::DeviceInfo>& devices,
              const std::wstring& id) {
    for (const auto& d : devices) {
        if (d.id == id) {
            return true;
        }
    }
    return false;
}

bool EnsureDevices(std::wstring* error, bool interactive) {
    std::wstring err;
    const auto inputs = audio::ListDevices(true, &err);
    const auto outputs = audio::ListDevices(false, &err);

    const bool hasCable = HasCable(inputs);
    bool savedVirtual = false;
    for (const auto& d : inputs) {
        if (d.id == gState.eqInputId) {
            savedVirtual = audio::LooksLikeVirtual(d.name);
        }
    }

    // Só escolhe automaticamente a captura quando há cabo virtual; assim uma
    // execução sem VB-Cable não grava o microfone como entrada do EQ.
    if (hasCable && (!IdExists(inputs, gState.eqInputId) || !savedVirtual)) {
        gState.eqInputId = audio::AutoSelectCapture(inputs);
    }
    if (!IdExists(outputs, gState.eqOutputId)) {
        gState.eqOutputId = audio::AutoSelectRender(outputs);
    }

    if (gState.eqInputId.empty() || gState.eqOutputId.empty()) {
        *error = L"N\u00e3o h\u00e1 dispositivos de \u00e1udio dispon\u00edveis.";
        return false;
    }

    if (!hasCable) {
        *error =
            L"O cabo virtual (VB-Cable) n\u00e3o foi encontrado.\n\n"
            L"Instale o VB-Cable, defina \u201cCABLE Input\u201d como sa\u00edda "
            L"padr\u00e3o do Windows e escolha \u201cCABLE Output\u201d como "
            L"entrada aqui.";
        if (interactive) {
            MessageBoxW(gEq, error->c_str(), L"Equalizer",
                        MB_OK | MB_ICONINFORMATION);
        }
        return false;
    }

    return true;
}

void StartEngine(bool interactive) {
    std::wstring error;
    if (!EnsureDevices(&error, interactive)) {
        // A preferência salva (EqEnabled) é preservada: o usuário pode
        // conectar o cabo e tentar de novo sem perder o estado desejado.
        gStartError = error;
        return;
    }

    audio::EqEngineConfig config;
    config.inputId = gState.eqInputId;
    config.outputId = gState.eqOutputId;
    config.gains = gState.eqGains;
    config.enabled = true;

    // O display mantém um loopback aberto no endpoint padrão. Em alguns
    // drivers isso faz o render do EQ falhar com AUDCLNT_E_DEVICE_IN_USE;
    // fecha a captura antes de abrir o motor e reabre se ele falhar.
    gAudio.Shutdown();

    if (!audio::EqStart(config, &error)) {
        gStartError = error;
        gAudio.Init();
        if (interactive) {
            MessageBoxW(gEq, error.c_str(), L"Equalizer",
                        MB_OK | MB_ICONERROR);
        }
        return;
    }

    gStartError.clear();
    gState.eqEnabled = true;
    SaveIni();
}

void StopEngine() {
    audio::EqStop();
    gState.eqEnabled = false;
    SaveIni();
    gAudio.Init();
}

void SyncGainsToEngine() {
    audio::EqSetGains(gState.eqGains);
}

void SetBandGain(int band, float db) {
    if (band < 0 || band >= EQ_BANDS) {
        return;
    }
    // -infinito continua sendo representado por -120 dB; o resto do curso é
    // simétrico entre -12 e +12 dB (0 no centro).
    const float clamped =
        db <= -119.0f ? -120.0f : std::clamp(db, kMinDb, kMaxDb);
    gState.eqGains[static_cast<std::size_t>(band)] = clamped;
    SyncGainsToEngine();
}

std::wstring GainLabel(float db) {
    wchar_t buf[32];
    if (db <= -119.0f) {
        return L"-\u221e";
    }
    if (std::fabs(db) < 0.05f) {
        return L"0";
    }
    swprintf(buf, 32, L"%+.1f", db);
    return buf;
}

void ShowDeviceMenu(HWND h, bool captureDevice) {
    std::wstring error;
    const auto devices = audio::ListDevices(captureDevice, &error);
    const std::wstring& current =
        captureDevice ? gState.eqInputId : gState.eqOutputId;

    HMENU menu = CreatePopupMenu();
    if (devices.empty()) {
        AppendMenuW(menu, MF_STRING | MF_GRAYED, 0,
                    L"Nenhum dispositivo encontrado");
    }
    for (std::size_t i = 0; i < devices.size(); ++i) {
        const UINT flags =
            MF_STRING | (devices[i].id == current ? MF_CHECKED : 0);
        AppendMenuW(menu, flags, static_cast<UINT_PTR>(i + 1),
                    devices[i].name.c_str());
    }

    POINT pt = {};
    GetCursorPos(&pt);
    SetForegroundWindow(h);
    const int cmd = static_cast<int>(TrackPopupMenu(
        menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, h, nullptr));
    DestroyMenu(menu);
    PostMessageW(h, WM_NULL, 0, 0);

    if (cmd <= 0 || static_cast<std::size_t>(cmd) > devices.size()) {
        return;
    }
    const std::wstring id = devices[static_cast<std::size_t>(cmd - 1)].id;
    if (captureDevice) {
        gState.eqInputId = id;
    } else {
        gState.eqOutputId = id;
    }
    SaveIni();

    if (gState.eqEnabled) {
        StartEngine(true);
    }
    InvalidateRect(h, nullptr, FALSE);
}

void Flatten() {
    gState.eqGains.fill(0.0f);
    SyncGainsToEngine();
    SaveIni();
    if (gEq) {
        InvalidateRect(gEq, nullptr, FALSE);
    }
}

void DrawButton(HDC dc, const RECT& r, const wchar_t* text, bool active,
                bool filled) {
    HBRUSH brush = CreateSolidBrush(
        filled ? Dim(Accent(), active ? 0.55f : 0.25f)
               : RGB(16, 30, 36));
    HPEN pen = CreatePen(PS_SOLID, 1, active ? Accent() : RGB(52, 84, 94));
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, 8, 8);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(brush);
    DeleteObject(pen);

    SetTextColor(dc, active ? RGB(235, 255, 250) : RGB(150, 200, 210));
    DrawTextW(dc, text, -1, const_cast<RECT*>(&r),
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
}

void DrawEq(HDC dc) {
    RECT all = { 0, 0, EQ_CW, EQ_CH };
    FillRect(dc, &all, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    HBRUSH bg = CreateSolidBrush(RGB(9, 19, 24));
    FillRect(dc, &all, bg);
    DeleteObject(bg);

    SetBkMode(dc, TRANSPARENT);

    SelectObject(dc, gTitleFont);
    SetTextColor(dc, RGB(155, 246, 255));
    TextOutW(dc, kPad, 9, L"EQUALIZADOR", 11);

    SelectObject(dc, gTextFont);
    const std::wstring status = StatusText();
    RECT sr = { 150, 12, ClipRect().left - 12, 34 };
    SetTextColor(dc, RGB(150, 205, 215));
    DrawTextW(dc, status.c_str(), -1, &sr,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS |
                  DT_NOPREFIX);

    // LED de clip (latch de ~1 s).
    RECT clip = ClipRect();
    const bool latched = audio::EqClipLatched();
    HBRUSH clipBrush =
        CreateSolidBrush(latched ? RGB(255, 64, 64) : RGB(52, 20, 24));
    HPEN clipPen = CreatePen(PS_SOLID, 1, latched ? RGB(255, 140, 140)
                                                   : RGB(92, 40, 46));
    HGDIOBJ ob = SelectObject(dc, clipBrush);
    HGDIOBJ op = SelectObject(dc, clipPen);
    RoundRect(dc, clip.left, clip.top, clip.right, clip.bottom, 8, 8);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(clipBrush);
    DeleteObject(clipPen);
    SetTextColor(dc, latched ? RGB(255, 255, 255) : RGB(140, 80, 86));
    DrawTextW(dc, L"CLIP", -1, &clip,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Seletores de dispositivo.
    auto deviceLabel = [&](bool captureDevice) {
        std::wstring err;
        std::wstring name = audio::DeviceName(
            captureDevice ? gState.eqInputId : gState.eqOutputId,
            captureDevice, &err);
        if (name.empty()) {
            name = L"(escolher)";
        }
        return std::wstring(captureDevice ? L"Entrada: " : L"Sa\u00edda: ") +
               name;
    };

    RECT inRect = InputRect();
    RECT outRect = OutputRect();
    HBRUSH dbrush = CreateSolidBrush(RGB(15, 28, 34));
    HPEN dpen = CreatePen(PS_SOLID, 1, RGB(47, 96, 108));
    ob = SelectObject(dc, dbrush);
    op = SelectObject(dc, dpen);
    RoundRect(dc, inRect.left, inRect.top, inRect.right, inRect.bottom, 8, 8);
    RoundRect(dc, outRect.left, outRect.top, outRect.right, outRect.bottom, 8,
              8);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(dbrush);
    DeleteObject(dpen);

    RECT tr = inRect;
    tr.left += 10;
    tr.right -= 8;
    SetTextColor(dc, RGB(175, 225, 235));
    const std::wstring inLabel = deviceLabel(true);
    DrawTextW(dc, inLabel.c_str(), -1, &tr,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS |
                  DT_NOPREFIX);
    tr = outRect;
    tr.left += 10;
    tr.right -= 8;
    const std::wstring outLabel = deviceLabel(false);
    DrawTextW(dc, outLabel.c_str(), -1, &tr,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS |
                  DT_NOPREFIX);

    // Linha de 0 dB e trilhos dos sliders.
    const int zeroY = GainY(0.0f);
    HPEN grid = CreatePen(PS_SOLID, 1, RGB(26, 48, 56));
    op = SelectObject(dc, grid);
    MoveToEx(dc, kPad, zeroY, nullptr);
    LineTo(dc, EQ_CW - kPad, zeroY);
    SelectObject(dc, op);
    DeleteObject(grid);

    const std::vector<float> centers = dsp::BandPlan::centers(EQ_BANDS);
    const COLORREF accent = Accent();

    for (int i = 0; i < EQ_BANDS; ++i) {
        const int left = BandLeft(i);
        const int right = BandRight(i);
        const int cx = (left + right) / 2;
        const float db = gState.eqGains[static_cast<std::size_t>(i)];
        const int thumbY = GainY(db);

        HBRUSH track = CreateSolidBrush(RGB(18, 38, 45));
        HGDIOBJ ob2 = SelectObject(dc, track);
        HGDIOBJ op2 = SelectObject(dc, GetStockObject(NULL_PEN));
        RoundRect(dc, cx - 3, kSliderTop, cx + 3, kSliderBottom, 6, 6);
        SelectObject(dc, ob2);
        SelectObject(dc, op2);
        DeleteObject(track);

        if (db > -119.0f) {
            HBRUSH fill = CreateSolidBrush(Dim(accent, 0.80f));
            ob2 = SelectObject(dc, fill);
            op2 = SelectObject(dc, GetStockObject(NULL_PEN));
            RoundRect(dc, cx - 3, thumbY, cx + 3, kSliderBottom, 6, 6);
            SelectObject(dc, ob2);
            SelectObject(dc, op2);
            DeleteObject(fill);
        }

        HBRUSH thumb = CreateSolidBrush(accent);
        HPEN thumbPen = CreatePen(PS_SOLID, 1, Dim(accent, 1.25f));
        ob2 = SelectObject(dc, thumb);
        op2 = SelectObject(dc, thumbPen);
        RoundRect(dc, cx - 14, thumbY - 7, cx + 14, thumbY + 7, 8, 8);
        SelectObject(dc, ob2);
        SelectObject(dc, op2);
        DeleteObject(thumb);
        DeleteObject(thumbPen);

        SelectObject(dc, gValueFont);
        SetTextColor(dc, db <= -119.0f ? RGB(110, 160, 170)
                                       : RGB(190, 240, 248));
        RECT fr = { left, kSliderBottom + 8, right, kSliderBottom + 24 };
        const std::wstring label =
            dsp::BandPlan::label(centers[static_cast<std::size_t>(i)]);
        DrawTextW(dc, label.c_str(), -1, &fr,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        RECT gr = { left, kSliderBottom + 26, right, kSliderBottom + 42 };
        const std::wstring gain = GainLabel(db);
        DrawTextW(dc, gain.c_str(), -1, &gr,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    // Botões ON/OFF e FLAT.
    DrawButton(dc, OnRect(), gState.eqEnabled ? L"EQ ON" : L"EQ OFF",
               gState.eqEnabled, true);
    DrawButton(dc, FlatRect(), L"FLAT", false, false);

    SelectObject(dc, gTextFont);
    SetTextColor(dc, RGB(110, 160, 170));
    RECT hint = { kPad + 214, 369, EQ_CW - kPad, 394 };
    DrawTextW(dc, L"Arraste os sliders \u00b7 duplo clique zera a banda", -1,
              &hint, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS |
                         DT_NOPREFIX);
}

void EnsureMem(HDC ref, int width, int height) {
    if (gMemDC && gMemW == width && gMemH == height) {
        return;
    }
    if (gMemDC) {
        SelectObject(gMemDC, gMemOldBmp);
        DeleteDC(gMemDC);
        gMemDC = nullptr;
    }
    if (gMemBmp) {
        DeleteObject(gMemBmp);
        gMemBmp = nullptr;
    }
    gMemDC = CreateCompatibleDC(ref);
    gMemBmp = CreateCompatibleBitmap(ref, width, height);
    if (!gMemDC || !gMemBmp) {
        if (gMemDC) DeleteDC(gMemDC);
        if (gMemBmp) DeleteObject(gMemBmp);
        gMemDC = nullptr;
        gMemBmp = nullptr;
        gMemW = gMemH = 0;
        return;
    }
    gMemOldBmp = SelectObject(gMemDC, gMemBmp);
    gMemW = width;
    gMemH = height;
}

void CreateFonts() {
    if (!gTitleFont) {
        gTitleFont = CreateFontW(-16, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                 CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                 DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    }
    if (!gTextFont) {
        gTextFont = CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    }
    if (!gValueFont) {
        gValueFont = CreateFontW(-10, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                 CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                 FIXED_PITCH | FF_MODERN, L"Consolas");
    }
}

void FreeFonts() {
    if (gTitleFont) { DeleteObject(gTitleFont); gTitleFont = nullptr; }
    if (gTextFont) { DeleteObject(gTextFont); gTextFont = nullptr; }
    if (gValueFont) { DeleteObject(gValueFont); gValueFont = nullptr; }
}

void FreeMem() {
    if (gMemDC) {
        SelectObject(gMemDC, gMemOldBmp);
        DeleteDC(gMemDC);
        gMemDC = nullptr;
    }
    if (gMemBmp) {
        DeleteObject(gMemBmp);
        gMemBmp = nullptr;
    }
    gMemW = gMemH = 0;
}

}  // namespace

bool RegisterEqWindowClass(HINSTANCE hInst, HICON big, HICON small) {
    gInst = hInst;
    WNDCLASSEX wc = { sizeof(wc) };
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = EqProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = EQ_CLASS;
    wc.hIcon = big;
    wc.hIconSm = small;
    return RegisterClassEx(&wc) != 0;
}

void ShowEqWindow() {
    if (!gEq) {
        RECT rc = { 0, 0, DpiScale(EQ_CW), DpiScale(EQ_CH) };
        AdjustWindowRect(&rc, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, FALSE);
        gEq = CreateWindowExW(
            0, EQ_CLASS, L"Equalizer \u2014 15 bands",
            WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
            CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left,
            rc.bottom - rc.top, nullptr, nullptr, gInst, nullptr);
        if (!gEq) {
            return;
        }
        EqApplyTopmost();
    }

    // Centraliza na área útil do monitor onde o painel principal está.
    RECT vr = {};
    RECT er = {};
    if (gMain) GetWindowRect(gMain, &vr);
    GetWindowRect(gEq, &er);
    const int w = er.right - er.left;
    const int h = er.bottom - er.top;

    HMONITOR mon = MonitorFromRect(&vr, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = { sizeof(mi) };
    if (GetMonitorInfoW(mon, &mi)) {
        const RECT& work = mi.rcWork;
        const int x = work.left + ((work.right - work.left) - w) / 2;
        const int y = work.top + ((work.bottom - work.top) - h) / 2;
        SetWindowPos(gEq, HWND_TOP, x, y, 0, 0,
                     SWP_NOSIZE | SWP_SHOWWINDOW);
    } else {
        SetWindowPos(gEq, HWND_TOP, 0, 0, 0, 0,
                     SWP_NOSIZE | SWP_NOMOVE | SWP_SHOWWINDOW);
    }
    ShowWindow(gEq, SW_SHOW);
    SetForegroundWindow(gEq);
}

void DestroyEqWindow() {
    if (gEq) {
        DestroyWindow(gEq);
        gEq = nullptr;
    }
}

void EqInitEngine() {
    if (gState.eqEnabled) {
        StartEngine(false);
    }
}

void EqShutdown() {
    audio::EqStop();
}

void EqApplyTopmost() {
    if (!gEq) {
        return;
    }
    SetWindowPos(gEq, gState.topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0,
                 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

namespace {

LRESULT CALLBACK EqProc(HWND h, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        CreateFonts();
        SetTimer(h, IDT_EQ_STATUS, 100, nullptr);
        return 0;

    case WM_TIMER:
        if (wParam == IDT_EQ_STATUS && IsWindowVisible(h)) {
            InvalidateRect(h, nullptr, FALSE);
        }
        return 0;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc = {};
        GetClientRect(h, &rc);
        const int width = rc.right - rc.left;
        const int height = rc.bottom - rc.top;
        if (width > 0 && height > 0) {
            EnsureMem(dc, width, height);
            if (gMemDC) {
                SetMapMode(gMemDC, MM_ANISOTROPIC);
                SetWindowExtEx(gMemDC, EQ_CW, EQ_CH, nullptr);
                SetViewportExtEx(gMemDC, width, height, nullptr);
                DrawEq(gMemDC);
                BitBlt(dc, 0, 0, width, height, gMemDC, 0, 0, SRCCOPY);
            }
        }
        EndPaint(h, &ps);
        return 0;
    }

    case WM_DPICHANGED: {
        // Não altera o gDpi global (a janela principal pode estar em outro
        // monitor); a pintura usa mapeamento lógico e só o tamanho depende do DPI.
        const int dpi = HIWORD(wParam);
        const RECT* suggested = reinterpret_cast<const RECT*>(lParam);
        RECT rc = { 0, 0, MulDiv(EQ_CW, dpi, 96), MulDiv(EQ_CH, dpi, 96) };
        AdjustWindowRect(&rc, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, FALSE);
        SetWindowPos(h, nullptr, suggested->left, suggested->top,
                     rc.right - rc.left, rc.bottom - rc.top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }

    case WM_LBUTTONDOWN: {
        POINT p = ToLogical(h, lParam);
        RECT r = InputRect();
        if (PtInRect(&r, p)) {
            ShowDeviceMenu(h, true);
            return 0;
        }
        r = OutputRect();
        if (PtInRect(&r, p)) {
            ShowDeviceMenu(h, false);
            return 0;
        }
        r = OnRect();
        if (PtInRect(&r, p)) {
            if (gState.eqEnabled) {
                StopEngine();
            } else {
                StartEngine(true);
            }
            InvalidateRect(h, nullptr, FALSE);
            RequestRepaint();
            return 0;
        }
        r = FlatRect();
        if (PtInRect(&r, p)) {
            Flatten();
            return 0;
        }

        const int band = BandAt(p);
        if (band >= 0) {
            gDragging = true;
            gDragBand = band;
            SetCapture(h);
            const float t = static_cast<float>(kSliderBottom - p.y) /
                            static_cast<float>(kSliderBottom - kSliderTop);
            SetBandGain(band, TToGain(t));
            InvalidateRect(h, nullptr, FALSE);
            RequestRepaint();
        }
        return 0;
    }

    case WM_MOUSEMOVE:
        if (gDragging && gDragBand >= 0 && (wParam & MK_LBUTTON)) {
            POINT p = ToLogical(h, lParam);
            const float t = static_cast<float>(kSliderBottom - p.y) /
                            static_cast<float>(kSliderBottom - kSliderTop);
            SetBandGain(gDragBand, TToGain(t));
            InvalidateRect(h, nullptr, FALSE);
            RequestRepaint();
        }
        return 0;

    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED:
        if (gDragging) {
            gDragging = false;
            gDragBand = -1;
            if (msg == WM_LBUTTONUP && GetCapture() == h) {
                ReleaseCapture();
            }
            SaveIni();
        }
        return 0;

    case WM_LBUTTONDBLCLK: {
        const POINT p = ToLogical(h, lParam);
        const int band = BandAt(p);
        if (band >= 0) {
            SetBandGain(band, 0.0f);
            SaveIni();
            InvalidateRect(h, nullptr, FALSE);
            RequestRepaint();
        }
        return 0;
    }

    case WM_MOUSEWHEEL: {
        POINT p = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        ScreenToClient(h, &p);
        RECT rc = {};
        GetClientRect(h, &rc);
        const int cw = std::max(1, static_cast<int>(rc.right));
        const int chh = std::max(1, static_cast<int>(rc.bottom));
        p.x = MulDiv(p.x, EQ_CW, cw);
        p.y = MulDiv(p.y, EQ_CH, chh);
        const int band = BandAt(p);
        if (band >= 0) {
            const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            float db = gState.eqGains[static_cast<std::size_t>(band)];
            if (db <= -119.0f) db = kMinDb;
            db += (delta > 0 ? 0.5f : -0.5f);
            SetBandGain(band, std::round(db * 2.0f) / 2.0f);
            SaveIni();
            InvalidateRect(h, nullptr, FALSE);
            RequestRepaint();
        }
        return 0;
    }

    case WM_CLOSE:
        ShowWindow(h, SW_HIDE);
        return 0;

    case WM_DESTROY:
        KillTimer(h, IDT_EQ_STATUS);
        FreeMem();
        FreeFonts();
        return 0;
    }

    return DefWindowProc(h, msg, wParam, lParam);
}

}  // namespace
