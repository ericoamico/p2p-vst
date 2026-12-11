#pragma once

#include <memory>
#include <string>
#include <vector>

namespace p2p
{

/**
    Captura tudo que o próprio processo do REAPER toca (master + metrônomo, prévias do
    Media Explorer etc.) com o loopback por processo do Windows (Windows 10 2004+).

    O metrônomo do REAPER é somado depois do FX da master, então um plugin na master nunca o
    recebe; capturando a saída do processo, ele vem junto. Só o REAPER é capturado: o P2P Call
    e outros programas ficam de fora. Não funciona com ASIO nem WASAPI exclusivo, que não passam
    pelo mixer do Windows.

    Fica num arquivo sem JUCE porque o cabeçalho do Windows exige NTDDI_VERSION mais novo.
    Todos os métodos devem ser chamados na mesma thread.
*/
class ProcessLoopback
{
public:
    static constexpr int sampleRate = 48000; // já na taxa do protocolo: sem conversão

    ProcessLoopback();
    ~ProcessLoopback();

    /** Inicia a captura. Em caso de falha devolve false e preenche error. */
    bool start (std::string& error);
    void stop();

    /** Para e libera o COM; chamar na mesma thread antes de ela terminar. */
    void shutdown();
    bool isRunning() const noexcept;

    /**
        Espera até timeoutMs por áudio e acrescenta em out (float32 estéreo intercalado,
        48 kHz). Devolve false se a captura falhou (ex.: dispositivo removido).
    */
    bool read (std::vector<float>& out, int timeoutMs);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace p2p
