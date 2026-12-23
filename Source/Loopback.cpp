#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <mmreg.h>
#include <ks.h>
#include <ksmedia.h>
#include <wrl/client.h>
#include "Loopback.h"
#include <string>

namespace led
{
using Microsoft::WRL::ComPtr;

static std::wstring idOf (IMMDevice* d)
{
    LPWSTR s = nullptr;
    if (FAILED (d->GetId (&s)) || s == nullptr) return {};
    std::wstring out (s);
    CoTaskMemFree (s);
    return out;
}

void Loopback::run()
{
    const auto com = CoInitializeEx (nullptr, COINIT_MULTITHREADED);
    while (! threadShouldExit())
    {
        capture();                                         // returns when the output device changes or fails
        running = false;
        wait (500);
    }
    if (SUCCEEDED (com)) CoUninitialize();
}

void Loopback::capture()
{
    ComPtr<IMMDeviceEnumerator> list;
    ComPtr<IMMDevice> device;
    ComPtr<IAudioClient> client;
    ComPtr<IAudioCaptureClient> reader;
    if (FAILED (CoCreateInstance (__uuidof (MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS (&list)))
        || FAILED (list->GetDefaultAudioEndpoint (eRender, eConsole, &device))
        || FAILED (device->Activate (__uuidof (IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**> (client.GetAddressOf()))))
        return;

    WAVEFORMATEX* f = nullptr;
    if (FAILED (client->GetMixFormat (&f)) || f == nullptr) return;
    const int channels = f->nChannels, bits = f->wBitsPerSample;
    const double rate = f->nSamplesPerSec;
    const bool isFloat = f->wFormatTag == WAVE_FORMAT_IEEE_FLOAT
        || (f->wFormatTag == WAVE_FORMAT_EXTENSIBLE && reinterpret_cast<WAVEFORMATEXTENSIBLE*> (f)->SubFormat == KSDATAFORMAT_SUBTYPE_IEEE_FLOAT);
    const auto ok = client->Initialize (AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, 2000000, 0, f, nullptr);
    CoTaskMemFree (f);
    if (FAILED (ok) || channels < 1 || ! ((isFloat && bits == 32) || (! isFloat && bits == 16))) return;
    if (FAILED (client->GetService (IID_PPV_ARGS (&reader))) || FAILED (client->Start())) return;

    fifo.rate = rate;
    running = true;
    const auto id = idOf (device.Get());
    std::vector<float> l, r;
    auto lastCheck = GetTickCount64();

    while (! threadShouldExit())
    {
        wait (8);
        UINT32 packet = 0;
        auto hr = reader->GetNextPacketSize (&packet);
        while (SUCCEEDED (hr) && packet > 0)
        {
            BYTE* data = nullptr;
            UINT32 n = 0;
            DWORD flags = 0;
            if (FAILED (hr = reader->GetBuffer (&data, &n, &flags, nullptr, nullptr))) break;
            l.assign (n, 0);
            r.assign (n, 0);
            if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) == 0)
            {
                const int second = channels > 1 ? 1 : 0;
                for (UINT32 i = 0; i < n; ++i)
                {
                    const auto at = (size_t) i * (size_t) channels;
                    auto value = [&] (size_t k) { return isFloat ? reinterpret_cast<const float*> (data)[k]
                                                                 : (float) reinterpret_cast<const std::int16_t*> (data)[k] / 32768.0f; };
                    l[i] = value (at);
                    r[i] = value (at + (size_t) second);
                }
            }
            reader->ReleaseBuffer (n);
            fifo.push (l.data(), r.data(), (int) n);
            hr = reader->GetNextPacketSize (&packet);
        }
        if (FAILED (hr)) break;

        if (GetTickCount64() - lastCheck > 1000)           // follow the user when they switch output
        {
            lastCheck = GetTickCount64();
            ComPtr<IMMDevice> now;
            if (FAILED (list->GetDefaultAudioEndpoint (eRender, eConsole, &now)) || idOf (now.Get()) != id) break;
        }
    }
    client->Stop();
}
} // namespace led
