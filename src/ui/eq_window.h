// Janela do equalizador: 15 sliders, seleção de dispositivos, FLAT, ON/OFF e
// LED de clip. Desenho e interação inteiramente em GDI, sem controles nativos.
#pragma once
#include <windows.h>

bool RegisterEqWindowClass(HINSTANCE hInst, HICON big, HICON small);
void ShowEqWindow();
void DestroyEqWindow();

// Resolve os dispositivos salvos e inicia o motor se o EQ estiver ligado.
void EqInitEngine();
void EqShutdown();
void EqApplyTopmost();
