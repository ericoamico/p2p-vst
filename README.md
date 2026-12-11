# P2P Master Send — plugin VST3 (JUCE) para o P2P Call

Plugin para o REAPER que **compartilha a master na sala do P2P Call**. Ele fica no FX da
master, deixa o áudio passar sem nenhuma alteração e manda uma cópia para o app P2P Call
aberto no mesmo PC, que soma essa cópia ao que vai para a sala — todos os participantes
(desktop e web) ouvem a master do REAPER, sem renegociação.

```
REAPER (master) ──► P2P Master Send ──TCP 127.0.0.1:47800──► P2P Call ──WebRTC/Opus──► sala
```

## Como usar

Requer o [P2P Call](https://github.com/ericoamico/p2p-call) **1.0.7 ou mais recente**.

1. Baixe `P2P-Master-Send-VST3.zip` em [Releases](https://github.com/ericoamico/p2p-vst/releases/latest)
   e descompacte a pasta `P2P Master Send.vst3` em `C:\Program Files\Common Files\VST3\`.
2. No REAPER: *Options → Preferences → Plug-ins → VST → Re-scan*.
3. Adicione **P2P Master Send** no FX da master (de preferência como **último** plugin,
   depois do limitador).
4. Abra o P2P Call e entre na sala. O plugin conecta sozinho (o app anuncia
   "REAPER conectado") e a master vai para a sala enquanto você estiver na chamada.

Controles (também aparecem como parâmetros na interface genérica do REAPER / OSARA):

| Controle | Função |
| --- | --- |
| Enviar a master para a sala | Liga/desliga o envio (automatizável) |
| Incluir metrônomo e tudo que o REAPER toca | Desligado: só o que passa pelo FX da master. Ligado: tudo que sai do REAPER (veja abaixo) |
| Volume do envio | −60 a +12 dB; só muda o que vai para a sala, não o que você ouve |
| Porta do P2P Call | Padrão 47800; só mude se mudou no app |
| Status | "Procurando o P2P Call", "Conectado" ou "Envio desligado", e qual modo está ativo (anunciado ao mudar) |

### Metrônomo e outros sons fora da master

O REAPER soma o **metrônomo** (e as prévias do Media Explorer, por exemplo) **depois** do FX da master,
então um plugin na master nunca os recebe. Com **"Incluir metrônomo e tudo que o REAPER toca"** marcado,
o plugin deixa de usar o áudio que passa por ele e captura a saída inteira do processo do REAPER pelo
loopback por processo do Windows — só o REAPER, nenhum outro programa (o P2P Call fica de fora, sem eco).

- Requer Windows 10 versão 2004 ou mais recente.
- Funciona com WASAPI (compartilhado), DirectSound e WaveOut. **Não funciona com ASIO nem WASAPI
  exclusivo**, que não passam pelo mixer do Windows; nesse caso o status avisa e o plugin continua
  enviando só a master.
- O volume do envio vale nos dois modos.

Observações:

- **Silenciar o microfone no P2P Call não corta a master** (igual ao áudio do PC na tela compartilhada).
- O áudio da chamada toca pelo P2P Call, não pelo REAPER, então os participantes não se ouvem de volta.
  Só não roteie o áudio do P2P Call para dentro do REAPER.
- Qualquer taxa do projeto funciona (44,1/48/96 kHz...): o plugin converte para 48 kHz, a taxa do Opus.
  A qualidade final segue a "Qualidade de envio" escolhida no P2P Call (use 256–510 kbps para música).
- O REAPER e o microfone usam relógios de placas diferentes. O P2P Call mantém um pré-buffer de 40 ms
  e, se o atraso passar de 200 ms, descarta só o excesso (volta a 60 ms) — com placas diferentes,
  sessões longas podem ter um clique raro.

## Compilar

Requisitos: Visual Studio 2022 (carga "Desenvolvimento para desktop com C++") e CMake ≥ 3.22.
O JUCE 8 é baixado automaticamente (ou use uma cópia local com `-DJUCE_DIR=C:/JUCE`).

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Resultado: `build\P2PMasterSend_artefacts\Release\VST3\P2P Master Send.vst3`.
O GitHub Actions (`.github/workflows/build.yml`) faz o mesmo e publica o `.vst3` como artefato.

## Protocolo (plugin → P2P Call)

TCP em `127.0.0.1:47800` (só loopback). O P2P Call escuta (`Audio/VstAudioBridge.cs`); o plugin
conecta e tenta de novo a cada segundo. Ao conectar, envia um cabeçalho de 16 bytes little-endian:

| Bytes | Conteúdo |
| --- | --- |
| 0–3 | `P2PV` |
| 4–7 | versão (`1`) |
| 8–11 | taxa (`48000`) |
| 12–15 | canais (`2`) |

Depois, um fluxo contínuo de `float32` estéreo intercalado (E, D, E, D…) a 48 kHz.
Uma conexão por vez: a mais recente substitui a anterior.

## Estrutura

| Arquivo | Conteúdo |
| --- | --- |
| `Source/PluginProcessor.*` | Passa o áudio adiante e copia para o envio (parâmetros, estado salvo no projeto) |
| `Source/MasterSender.*` | FIFO sem trava + thread de rede: conexão, conversão para 48 kHz, envio |
| `Source/ProcessLoopback.*` | Captura de tudo que o processo do REAPER toca (loopback por processo do Windows) |
| `Source/Text.h` | `U8(...)`: textos com acento (o projeto compila com `/utf-8`) |
| `Source/PluginEditor.*` | Janela acessível (leitor de tela e teclado) |
