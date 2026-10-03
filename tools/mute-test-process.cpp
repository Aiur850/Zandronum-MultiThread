// Mute only a specified process's Windows audio session, without changing game audio.
#include <windows.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <wrl/client.h>
#include <cstdio>
#include <cstdlib>
#pragma comment(lib, "ole32.lib")
using Microsoft::WRL::ComPtr;
int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    const DWORD pid = strtoul(argv[1], nullptr, 10);
    if (!pid || FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 2;
    ComPtr<IMMDeviceEnumerator> devices;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
        IID_PPV_ARGS(&devices)))) return 2;
    ComPtr<IMMDeviceCollection> endpoints;
    if (FAILED(devices->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &endpoints))) return 2;
    UINT count = 0;
    endpoints->GetCount(&count);
    unsigned muted = 0;
    for (UINT e = 0; e < count; ++e)
    {
        ComPtr<IMMDevice> endpoint;
        ComPtr<IAudioSessionManager2> manager;
        ComPtr<IAudioSessionEnumerator> sessions;
        if (FAILED(endpoints->Item(e, &endpoint)) ||
            FAILED(endpoint->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL,
                nullptr, reinterpret_cast<void **>(manager.GetAddressOf()))) ||
            FAILED(manager->GetSessionEnumerator(&sessions))) continue;
        int size = 0;
        sessions->GetCount(&size);
        for (int i = 0; i < size; ++i)
        {
            ComPtr<IAudioSessionControl> session;
            ComPtr<IAudioSessionControl2> control;
            ComPtr<ISimpleAudioVolume> volume;
            DWORD owner = 0;
            if (SUCCEEDED(sessions->GetSession(i, &session)) &&
                SUCCEEDED(session.As(&control)) && SUCCEEDED(control->GetProcessId(&owner)) &&
                owner == pid && SUCCEEDED(session.As(&volume)) &&
                SUCCEEDED(volume->SetMute(TRUE, nullptr))) ++muted;
        }
    }
    printf("muted_audio_sessions=%u pid=%lu\n", muted, pid);
    return muted ? 0 : 1;
}
