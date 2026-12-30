# AGENTS.md

## Current state

- Native Windows port of `../graph-eq` at **v1.4.0**: C++17 + Win32 + GDI + WASAPI,
  cross-compiled with MinGW-w64 to one portable `.exe`.
- Default behavior is a **visualizer**: it only reads the default output via WASAPI
  loopback and never modifies audio. v1.3.0 adds an optional global 15-band EQ
  (`EqEnabled`), processed through a virtual cable (VB-Cable); when enabled it
  captures `CABLE Output`, applies biquads and renders to the chosen physical output.
- Android-only plumbing (MediaProjection, overlay permission, foreground service, boot
  receiver) is intentionally not ported. The Windows equivalents are a frameless topmost
  panel, tray icon/menu, `GraphicEQ.ini`, and `HKCU\...\Run`.
- No CI yet. `make` and `make test` are the real entrypoints; do not invent others.

## Build and verify

```sh
make release         # release -> output/GraphicEQ.exe (-O2 -DNDEBUG, -s)
make                 # alias para release
make test            # compila e roda o teste de DSP no host (g++)
make dist            # zip portátil em output/GraphicEQ-<versão>-win64-portable.zip
make clean           # apaga build/ e output/
```

- Toolchain: `x86_64-w64-mingw32-g++` (GCC 12), `x86_64-w64-mingw32-windres`, `make`.
- Keep the checkout under `/mnt/c/...`, not `/home/...`; Windows tooling must see it.
- `-static` is mandatory. Without it the `.exe` depends on `libstdc++-6.dll`,
  `libgcc_s_seh-1.dll`, and `libwinpthread-1.dll`, absent on stock Windows. Verify with:
  `x86_64-w64-mingw32-objdump -p output/GraphicEQ.exe | grep "DLL Name"` — system DLLs only.
- `make test` has no Win32 dependency; it validates FFT, band mapping, dB normalization,
  silence decay, labels, envelope timing, multiple sample rates, and backlog handling.
  Manual GUI/WASAPI smoke testing must be done on Windows.
- `make dist` requires Python 3 (standard library only) and the release `.exe`.
- `build/`, `output/`, `*.ini`, and test captures are ignored.

## Layout

```
src/main.cpp                     entrada, instância única, acelerador Alt+F4
src/app/ids.h                    constantes, IDs, classes de janela
src/app/state.{h,cpp}            preferências, níveis e handles globais
src/app/config.{h,cpp}           GraphicEQ.ini + autostart no registro
src/app/version.h                APP_VERSION (sincronizado com version.txt)
src/audio/capture.{h,cpp}        WASAPI loopback -> amostras mono
src/audio/devices.{h,cpp}        enumeração/seleção de endpoints WASAPI
src/audio/wasapi_stream.{h,cpp}  captura/render compartilhados por evento
src/audio/engine.{h,cpp}         thread do EQ, fila, resampler, clip e tap
src/audio/sample_convert.{h,cpp} PCM <-> float, up/downmix
src/audio/drift_resampler.{h,cpp} interpolação cúbica com correção de drift
src/dsp/equalizer.{h,cpp}        15 biquads peaking RBJ, suavização e headroom
src/dsp/fft.{h,cpp}              FFT radix-2 in-place
src/dsp/band_plan.{h,cpp}        3–19 bandas log, 25 Hz–16 kHz, rótulos
src/dsp/spectrum.{h,cpp}         janela Hann, hop de 10 ms, escala dB/tilt
src/dsp/envelope.{h,cpp}         ataque/queda/pico (puro, testável no host)
src/gfx/render.{h,cpp}           painel GDI, paleta de LEDs, DIB + layered alpha
src/ui/main_window.{h,cpp}       timer de áudio, suavização, arrasto, comandos
src/ui/eq_window.{h,cpp}         tela do EQ (GDI, sliders, dispositivos, clip)
src/ui/options_window.{h,cpp}    janela de opções (controles criados em código)
src/ui/menu.{h,cpp}              menu de contexto
src/ui/tray.{h,cpp}              ícone da bandeja
src/res/                         app.ico, app.rc, app.manifest, resource.h
tests/dsp_test.cpp               teste de host do DSP
tests/equalizer_test.cpp         teste de host dos 15 biquads
tests/sample_convert_test.cpp    teste de host da conversão PCM/float
tests/drift_resampler_test.cpp   teste de host do resampler
tools/make_icon.py               gerador do ícone (Pillow; não faz parte do build)
tools/make_dist.py               empacotador do zip portátil (Python padrão)
docs/SMOKE_TEST.md               roteiro manual de GUI/WASAPI/DPI
```

## DSP / UI invariants (do not drift from graph-eq)

- Bandas: `3..19`, logarítmicas entre `25 Hz` e `16 kHz`. Bordas são médias geométricas;
  a primeira usa `max(20, c0*sqrt(c0/c1))`, a última `cN*sqrt(cN/cN-1)`.
- FFT de `2048` amostras com janela Hann; hop = `round(sampleRate/100)` (10 ms).
  Magnitude `4*hypot(re,im)/N`; pico por banda; `20*log10(pico)`; tilt de
  `+2.5 dB/oitava` relativo a 1 kHz; normalização `-72..-6 dB`.
- Níveis exibidos: ataque `35 ms`, queda `100 ms`, `dt` real do timer; pico com hold de
  `350 ms` e queda de `0.55/s`. Abaixo de `0.002` o nível zera. A lógica fica em
  `src/dsp/envelope.{h,cpp}` e é coberta por `make test`.
- Sensibilidade `0..100` mapeia ganho `0.45..1.55` (`sensitivity/100*1.1+0.45`) no nível
  normalizado, depois do DSP.
- Tema semáforo: verde `<60%`, amarelo `<85%`, laranja `<90%`, vermelho `>=90%`; pico
  branco. Tema simples: gradiente HSV da cor base, valor `0.72..1.0`, saturação caindo até
  `0.5` no topo.
- Sem áudio: `gRaw` zera depois de ~300 ms sem quadro; status vira `SEM ÁUDIO` após
  ~1500 ms. `SEM CAPTURA` quando o dispositivo/loopback falha.
- `AudioCapture::Poll` escolhe, por amostra, o canal de maior valor absoluto (preservando
  o sinal) e aceita float32/int16/int24/int32. Um estéreo fora de fase (`L = -R`) não vira
  silêncio. Enquanto `ready == false`, reabre o dispositivo a cada ~1 s.
- A cada ~1 s o app compara o ID do endpoint padrão; se o usuário trocar a saída no
  Windows, `Shutdown` + retry reabrem o loopback no dispositivo novo.
- Larguras persistidas (`W` no `.ini`, `MIN_WIDTH`, `MAX_WIDTH`) são lógicas, em unidades
  de 96 dpi. `DpiScale` converte para pixels físicos na criação/redimensionamento.

## EQ engine invariants (v1.3.0)

- `EqEnabled=0` by default: without the virtual cable the app must behave exactly like
  the v1.2.0 visualizer.
- Routing: Windows default output = `CABLE Input`; engine captures `CABLE Output`,
  applies the EQ and renders to a physical output. The display consumes the mono tap
  after the EQ while the engine is running; otherwise it falls back to `gAudio.Poll`.
- 15 bands use the same log centers as the display (25 Hz–16 kHz). Gains are `-120`
  (shown as −∞) to `+12 dB`. Filters are RBJ peaking biquads with 50 ms smoothing and
  automatic preamp based on the largest positive gain.
- One audio thread (`_beginthreadex`; the MinGW toolchain is win32-threads and has no
  `std::thread`). Capture and render are event-driven WASAPI shared mode. A ~30 ms
  queue absorbs jitter; the resampler ratio is trimmed by at most ±1% from queue fill.
- Capture and render may have different rates; `DriftResampler` converts with cubic
  interpolation and keeps its own pending buffer. No allocation in the render path.
- Clip is latched for ~1 s in the engine and shown by the EQ window's LED.
- `EqStart`/`EqStop` may be called from the UI thread; gains and enable state are
  atomics. Starting the engine shuts down `gAudio`; stopping it re-inits `gAudio`.

## Windows/GDI gotchas

- WASAPI loopback só entrega pacotes durante playback. Ausência de dados é normal; o app
  trata isso como silêncio. Apps em modo exclusivo/ASIO podem não ser capturados.
- Mutar o **endpoint** não silencia o loopback (o tap vem antes do mute do endpoint). Já o
  volume da sessão/app pode atenuar o sinal capturado; não use volume zero para testar
  silêncio sem confirmar o comportamento da máquina.
- O `ksmedia.h` do MinGW-w64 não define `KSDATAFORMAT_SUBTYPE_IEEE_FLOAT`; a GUID é definida
  manualmente em `src/audio/capture.cpp`. Não adicione `ksmedia.h`/`initguid.h` para
  "consertar" o link.
- `GetBuffer` precisa de buffers válidos e `ReleaseBuffer`; trate `AUDCLNT_S_BUFFER_EMPTY`
  e falhas (dispositivo removido/trocado) com `Shutdown` + retry.
- O timer de 10 ms dispara a ~15.6 ms. Ataque/queda são calculados por tempo decorrido; não
  assuma um tick fixo e não mexa na resolução global do timer do Windows.
- A janela é `WS_POPUP + WS_EX_LAYERED + WS_EX_TOOLWINDOW`. O desenho vai para um DIB 32bpp
  e é entregue por `UpdateLayeredWindow` com alpha pré-multiplicado.
- O alpha do fundo do painel é feito por igualdade exata com `kPanelRgb`
  (`RgbDword(kPanelColor)`, `RGB(6,20,25)`) em `src/gfx/render.cpp`: pixels dessa
  cor recebem a opacidade escolhida (0..100), LEDs/texto/borda ficam opacos e os cantos
  pretos ficam com alpha 1. Lembre que o DIB guarda `0x00RRGGBB` e `COLORREF` guarda
  `0x00BBGGRR`; não compare `pixels[i]` com `kPanelColor` diretamente. Se mudar a cor
  do painel ou usar essa cor em conteúdo, atualize a pós-produção de alpha.
- LEDs e pico precisam ser desenhados com `NULL_PEN`; a caneta padrão do DC deixa um
  contorno preto de 1 px (alpha 1) que vira furo transparente mesmo com opacidade 100%.
  O fundo usa no mínimo alpha 1, inclusive em 0%: o painel continua arrastável e só os
  LEDs/texto ficam visíveis (na prática, o fundo some).
- O manifesto `src/res/app.manifest` (RT_MANIFEST 1) pede comctl32 v6, PerMonitorV2 e
  long paths. A largura lógica é convertida com `MulDiv` por `DpiScale`; o painel trata
  `WM_DPICHANGED` para atualizar `gDpi`. Não remova o manifesto nem o `InitDpi`.
- `WM_ERASEBKGND` retorna 1; use `InvalidateRect` e redesenhe o DIB inteiro. Não pinte
  apenas regiões, ou o layered surface fica inconsistente.
- Arrastar é manual (cliente inteiro); não há barra de título. Duplo clique abre opções,
  clique direito abre o menu, bandeja tem o mesmo menu.
- `HideOnHover` (v1.4.0, padrão 0) esconde o painel quando o cursor entra no seu
  retângulo: fade de 200 ms via `SetRenderFade` (alpha multiplicado em
  `RenderLayered`); a janela só recebe `SW_HIDE` ao chegar a 0 e o fade é
  revertido se o cursor sair antes. Desativado durante o arrasto.
- `make dist` gera dois zips em `output/`: `GraphicEQ-<ver>-win64-portable.zip`
  (README en-US) e `GraphicEQ-<ver>-win64-portable-pt_BR.zip` (README pt-BR).

## Versioning and git

- `version.txt` é a fonte da verdade (`X.Y.Z`). `src/app/version.h` (`APP_VERSION`) e
  `src/res/app.rc` (`FILEVERSION`, `PRODUCTVERSION`, `FileVersion`, `ProductVersion`)
  devem ser bumpados juntos; o Makefile falha se divergirem. O `app.manifest` também
  carrega a versão do assembly e deve acompanhar o bump.
- Não commite `build/`, `output/`, binários gerados, `GraphicEQ.ini` ou capturas locais.
- O checkout usa `core.filemode=false` e `ignorecase=true` por estar em DrvFs.

## Reference implementations

- `../graph-eq/` — comportamento canônico:
  - `src/com/graph/eq/BandPlan.java`: faixas e rótulos.
  - `src/com/graph/eq/AudioCapture.java`: FFT/escala/tilt.
  - `src/com/graph/eq/EqualizerView.java`: ataque/queda, hold, cores.
  - `Fft.java`, `MainActivity.java`, `EqService.java`: demais referências de UI/serviço.
- `../VU-LED-Windows/` — esqueleto Win32/WASAPI e `AGENTS.md` com gotchas de GDI.
