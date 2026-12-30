# Graphic EQ — Windows

[English](README.md)

Visualizador de espectro da saída padrão do Windows, port nativo do
[`graph-eq`](../graph-eq) Android para **C++17 + Win32 + GDI + WASAPI loopback**.
A partir da 1.3.0 inclui um equalizador gráfico opcional de 15 bandas, com
processamento global via cabo virtual (VB-Cable). A versão 1.4.0 adiciona a
opção de esconder o painel com transição suave quando o mouse passa por cima.

Versão atual: **1.4.0**.

<img src="icon128x128.png" alt="Ícone do Graphic EQ" width="96">

## Telas

**Painel principal** — espectro da saída padrão, 15 bandas e pico:

<img src="docs/screenshots/main-window.png" alt="Painel principal do Graphic EQ" width="720">

**Janela do equalizador** — equalizador gráfico de 15 bandas com sliders, valores de ganho e indicador de clip:

<img src="docs/screenshots/main-window.png" alt="Janela do equalizador do Graphic EQ" width="720">

**Opções** — análise, aparência e comportamento:

<img src="docs/screenshots/options.png" alt="Janela de opções do Graphic EQ" width="520">

**Menu de contexto** — o mesmo menu abre pelo ícone da bandeja:

<img src="docs/screenshots/context-menu.png" alt="Menu de contexto do Graphic EQ" width="720">

**Sobre** — versão e informações do projeto:

<img src="docs/screenshots/about.png" alt="Diálogo Sobre do Graphic EQ" width="400">

## O que faz

- Analisa o áudio que está tocando no dispositivo de saída padrão (loopback),
  sem tocar ou modificar o som.
- Acompanha a troca do dispositivo de saída padrão: se você mudar a saída no
  Windows, a captura é reinicializada sozinha em cerca de 1 s.
- FFT de 2048 amostras com janela Hann, recalculada a cada 10 ms.
- 3 a 19 bandas logarítmicas entre 25 Hz e 16 kHz.
- Escala de −72 a −6 dB com tilt de +2,5 dB/oitava, como no app Android.
- LED **Clip** no topo da tela do equalizador, com latch de ~1 s.
- EQ gráfico opcional de 15 bandas (−∞ a +12 dB, biquads peaking RBJ), com
  suavização de 50 ms, auto-headroom e ajuste em tempo real.
- Com o EQ ligado, o app captura o cabo virtual (`CABLE Output`), processa e
  reproduz no dispositivo físico escolhido, sem alterar o restante do sistema.
- Sem VB-Cable instalado, o app continua funcionando apenas como visualizador.
- LEDs com ataque de 35 ms, queda de 100 ms, pico com hold de 350 ms e
  tema semáforo opcional.
- Painel sem moldura, sempre visível, arrastável e com opacidade ajustável
  de 0% a 100% no fundo (LEDs, texto e borda continuam opacos). Mesmo em 0%
  o painel continua arrastável.
- Opção **Esconder ao passar o mouse**: o painel some com fade de 200 ms
  quando o cursor passa sobre ele e reaparece suavemente quando o cursor sai.
- Interface ciente de DPI (PerMonitorV2) e com visual styles do Windows;
  os tamanhos persistidos são lógicos (96 dpi) e escalam no início do app.
- Opções de sensibilidade, largura, cor dos LEDs, tema, pico, topmost, esconder
  ao passar o mouse (checkbox abaixo de **Always on top**) e inicialização com
  o Windows.
- Ícone na bandeja, instância única e configuração persistida em
  `GraphicEQ.ini` ao lado do `.exe`.
- Um único `.exe` estático: sem DLLs de runtime do MinGW, rede ou telemetria.

## Janela do equalizador (equalizador gráfico de 15 bandas)

Ao clicar no botão **EQ** no canto superior esquerdo do painel principal (ou
selecionar **Equalizer** no menu de contexto), a janela do equalizador é
aberta. Esta janela possui um equalizador gráfico de 15 bandas com os
seguintes controles:

### Sliders de banda (um por faixa frequencial)

- De 3 a 19 bandas são suportadas; o v1.3.0 usa **15 bandas** por padrão,
  distribuídas logaritmicamente entre **25 Hz e 16 kHz**.
- Cada banda possui um slider vertical com um thumb arrastável que ajusta o ganho
  de -12 dB (para baixo) a +12 dB (para cima). Zero dB está no centro.
- **Arrastar o thumb** para cima ou para baixo ajusta o ganho em tempo real.
- **Clique direto na track do slider** define o ganho naquela posição.
- **Roda do mouse** sobre uma banda: rota o ganho em passos de 0,5 dB.
- **Duplo clique** sobre uma banda: redefine essa banda para 0 dB instantaneamente.
- **Shift+duplo clique** ou **duplo clique rápido**: também zera a banda em 0 dB.
- O layout visual mostra a etiqueta de frequência de cada banda (do band plan)
  e o valor atual de ganho exibido abaixo do slider.

### Seleção de dispositivos

- **Clique direito na área "Entrada" (à esquerda da janela)**: abre um menu de
  dispositivos listando todos os dispositivos de captura disponíveis. Selecione
  `CABLE Input` (ou outro microfone/line-in) para capturar áudio para processamento
  do EQ.
- **Clique direito na área "Saída" (à direita da janela)**: abre um menu de
  dispositivos listando todos os dispositivos de renderização disponíveis. Selecione
  a saída física (café-fone, speakers, etc.) onde o áudio processado será
  reproduzido.
- Se o **VB-Cable não for detectado**, ativar o EQ mostra um diálogo informativo
  com instruções para instalar o VB-Cable, definir `CABLE Input` como saída
  padrão do Windows e escolher `CABLE Output` como dispositivo de entrada do EQ.
- As escolhas de dispositivo são salvas no `GraphicEQ.ini` e persistem entre sessões.

### Toggle EQ ON/OFF

- Botão **topo (EQ ON/OFF)**: engaja ou desengaja todo o equalizador de 15 bandas.
- Quando **EQ está LIGADO**: o app captura o `CABLE Output`, aplica todos os 15
  filtros biquad com os ganhos atuais dos sliders e reproduz o sinal processado
  no dispositivo físico selecionado. O painel principal muda para mostrar o sinal
  pós-EQ.
- Quando **EQ está DESLIGADO**: o app retorna ao modo loopback padrão; o painel
  principal mostra a saída padrão não processada. Todas as posições dos sliders
  são preservadas para recall instantâneo quando reativado.
- O botão alterna o estado persistente (salvo no `GraphicEQ.ini`).

### Botão FLAT

- **Botão inferior (FLAT)**: redefine **todas as 15 bandas para 0 dB** simultaneamente.
- Após pressionar FLAT, a configuração é salva no `GraphicEQ.ini` e o display
  atualiza imediatamente.
- Útil para retornar rapidamente à resposta neutra após experimentar ganhos
  extremos.

### Indicador de clip

- LED **vermelho** no canto superior direito da janela do equalizador.
- Ilumina (e "trava" por ~1 s) quando o ganho de alguma banda causa clipping
  (a saída excede 0 dBFS).
- O "trava" mantém o texto "CLIP" visível por aproximadamente 1 segundo após o
  evento de clipping cessar, depois desaparece.
- Ajuda a identificar se algum slider está configurado muito alto para o material
  atual.

### Barra de status

- Texto no centro superior mostra o estado atual: taxas de amostra (capture vs
  render), se o EQ está ativado, nomes dos dispositivos e qualquer mensagem de
  erro (ex.: "VB-Cable não encontrada").

### Suporte de teclado

- Após clicar em uma banda para focá-la, as **setas** ajustam o ganho em **0,1 dB**,
  **Shift+setas** ajustam em **1 dB**.
- **Home/End** definem a banda focada para +12 dB / -12 dB.
- **Esc** fecha a janela do equalizador e retorna ao painel principal.

Todos os ganhos dos sliders, seleções de dispositivos, estado EQ ON/OFF e
histórico FLAT são persistidos no `GraphicEQ.ini` ao lado do executável e
restaurados na próxima inicialização.

## Importante

Este programa é **visualizador por padrão**. Ele apenas lê a saída padrão do
Windows via WASAPI loopback e não altera o áudio reproduzido.

O equalizador é opcional e exige um cabo virtual. O roteamento esperado é:

```
Windows (saída padrão) -> CABLE Input -> CABLE Output -> Graphic EQ -> alto-falantes
```

Nesse modo o app deixa de ser um mero visualizador: ele aplica os 15 filtros e
reproduz o resultado no dispositivo físico selecionado. O display passa a usar o
sinal pós-EQ. Sem o cabo, o EQ fica desativado e o comportamento é idêntico ao
visualizador da 1.2.0.

O loopback só recebe dados enquanto há reprodução. Com o player pausado, o painel
fica em silêncio (comportamento esperado). Aplicativos que usam modo exclusivo ou
ASIO podem não ser capturados pelo loopback compartilhado.

O downmix escolhe, por amostra, o canal de maior valor absoluto (preservando o
sinal). Isso evita que um estéreo fora de fase (L = −R) apareça como silêncio.

## Uso

- **Arraste** o painel com o botão esquerdo para movê-lo.
- **Duplo clique** abre as opções.
- **Botão EQ** no topo esquerdo do painel (ou o menu) abre o equalizador.
- No equalizador, arraste os sliders; duplo clique ou roda do mouse ajusta/zera
  uma banda. `FLAT` volta todas as bandas para 0 dB e `EQ LIGADO/DESLIGADO`
  inicia ou para o processamento.
- **Clique direito** abre o menu: opções, equalizador, tamanho, sempre visível,
  sobre e sair.
- O **ícone da bandeja** abre o mesmo menu.
- `Alt+F4` encerra.

As opções são aplicadas na hora. O botão **Salvar** grava o `.ini`; fechar pelo
`X` apenas esconde a janela de opções. O programa também salva ao arrastar,
redimensionar ou sair.

## Build

Requisitos no Linux/WSL:

- `x86_64-w64-mingw32-g++` (GCC 12 ou mais novo)
- `x86_64-w64-mingw32-windres`
- `make`
- `python3` (opcional; apenas para `make dist`)

```sh
make release  # release -> output/GraphicEQ.exe
make          # alias para o build release
make test     # roda os testes de DSP no host
make dist     # empacota os zips portáteis en-US e pt-BR em output/
make clean    # apaga build/ e output/
```

Roteiro de teste manual de GUI/WASAPI/DPI: `docs/SMOKE_TEST.md`.

O build padrão é release: `-O2 -DNDEBUG` e link com `-s` (sem símbolos de
depuração). O `Makefile` usa `-static`; sem isso o executável dependeria de
`libstdc++-6.dll`, `libgcc_s_seh-1.dll` e `libwinpthread-1.dll`. Para conferir:

```sh
x86_64-w64-mingw32-objdump -p output/GraphicEQ.exe | grep "DLL Name"
```

Devem aparecer apenas DLLs do sistema (KERNEL32, USER32, GDI32, OLE32,
COMCTL32, COMdlg32, ADVAPI32, SHELL32, msvcrt).

O ícone é gerado por `tools/make_icon.py` (requer Pillow) e já está versionado em
`src/res/app.ico`; o build não precisa de Python. O `make dist` usa
`tools/make_dist.py` (somente biblioteca padrão do Python).

## Estrutura

```
src/main.cpp              entrada, instância única, Alt+F4
src/app/                  ids, estado global, configuração e versão
src/audio/capture.*       WASAPI loopback do dispositivo padrão
src/audio/engine.*        motor do EQ: captura, fila, EQ, resampler e tap
src/audio/devices.*       enumeração/seleção de endpoints WASAPI
src/audio/wasapi_stream.* captura e reprodução compartilhadas por evento
src/dsp/                  FFT, plano de bandas, análise, envelope e EQ 15 bandas
src/gfx/render.*          desenho GDI e janela em camadas
src/ui/                   janela principal, equalizador, opções, menu e bandeja
src/res/                  ícone, manifesto, metadados e IDs de recurso
tests/dsp_test.cpp        teste de host (FFT/bandas/envelope/escala)
tools/make_icon.py        gerador do ícone
tools/make_dist.py        empacotador do zip portátil
docs/SMOKE_TEST.md        roteiro de teste manual (Windows)
docs/screenshots/         capturas de tela usadas no README
```

## Configuração

`GraphicEQ.ini` fica ao lado do executável e usa a seção `[EQ]`:

| Chave | Padrão | Significado |
| --- | --- | --- |
| `X`, `Y` | canto superior direito | posição do painel |
| `W` | `520` | largura lógica em unidades de 96 dpi (260–1300) |
| `Bands` | `15` | número de bandas (3–19) |
| `Sensitivity` | `50` | sensibilidade (0–100) |
| `Opacity` | `85` | opacidade do fundo do painel (0–100%) |
| `Color` | `16770304` | cor base dos LEDs (`COLORREF` em decimal; padrão `0x00FFE500`) |
| `Traffic` | `0` | tema semáforo (0/1) |
| `Peak` | `1` | exibir pico (0/1) |
| `Topmost` | `1` | sempre visível (0/1) |
| `HideOnHover` | `0` | esconder o painel ao passar o mouse (0/1) |
| `Startup` | `0` | iniciar com o Windows (0/1) |
| `EqEnabled` | `0` | equalizador ligado ao iniciar (0/1) |
| `EqInput` | vazio | ID do endpoint de captura (ex.: `CABLE Output`) |
| `EqOutput` | vazio | ID do endpoint físico de reprodução |
| `EqGain0`..`EqGain14` | `0` | ganho de cada banda em décimos de dB (−1200 a 120) |

Com `EqEnabled=1` e os IDs vazios, o app tenta escolher `CABLE Output` e a
saída física padrão automaticamente. Os ganhos usam décimos de dB para evitar
problemas de formatação de ponto flutuante no `.ini`.

O autostart usa `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`.

## Versão

`version.txt` é a fonte da verdade. A versão também aparece em
`src/app/version.h` (`APP_VERSION`), nos metadados de `src/res/app.rc` e no
`app.manifest`; o `make` falha se version.txt, version.h ou app.rc divergirem.

## Referências

- [`../graph-eq`](../graph-eq) — comportamento canônico de DSP e UI no Android.
- [`../VU-LED-Windows`](../VU-LED-Windows) — esqueleto Win32/WASAPI e gotchas de
  GDI usados como base.
