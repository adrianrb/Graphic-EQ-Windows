// Graphic EQ — visualizador de espectro e equalizador opcional de 15 bandas.
// Win32 + GDI + WASAPI, sem dependências externas.
//
// Interação:
//  - Arraste com o botão esquerdo para mover o painel.
//  - EQ button opens the equalizer window; double-click opens Options.
//  - Clique direito abre o menu e o ícone da bandeja tem o mesmo menu.
//  - Configuração em GraphicEQ.ini, ao lado do executável.

#ifndef UNICODE
#define UNICODE
#endif
#include <windows.h>
#include <commctrl.h>

#include <algorithm>
#include <cmath>

#include "app/config.h"
#include "app/ids.h"
#include "app/state.h"
#include "app/version.h"
#include "audio/capture.h"
#include "res/resource.h"
#include "ui/eq_window.h"
#include "ui/main_window.h"
#include "ui/options_window.h"
#include "ui/tray.h"

namespace {

void EnsureWindowVisible(HWND hwnd) {
    RECT wr = {};
    GetWindowRect(hwnd, &wr);
    HMONITOR mon = MonitorFromRect(&wr, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = { sizeof(mi) };
    if (!GetMonitorInfoW(mon, &mi)) {
        return;
    }

    RECT inter = {};
    if (IntersectRect(&inter, &wr, &mi.rcWork) &&
        (inter.right - inter.left) >= 40 && (inter.bottom - inter.top) >= 32) {
        return;
    }

    const int w = wr.right - wr.left;
    const int h = wr.bottom - wr.top;
    const int x = mi.rcWork.left + (mi.rcWork.right - mi.rcWork.left - w) / 2;
    const int y = mi.rcWork.top + (mi.rcWork.bottom - mi.rcWork.top - h) / 2;
    SetWindowPos(hwnd, nullptr, x, y, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmdShow) {
    HANDLE single = CreateMutexW(nullptr, FALSE,
                                 L"Local\\GraphicEQ_SingleInstance");
    if (single && GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND previous = FindWindowW(MAIN_CLASS, nullptr);
        if (previous) {
            if (IsIconic(previous)) {
                ShowWindow(previous, SW_RESTORE);
            }
            SetForegroundWindow(previous);
        }
        CloseHandle(single);
        return 0;
    }

    const HRESULT hrCom = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(hrCom) && hrCom != RPC_E_CHANGED_MODE) {
        MessageBoxW(nullptr,
                    L"Falha ao inicializar o COM. A captura de \u00e1udio "
                    L"n\u00e3o pode continuar.",
                    APP_NAME, MB_OK | MB_ICONERROR);
        CloseHandle(single);
        return 1;
    }
    const bool comInitialized = SUCCEEDED(hrCom);

    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_BAR_CLASSES };
    InitCommonControlsEx(&icc);

    InitDpi();
    ConfigInit();
    LoadIni();
    if (gState.startup) {
        (void)SetStartup(true);   // conserta o caminho se o .exe foi movido
    }
    OptionsInit();

    HICON bigIcon = static_cast<HICON>(LoadImageW(
        hInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
        GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0));
    HICON smallIcon = static_cast<HICON>(LoadImageW(
        hInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));

    const bool mainClassOk = RegisterMainWindowClass(hInst, bigIcon, smallIcon);
    const bool optClassOk = RegisterOptionsClass(hInst, bigIcon, smallIcon);
    const bool eqClassOk = RegisterEqWindowClass(hInst, bigIcon, smallIcon);
    if (!mainClassOk || !optClassOk || !eqClassOk) {
        MessageBoxW(nullptr, L"Falha ao registrar as janelas do aplicativo.",
                    APP_NAME, MB_OK | MB_ICONERROR);
        OptionsCleanup();
        if (smallIcon) DestroyIcon(smallIcon);
        if (bigIcon) DestroyIcon(bigIcon);
        if (comInitialized) CoUninitialize();
        CloseHandle(single);
        return 1;
    }

    TrayInit(smallIcon);

    const int width = std::clamp(gState.width, MIN_WIDTH, MaxPanelWidth());
    const int height = std::max(80, static_cast<int>(
                                      std::lround(width * PANEL_ASPECT)));
    gState.width = width;
    const int windowWidth = DpiScale(width);
    const int windowHeight = DpiScale(height);

    int x = CW_USEDEFAULT;
    int y = CW_USEDEFAULT;
    if (gIniWindow.hasXY) {
        x = gIniWindow.x;
        y = gIniWindow.y;
    } else {
        RECT work = {};
        if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0)) {
            x = work.right - windowWidth - DpiScale(24);
            y = work.top + DpiScale(24);
        }
    }

    gMain = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TOOLWINDOW, MAIN_CLASS,
        L"Graphic EQ \u2014 Sa\u00edda Padr\u00e3o", WS_POPUP,
        x, y, windowWidth, windowHeight, nullptr, nullptr, hInst, nullptr);
    if (!gMain) {
        OptionsCleanup();
        if (smallIcon) DestroyIcon(smallIcon);
        if (bigIcon) DestroyIcon(bigIcon);
        if (comInitialized) CoUninitialize();
        CloseHandle(single);
        return 1;
    }

    ApplyTopmost();
    ShowWindow(gMain, nCmdShow);
    UpdateWindow(gMain);
    EnsureWindowVisible(gMain);

    // Se falhar (sem dispositivo), o Poll tenta de novo a cada ~1 s.
    gAudio.Init();
    EqInitEngine();

    ACCEL accel[1] = { { static_cast<BYTE>(FVIRTKEY | FALT), VK_F4,
                         IDM_EXIT } };
    HACCEL hAccel = CreateAcceleratorTableW(accel, 1);

    MSG msg;
    while (GetMessage(&msg, nullptr, 0, 0)) {
        if (hAccel && TranslateAcceleratorW(gMain, hAccel, &msg)) {
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    if (hAccel) DestroyAcceleratorTable(hAccel);
    EqShutdown();
    OptionsCleanup();
    if (smallIcon) DestroyIcon(smallIcon);
    if (bigIcon) DestroyIcon(bigIcon);
    if (comInitialized) CoUninitialize();
    if (single) CloseHandle(single);
    return static_cast<int>(msg.wParam);
}
