// Sem JUCE aqui: o loopback por processo exige NTDDI_VERSION >= NTDDI_WIN10_FE nos
// cabeçalhos do Windows, e o JUCE define uma versão menor.
#ifndef NOMINMAX
 #define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
 #define WIN32_LEAN_AND_MEAN
#endif
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#undef NTDDI_VERSION
#define NTDDI_VERSION 0x0A00000B // NTDDI_WIN10_FE

#include "ProcessLoopback.h"

#include <windows.h>
#include <audioclient.h>
#include <audioclientactivationparams.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>
#include <wrl/implements.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

#pragma comment(lib, "mmdevapi.lib")
#pragma comment(lib, "ole32.lib")

using Microsoft::WRL::ComPtr;

namespace p2p
{
namespace
{
// Recebe o resultado da ativação assíncrona. Precisa ser "agile" (FtmBase): o Windows
// chama de outra thread.
class ActivationHandler final
    : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
                                          Microsoft::WRL::FtmBase,
                                          IActivateAudioInterfaceCompletionHandler>
{
public:
    ActivationHandler() { done = CreateEventW (nullptr, TRUE, FALSE, nullptr); }
    ~ActivationHandler() override { CloseHandle (done); }

    STDMETHOD (ActivateCompleted) (IActivateAudioInterfaceAsyncOperation* operation) override
    {
        HRESULT hrActivate = E_FAIL;
        ComPtr<IUnknown> unknown;
        result = operation->GetActivateResult (&hrActivate, &unknown);
        if (SUCCEEDED (result))
            result = hrActivate;
        if (SUCCEEDED (result))
            result = unknown.As (&client);
        SetEvent (done);
        return S_OK;
    }

    HANDLE done = nullptr;
    HRESULT result = E_FAIL;
    ComPtr<IAudioClient> client;
};

std::string describe (const char* what, HRESULT hr)
{
    char text[128];
    std::snprintf (text, sizeof (text), "%s (0x%08lX)", what, (unsigned long) hr);
    return text;
}
} // namespace

struct ProcessLoopback::Impl
{
    bool comInitialised = false;
    HANDLE event = nullptr;
    ComPtr<IAudioClient> client;
    ComPtr<IAudioCaptureClient> capture;
};

ProcessLoopback::ProcessLoopback() : impl (std::make_unique<Impl>()) {}

ProcessLoopback::~ProcessLoopback()
{
    stop();
}

void ProcessLoopback::shutdown()
{
    stop();
    if (impl->comInitialised)
    {
        CoUninitialize();
        impl->comInitialised = false;
    }
}

bool ProcessLoopback::isRunning() const noexcept
{
    return impl->capture != nullptr;
}

bool ProcessLoopback::start (std::string& error)
{
    stop();

    if (! impl->comInitialised)
    {
        const HRESULT hr = CoInitializeEx (nullptr, COINIT_MULTITHREADED);
        if (FAILED (hr) && hr != RPC_E_CHANGED_MODE)
        {
            error = describe ("Falha ao iniciar o COM", hr);
            return false;
        }
        impl->comInitialised = SUCCEEDED (hr);
    }

    // Inclui o processo do REAPER (este processo) e os filhos dele.
    AUDIOCLIENT_ACTIVATION_PARAMS params {};
    params.ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
    params.ProcessLoopbackParams.TargetProcessId = GetCurrentProcessId();
    params.ProcessLoopbackParams.ProcessLoopbackMode = PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;

    PROPVARIANT activation {};
    activation.vt = VT_BLOB;
    activation.blob.cbSize = sizeof (params);
    activation.blob.pBlobData = reinterpret_cast<BYTE*> (&params);

    auto handler = Microsoft::WRL::Make<ActivationHandler>();
    ComPtr<IActivateAudioInterfaceAsyncOperation> operation;
    HRESULT hr = ActivateAudioInterfaceAsync (VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK, __uuidof (IAudioClient),
                                              &activation, handler.Get(), &operation);
    if (FAILED (hr))
    {
        error = describe ("O Windows não oferece captura por processo (requer Windows 10 2004+)", hr);
        return false;
    }
    if (WaitForSingleObject (handler->done, 5000) != WAIT_OBJECT_0 || FAILED (handler->result))
    {
        error = describe ("Não foi possível ativar a captura do REAPER", handler->result);
        return false;
    }

    // O loopback por processo não tem formato próprio: pedimos 48 kHz, float32, estéreo
    // (o formato do mixer do Windows) e ele converte o que precisar.
    WAVEFORMATEX format {};
    format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    format.nChannels = 2;
    format.nSamplesPerSec = sampleRate;
    format.wBitsPerSample = 32;
    format.nBlockAlign = 8;
    format.nAvgBytesPerSec = sampleRate * 8;

    auto client = handler->client;
    hr = client->Initialize (AUDCLNT_SHAREMODE_SHARED,
                             AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK
                                 | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM,
                             200 * 10000, // 200 ms em unidades de 100 ns
                             0, &format, nullptr);
    if (FAILED (hr))
    {
        error = describe ("Formato de captura recusado", hr);
        return false;
    }

    if (impl->event == nullptr)
        impl->event = CreateEventW (nullptr, FALSE, FALSE, nullptr);
    ComPtr<IAudioCaptureClient> capture;
    if (FAILED (hr = client->SetEventHandle (impl->event))
        || FAILED (hr = client->GetService (IID_PPV_ARGS (&capture)))
        || FAILED (hr = client->Start()))
    {
        error = describe ("Não foi possível iniciar a captura do REAPER", hr);
        return false;
    }

    impl->client = client;
    impl->capture = capture;
    return true;
}

void ProcessLoopback::stop()
{
    if (impl->client != nullptr)
        impl->client->Stop();
    impl->capture.Reset();
    impl->client.Reset();
    if (impl->event != nullptr)
    {
        CloseHandle (impl->event);
        impl->event = nullptr;
    }
}

bool ProcessLoopback::read (std::vector<float>& out, int timeoutMs)
{
    if (impl->capture == nullptr)
        return false;

    // Sem nada tocando o Windows pode não mandar pacotes: o timeout só devolve sem áudio.
    WaitForSingleObject (impl->event, (DWORD) timeoutMs);

    for (;;)
    {
        UINT32 packetFrames = 0;
        HRESULT hr = impl->capture->GetNextPacketSize (&packetFrames);
        if (FAILED (hr))
            return false;
        if (packetFrames == 0)
            return true;

        BYTE* data = nullptr;
        UINT32 frames = 0;
        DWORD flags = 0;
        hr = impl->capture->GetBuffer (&data, &frames, &flags, nullptr, nullptr);
        if (FAILED (hr))
            return false;

        const size_t start = out.size();
        out.resize (start + (size_t) frames * 2);
        float* dst = out.data() + start;

        if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0 || data == nullptr)
        {
            std::memset (dst, 0, sizeof (float) * (size_t) frames * 2);
        }
        else
        {
            std::memcpy (dst, data, sizeof (float) * (size_t) frames * 2);
        }

        impl->capture->ReleaseBuffer (frames);
    }
}

} // namespace p2p
