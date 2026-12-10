#include "MasterSender.h"

#include <algorithm>
#include <cstring>

namespace p2p
{

MasterSender::MasterSender()
    : juce::Thread ("P2P Call - envio da master")
{
    fifoLeft.resize (fifoCapacity);
    fifoRight.resize (fifoCapacity);

    for (int ch = 0; ch < 2; ++ch)
    {
        stage[ch].resize (maxChunk * 2);
        // A 44,1 kHz -> 48 kHz saem ~1,09 amostras por amostra de entrada; com folga.
        resampled[ch].resize (maxChunk * 4);
    }
    interleaved.resize (maxChunk * 8);

    startThread();
}

MasterSender::~MasterSender()
{
    stopThread (3000);
    disconnect();
}

void MasterSender::setHostSampleRate (double sampleRate) noexcept
{
    if (sampleRate > 0.0)
        hostSampleRate.store (sampleRate);
}

void MasterSender::setPort (int newPort) noexcept
{
    port.store (juce::jlimit (1, 65535, newPort));
    notify();
}

void MasterSender::push (const float* left, const float* right, int numSamples,
                         float startGain, float endGain) noexcept
{
    if (! enabled.load() || numSamples <= 0)
        return;

    // Se a FIFO estiver cheia (P2P Call travado ou ausente), o excesso é descartado.
    const auto scope = fifo.write (numSamples);
    const float step = (endGain - startGain) / static_cast<float> (numSamples);

    auto copyBlock = [&] (int dstStart, int count, int srcOffset)
    {
        for (int i = 0; i < count; ++i)
        {
            const float g = startGain + step * static_cast<float> (srcOffset + i);
            fifoLeft[(size_t) (dstStart + i)] = left[srcOffset + i] * g;
            fifoRight[(size_t) (dstStart + i)] = right[srcOffset + i] * g;
        }
    };

    if (scope.blockSize1 > 0) copyBlock (scope.startIndex1, scope.blockSize1, 0);
    if (scope.blockSize2 > 0) copyBlock (scope.startIndex2, scope.blockSize2, scope.blockSize1);
}

void MasterSender::run()
{
    while (! threadShouldExit())
    {
        if (! enabled.load())
        {
            disconnect();
            state.store (static_cast<int> (State::Disabled));
            discardPending();
            wait (100);
            continue;
        }

        if (socket == nullptr || connectedPort != port.load())
        {
            disconnect();
            state.store (static_cast<int> (State::Connecting));
            discardPending();

            if (! connect())
            {
                // Tenta de novo a cada segundo, sem deixar áudio velho acumular.
                for (int i = 0; i < 10 && ! threadShouldExit() && enabled.load(); ++i)
                {
                    wait (100);
                    discardPending();
                }
                continue;
            }

            // Começa "do agora": nada do que tocou antes da conexão é enviado.
            discardPending();
            resetConverter();
            state.store (static_cast<int> (State::Connected));
        }

        // Envia em pedaços de ~10 ms; se ainda não há o bastante, espera um pouco.
        const int minFrames = juce::jmax (64, (int) (hostSampleRate.load() / 100.0));
        if (fifo.getNumReady() < minFrames)
        {
            wait (3);
            continue;
        }

        if (! sendPending())
        {
            // O P2P Call fechou ou saiu: volta a procurar.
            disconnect();
            state.store (static_cast<int> (State::Connecting));
        }
    }
}

bool MasterSender::connect()
{
    const int target = port.load();
    auto s = std::make_unique<juce::StreamingSocket>();
    if (! s->connect ("127.0.0.1", target, 500))
        return false;

    socket = std::move (s);
    connectedPort = target;

    // Cabeçalho: "P2PV" | versão | taxa | canais (uint32 little-endian).
    char header[16];
    std::memcpy (header, "P2PV", 4);
    const uint32_t fields[3] = { (uint32_t) kProtocolVersion, (uint32_t) kWireSampleRate, 2u };
    for (int i = 0; i < 3; ++i)
    {
        const uint32_t le = juce::ByteOrder::swapIfBigEndian (fields[i]);
        std::memcpy (header + 4 + i * 4, &le, 4);
    }

    if (! writeAll (header, sizeof (header)))
    {
        disconnect();
        return false;
    }
    return true;
}

void MasterSender::disconnect()
{
    if (socket != nullptr)
    {
        socket->close();
        socket.reset();
    }
    connectedPort = 0;
}

void MasterSender::discardPending()
{
    const int ready = fifo.getNumReady();
    if (ready > 0)
    {
        // O ScopedRead libera as amostras ao sair do escopo.
        const auto scope = fifo.read (ready);
        juce::ignoreUnused (scope);
    }
}

void MasterSender::resetConverter()
{
    converterRate = hostSampleRate.load();
    for (auto& interp : interpolators)
        interp.reset();
    staged = 0;
}

bool MasterSender::sendPending()
{
    // A taxa do projeto mudou: recomeça a conversão.
    if (hostSampleRate.load() != converterRate)
        resetConverter();

    // 1) FIFO -> área de preparo (mantém o que sobrou da conversão anterior).
    const int space = (int) stage[0].size() - staged;
    const int toRead = juce::jmin (fifo.getNumReady(), maxChunk, space);
    {
        const auto scope = fifo.read (toRead);
        auto take = [&] (int srcStart, int count, int dstOffset)
        {
            std::copy_n (fifoLeft.data() + srcStart, count, stage[0].data() + staged + dstOffset);
            std::copy_n (fifoRight.data() + srcStart, count, stage[1].data() + staged + dstOffset);
        };
        if (scope.blockSize1 > 0) take (scope.startIndex1, scope.blockSize1, 0);
        if (scope.blockSize2 > 0) take (scope.startIndex2, scope.blockSize2, scope.blockSize1);
    }
    staged += toRead;

    // 2) Converte para 48 kHz.
    const float* outL = stage[0].data();
    const float* outR = stage[1].data();
    int numOut = 0;
    int consumed = 0;

    if (converterRate == (double) kWireSampleRate)
    {
        numOut = staged;
        consumed = staged;
    }
    else
    {
        const double ratio = converterRate / (double) kWireSampleRate;
        // Só pede as saídas que cabem nas entradas disponíveis (sem completar com zeros).
        numOut = juce::jmin ((int) ((staged - 1) / ratio), (int) resampled[0].size());
        if (numOut <= 0)
            return true;

        consumed = interpolators[0].process (ratio, stage[0].data(), resampled[0].data(), numOut, staged, 0);
        interpolators[1].process (ratio, stage[1].data(), resampled[1].data(), numOut, staged, 0);
        outL = resampled[0].data();
        outR = resampled[1].data();
    }

    // 3) Intercala E/D e envia.
    if ((int) interleaved.size() < numOut * 2)
        interleaved.resize ((size_t) numOut * 2);
    for (int i = 0; i < numOut; ++i)
    {
        interleaved[(size_t) (2 * i)] = outL[i];
        interleaved[(size_t) (2 * i + 1)] = outR[i];
    }

    // 4) Guarda as entradas que ainda não foram usadas.
    const int leftover = staged - consumed;
    if (leftover > 0)
        for (auto& s : stage)
            std::memmove (s.data(), s.data() + consumed, sizeof (float) * (size_t) leftover);
    staged = juce::jmax (0, leftover);

    static_assert (sizeof (float) == 4, "float32 esperado");
    // x86/x64 já é little-endian, que é o formato do protocolo.
    return writeAll (interleaved.data(), numOut * 2 * (int) sizeof (float));
}

bool MasterSender::writeAll (const void* data, int numBytes)
{
    auto* bytes = static_cast<const char*> (data);
    while (numBytes > 0)
    {
        if (socket == nullptr || threadShouldExit())
            return false;

        const int written = socket->write (bytes, numBytes);
        if (written < 0)
            return false;
        if (written == 0)
        {
            // Buffer do socket cheio: espera o P2P Call consumir.
            if (socket->waitUntilReady (false, 200) < 0)
                return false;
            continue;
        }
        bytes += written;
        numBytes -= written;
    }
    return true;
}

} // namespace p2p
