# Teste manual — Graphic EQ 1.4.0

[English](SMOKE_TEST.md)

Testes de host (`make test`) cobrem DSP, bandas, envelope, escala, conversão de
amostras, resampler e os 15 biquads. Os itens abaixo precisam ser executados no
Windows, com o `.exe` release.

**Pré-requisitos:** Windows 10/11 x64, `GraphicEQ.exe` 1.4.0, um player de
áudio e, para DPI, um monitor com escala diferente da primária (se possível).
Para o equalizador: VB-Cable instalado e `CABLE Input` definido como saída
padrão do Windows.

## Captura e troca de dispositivo

- [ ] Abrir o app com a saída padrão ativa e tocar música: os LEDs acompanham o som.
- [ ] Trocar a saída padrão no Windows durante a reprodução (alto-falante ↔ headset).
- [ ] Confirmar que a captura volta em ~1 s, sem reiniciar o app.
- [ ] Pausar o player: status `SEM ÁUDIO` após ~1,5 s e LEDs zerados.
- [ ] Desativar todos os dispositivos de saída e abrir o app: status `SEM CAPTURA`,
      sem travar; reativar um dispositivo e confirmar a recuperação.

## Downmix

- [ ] Tocar estéreo normal e conferir que o espectro reage.
- [ ] Tocar um sinal com canais fora de fase (L = −R): o gráfico **não** deve ficar
      em silêncio (o downmix usa o canal de maior valor absoluto).
- [ ] Repetir com saída mono, se o dispositivo permitir.

## Equalizador (com VB-Cable)

- [ ] Definir `CABLE Input` como saída padrão e abrir o app; clicar no botão
      **EQ** do painel: a janela do equalizador abre.
- [ ] Clicar em **EQ DESLIGADO**; escolher `CABLE Output` como entrada e os
      alto-falantes como saída; confirmar som e LEDs reagindo.
- [ ] Arrastar cada slider: o som muda em tempo real, sem estalos.
- [ ] Duplo clique e roda do mouse: banda zera/ajusta em passos de 0,5 dB.
- [ ] `FLAT` volta todas as bandas para 0 dB.
- [ ] Ajuste fino com teclas de seta: setas ajustam a banda selecionada em 0,1 dB,
      Shift+setas ajustam em 1 dB. Clique central ou duplo clique rápido zera a banda
      em 0 dB.
- [ ] Salvar/carregar presets do EQ via menu: `Salvar preset do EQ` / `Carregar preset do EQ`
      armazena/retorna todos os 15 ganhos de banda para o `.ini` para recall na reinicialização.
- [ ] Toggle EQ ON/OFF: botão engaja/desengaja o processamento de 15 bandas mantendo
      todas as posições dos sliders para recall instantâneo.
- [ ] Ganhos altos (+12 dB) não distorcem além do clip esperado; o LED **CLIP**
      acende por ~1 s.
- [ ] Fechar e reabrir o app: ganhos, dispositivos e estado do EQ persistem.
- [ ] Sem VB-Cable (ou com `CABLE Output` inexistente), ligar o EQ mostra aviso e
      mantém o app funcionando como visualizador.
- [ ] Trocar a saída física no seletor com o EQ ligado: o áudio continua no novo
      dispositivo.
- [ ] Com o EQ ligado, o display mostra o sinal pós-EQ; ao desligar, volta ao
      loopback da saída padrão.

## DPI e multi-monitor

- [ ] Testar em 100%, 150% e 200%: texto, LEDs e borda nítidos, sem corte.
- [ ] Mover o painel entre monitores com DPIs diferentes: ele mantém a largura
      lógica e é redesenhado no tamanho físico do monitor.
- [ ] Abrir as Opções em cada escala: controles e fontes utilizáveis, slider de
      largura dentro do limite da tela.
- [ ] Com `W=520` no `.ini`, alternar 100% ↔ 150% e reiniciar: a largura física
      acompanha a escala, a lógica continua 520.

## Opacidade e renderização

- [ ] Opacidade 0%: fundo invisível, LEDs/texto/borda visíveis.
- [ ] Com opacidade 0%, arrastar o painel pelo corpo: continua arrastável.
- [ ] Opacidade 100%: LEDs e pico sem contorno preto ou “furos” transparentes.
- [ ] Alternar tema semáforo e tema simples; conferir cores e pico branco/colorido.

## Esconder ao passar o mouse

- [ ] Marcar **Esconder ao passar o mouse** nas Opções: passar o cursor sobre o
      painel faz um fade-out em ~200 ms; tirar o cursor faz o fade-in suave.
- [ ] Se o cursor sair durante o fade-out, o painel volta suavemente sem ficar oculto.
- [ ] O arrasto não é interrompido pelo fade; o painel volta a aceitar cliques ao
      desmarcar a opção.
- [ ] `HideOnHover` persiste no `GraphicEQ.ini` entre reinicializações.

## Inicialização com o Windows

- [ ] Marcar **Iniciar com o Windows** e conferir
      `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\GraphicEQ`.
- [ ] Desmarcar e confirmar a remoção do valor.
- [ ] Negar acesso à chave `Run` pelas permissões do regedit, tentar marcar e
      confirmar que o checkbox reverte com aviso (o app não deve mentir no `.ini`).

## UI, persistência e instância

- [ ] Abrir uma segunda instância: a janela existente recebe o foco.
- [ ] Testar duplo clique (Opções), clique direito (menu), bandeja e `Alt+F4`.
- [ ] Alterar bandas, sensibilidade, cor, pico, topmost e opacidade; fechar e
      reabrir: valores restaurados do `GraphicEQ.ini`.
- [ ] Arrastar o painel, sair e reabrir: posição restaurada; se o monitor sumiu,
      a janela reaparece visível.

## Portabilidade e metadados

- [ ] Extrair `GraphicEQ-1.4.0-win64-portable.zip` (en-US) ou
      `GraphicEQ-1.4.0-win64-portable-pt_BR.zip` (pt-BR) em uma pasta limpa e executar.
- [ ] Confirmar que não pede DLLs do MinGW e que usa visual styles do Windows.
- [ ] Conferir “Sobre” e propriedades do `.exe` com versão 1.4.0.
- [ ] Testar com um app em modo exclusivo/ASIO: comportamento esperado é não
      capturar o áudio desse app.

## Regressão rápida

- [ ] Menu Tamanho (75%–250%) e largura mínima/máxima continuam funcionando.
- [ ] Redimensionar/mover não deixa rastro no desktop nem perde a opacidade.
- [ ] Uso de CPU estável com o app parado e com áudio tocando.
