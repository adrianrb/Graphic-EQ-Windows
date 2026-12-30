// Desenho do painel (GDI) e entrega via UpdateLayeredWindow.
#pragma once
#include <windows.h>

void DrawPanel(HDC hdc, int width, int height);
void RenderLayered();
void RequestRepaint();
void SetRenderFade(float fade);   // 0..1 multiplica o alpha de toda a janela
void InvalidatePalette();
void FreeRender();

// Verdadeiro se o ponto (cliente, em pixels) está sobre o botão EQ do painel.
bool IsEqButtonAt(int x, int y);
