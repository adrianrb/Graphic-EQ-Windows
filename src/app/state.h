// Estado compartilhado: preferências, níveis exibidos e handles das janelas.
#pragma once
#include <windows.h>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

// Bandas do equalizador (independentes das 3..19 bandas do display).
inline constexpr int EQ_BANDS = 15;

struct AppState {
    int bands = 15;                    // 3..19
    int sensitivity = 50;              // 0..100 -> ganho 0,45..1,55
    int opacity = 85;                  // 0..100 (% do fundo do painel)
    int width = 520;                   // largura do cliente em pixels
    COLORREF color = RGB(0, 229, 255); // cor base dos LEDs
    bool traffic = false;              // tema verde/amarelo/laranja/vermelho
    bool showPeak = true;
    bool topmost = true;
    bool hideOnHover = false;          // esconder o painel quando o mouse passa por cima
    bool startup = false;

    // Equalizador global (desligado por padrão: sem cabo, o app continua
    // apenas como visualizador).
    bool eqEnabled = false;
    std::array<float, EQ_BANDS> eqGains{};
    std::wstring eqInputId;   // endpoint de captura (CABLE Output)
    std::wstring eqOutputId;  // endpoint de reprodução física
};

extern AppState gState;

// Níveis em 0..1: alvo vindo da FFT, valor suavizado e pico com hold.
extern std::vector<float> gRaw;
extern std::vector<float> gDisplay;
extern std::vector<float> gPeak;
extern std::vector<std::uint64_t> gPeakAt;

extern bool      gCaptureReady;
extern ULONGLONG gLastAudioMs;   // último quadro de FFT recebido
extern ULONGLONG gLastTickMs;    // último tick do timer de áudio

extern HWND gMain;
extern HWND gOpts;
extern HWND gEq;

// DPI efetivo atual. Começa no monitor primário e é atualizado quando o painel
// recebe WM_DPICHANGED. Os tamanhos persistidos (W, MIN_WIDTH, MAX_WIDTH) são
// lógicos, em unidades de 96 dpi.
extern int gDpi;

float GainFromSensitivity(int percent);
void  ResetLevels(int bands);

void InitDpi();
int  DpiScale(int px);
int  MaxPanelWidth();   // largura lógica que cabe na área de trabalho
