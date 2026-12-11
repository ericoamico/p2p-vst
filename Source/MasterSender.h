#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

#include <atomic>
#include <memory>
#include <vector>

#include "ProcessLoopback.h"

namespace p2p
{

/*
    Protocolo com o P2P Call (lado do app: Audio/VstAudioBridge.cs)

    - TCP em 127.0.0.1:<porta> (padrão 47800). O P2P Call escuta; o plugin conecta.
    - Ao conectar, o plugin manda um cabeçalho de 16 bytes (little-endian):
          "P2PV" | uint32 versão (1) | uint32 taxa (48000) | uint32 canais (2)
    - Depois, um fluxo contínuo de float32 estéreo intercalado (E, D, E, D...) a 48 kHz,
      a mesma taxa do Opus da chamada. O plugin converte a taxa do projeto para 48 kHz.
*/
constexpr int kDefaultPort = 47800;
constexpr int kWireSampleRate = 48000;
constexpr int kProtocolVersion = 1;

/**
    Leva o áudio da thread de áudio do host até o P2P Call.

    A thread de áudio só copia amostras para uma FIFO sem trava (push); uma thread própria
    faz a conexão, a conversão de taxa e o envio pela rede, para nunca travar o REAPER.
*/
class MasterSender final : private juce::Thread
{
public:
    enum class State
    {
        Disabled,   // envio desligado no plugin
        Connecting, // procurando o P2P Call
        Connected   // enviando para o P2P Call
    };

    MasterSender();
    ~MasterSender() override;

    /** Chamado em prepareToPlay. */
    void setHostSampleRate (double sampleRate) noexcept;

    /** Thread de áudio: copia um bloco (com ganho em rampa) para a FIFO. Nunca bloqueia. */
    void push (const float* left, const float* right, int numSamples,
               float startGain, float endGain) noexcept;

    void setEnabled (bool shouldSend) noexcept { enabled.store (shouldSend); notify(); }
    void setPort (int newPort) noexcept;
    int getPort() const noexcept { return port.load(); }

    State getState() const noexcept { return static_cast<State> (state.load()); }

    /** Enviar tudo que o REAPER toca (metrônomo, prévias...) em vez de só o que passa pela master. */
    void setCaptureAll (bool shouldCaptureAll) noexcept { captureAll.store (shouldCaptureAll); notify(); }
    /** Volume do envio no modo "tudo que o REAPER toca" (na master ele vem por push). */
    void setGain (float newGain) noexcept { gain.store (newGain); }
    /** true enquanto a captura de tudo que o REAPER toca está ativa e conectada. */
    bool isCapturingAll() const noexcept { return usingLoopback.load(); }
    /** Motivo da última falha da captura de tudo (vazio se não falhou). Thread de mensagens. */
    juce::String getCaptureError() const;

private:
    void run() override;

    bool connect();
    void disconnect();
    void discardPending();
    void resetConverter();
    bool sendPending();
    bool writeAll (const void* data, int numBytes);
    void updateLoopback();
    bool sendLoopback();

    static constexpr int fifoCapacity = 1 << 17; // ~2,7 s a 48 kHz
    static constexpr int maxChunk = 2048;

    juce::AbstractFifo fifo { fifoCapacity };
    std::vector<float> fifoLeft, fifoRight;

    std::atomic<double> hostSampleRate { 48000.0 };
    std::atomic<bool> enabled { true };
    std::atomic<int> port { kDefaultPort };
    std::atomic<int> state { static_cast<int> (State::Connecting) };
    std::atomic<bool> captureAll { false };
    std::atomic<bool> usingLoopback { false }; // a thread de áudio para de alimentar a FIFO
    std::atomic<float> gain { 1.0f };
    juce::CriticalSection errorLock;
    juce::String captureError;

    // Usados só pela thread de envio.
    std::unique_ptr<juce::StreamingSocket> socket;
    int connectedPort = 0;
    double converterRate = 0.0;
    juce::WindowedSincInterpolator interpolators[2];
    std::vector<float> stage[2];
    int staged = 0;
    std::vector<float> resampled[2];
    std::vector<float> interleaved;
    ProcessLoopback loopback;
    bool loopbackFailed = false; // não tenta de novo até desligar e ligar a opção
    float loopbackGain = 1.0f;
    std::vector<float> captured;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterSender)
};

} // namespace p2p
