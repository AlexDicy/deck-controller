// Per-application volume for the deck.
//
// Windows exposes this only through WASAPI, which is COM, and every call is an indirect call through
// a vtable slot. A language that cannot call a function pointer read from memory cannot make those
// calls, so this is the one place the project needs a native helper.
//
// Two things cover what the deck needs: list the sessions, so a mapping can be written against the
// names applications really use, and set the level for every session whose executable matches.
//
// Built statically into controller.exe, so there is no extra file to deploy.

#include <windows.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

// The GUIDs the audio interfaces need, written out rather than relying on the SDK's DEFINE_GUID
// declarations, which left them undefined at link time. Windows publishes these values.
static const GUID kDeviceEnumerator =
    {0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}};
static const GUID kDeviceEnumeratorIid =
    {0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}};
static const GUID kSessionManager2 =
    {0x77AA99A0, 0x1BD6, 0x484F, {0x8B, 0xC7, 0x2C, 0x65, 0x4C, 0x9A, 0x9B, 0x6F}};
static const GUID kSessionControl2 =
    {0xBFB7FF88, 0x7239, 0x4FC9, {0x8F, 0xA2, 0x07, 0xC9, 0x50, 0xBE, 0x9C, 0x6D}};
static const GUID kSimpleAudioVolume =
    {0x87CE5498, 0x68D6, 0x44E5, {0x92, 0x15, 0x6D, 0xA4, 0x7E, 0xF8, 0x83, 0xD8}};

static int g_initialised = 0;

static HRESULT ensure_com(void) {
    if (g_initialised) {
        return S_OK;
    }
    HRESULT hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (hr == RPC_E_CHANGED_MODE) {
        hr = S_OK;                    // already initialised on this thread, which is fine
    }
    if (FAILED(hr)) {
        return hr;
    }
    g_initialised = 1;
    return S_OK;
}

// The executable's base name for `pid`, or an empty string when it cannot be read.
static void base_name(DWORD pid, char* out, int capacity) {
    out[0] = 0;
    if (pid == 0) {
        return;
    }
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) {
        return;
    }
    DWORD size = (DWORD)capacity;
    if (!QueryFullProcessImageNameA(process, 0, out, &size)) {
        out[0] = 0;
    }
    CloseHandle(process);
    if (!out[0]) {
        return;
    }
    char* separator = strrchr(out, '\\');
    if (!separator) {
        separator = strrchr(out, '/');
    }
    if (separator) {
        memmove(out, separator + 1, strlen(separator + 1) + 1);
    }
}

// The session enumerator of the default render device.
static HRESULT open_sessions(IAudioSessionEnumerator** out) {
    *out = NULL;
    HRESULT hr = ensure_com();
    if (FAILED(hr)) {
        return hr;
    }
    IMMDeviceEnumerator* devices = NULL;
    hr = CoCreateInstance(&kDeviceEnumerator, NULL, CLSCTX_ALL,
        &kDeviceEnumeratorIid, (void**)&devices);
    if (FAILED(hr)) {
        return hr;
    }
    IMMDevice* endpoint = NULL;
    hr = devices->lpVtbl->GetDefaultAudioEndpoint(devices, eRender, eConsole, &endpoint);
    devices->lpVtbl->Release(devices);
    if (FAILED(hr)) {
        return hr;
    }
    IAudioSessionManager2* manager = NULL;
    hr = endpoint->lpVtbl->Activate(endpoint, &kSessionManager2, CLSCTX_ALL, NULL,
        (void**)&manager);
    endpoint->lpVtbl->Release(endpoint);
    if (FAILED(hr)) {
        return hr;
    }
    hr = manager->lpVtbl->GetSessionEnumerator(manager, out);
    manager->lpVtbl->Release(manager);
    return hr;
}

// Whether `name` matches `wanted`, ignoring ASCII case.
static int same_name(const char* name, const char* wanted) {
    if (!name[0] || !wanted[0]) {
        return 0;
    }
    while (*name && *wanted) {
        char a = *name;
        char b = *wanted;
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
        if (a != b) {
            return 0;
        }
        name++;
        wanted++;
    }
    return *name == 0 && *wanted == 0;
}

// One session's name, level and mute state, or 0 when it cannot be read.
static int describe(IAudioSessionControl2* control, char* name, int capacity, float* level,
                    int* muted) {
    DWORD pid = 0;
    if (control->lpVtbl->GetProcessId(control, &pid) != S_OK) {
        return 0;
    }
    base_name(pid, name, capacity);
    if (!name[0]) {
        return 0;
    }
    ISimpleAudioVolume* volume = NULL;
    if (control->lpVtbl->QueryInterface(control, &kSimpleAudioVolume, (void**)&volume) != S_OK) {
        return 0;
    }
    BOOL silent = FALSE;
    if (volume->lpVtbl->GetMasterVolume(volume, level) != S_OK) {
        *level = -1.0f;
    }
    if (volume->lpVtbl->GetMute(volume, &silent) != S_OK) {
        silent = FALSE;
    }
    *muted = silent ? 1 : 0;
    volume->lpVtbl->Release(volume);
    return 1;
}

// One line per session: name, process id, level as a percentage, and 1 when muted. Returns the bytes
// written, or -1 when the sessions cannot be read at all.
__declspec(dllexport) int mix_list(char* out, int capacity) {
    if (!out || capacity <= 1) {
        return -1;
    }
    out[0] = 0;
    IAudioSessionEnumerator* sessions = NULL;
    if (FAILED(open_sessions(&sessions)) || !sessions) {
        return -1;
    }
    int count = 0;
    if (sessions->lpVtbl->GetCount(sessions, &count) != S_OK) {
        sessions->lpVtbl->Release(sessions);
        return -1;
    }
    int written = 0;
    for (int i = 0; i < count; i++) {
        IAudioSessionControl* control = NULL;
        if (sessions->lpVtbl->GetSession(sessions, i, &control) != S_OK || !control) {
            continue;
        }
        IAudioSessionControl2* control2 = NULL;
        if (control->lpVtbl->QueryInterface(control, &kSessionControl2,
                (void**)&control2) == S_OK && control2) {
            char name[260];
            float level = -1.0f;
            int muted = 0;
            if (describe(control2, name, (int)sizeof(name), &level, &muted)) {
                DWORD pid = 0;
                control2->lpVtbl->GetProcessId(control2, &pid);
                int percent = level < 0.0f ? -1 : (int)(level * 100.0f + 0.5f);
                char line[340];
                int length = sprintf_s(line, sizeof(line), "%s\t%lu\t%d\t%d\n", name,
                    (unsigned long)pid, percent, muted);
                if (length > 0 && written + length < capacity) {
                    memcpy(out + written, line, (size_t)length);
                    written += length;
                }
            }
            control2->lpVtbl->Release(control2);
        }
        control->lpVtbl->Release(control);
    }
    out[written] = 0;
    sessions->lpVtbl->Release(sessions);
    return written;
}

// Sets the level, as a percentage, on every session whose executable matches `wanted`. Returns how
// many sessions changed, or -1 when the sessions cannot be read at all.
__declspec(dllexport) int mix_set_volume(const char* wanted, int percent) {
    if (!wanted || !wanted[0]) {
        return -1;
    }
    if (percent < 0) {
        percent = 0;
    }
    if (percent > 100) {
        percent = 100;
    }
    IAudioSessionEnumerator* sessions = NULL;
    if (FAILED(open_sessions(&sessions)) || !sessions) {
        return -1;
    }
    int count = 0;
    if (sessions->lpVtbl->GetCount(sessions, &count) != S_OK) {
        sessions->lpVtbl->Release(sessions);
        return -1;
    }
    int changed = 0;
    for (int i = 0; i < count; i++) {
        IAudioSessionControl* control = NULL;
        if (sessions->lpVtbl->GetSession(sessions, i, &control) != S_OK || !control) {
            continue;
        }
        IAudioSessionControl2* control2 = NULL;
        if (control->lpVtbl->QueryInterface(control, &kSessionControl2,
                (void**)&control2) == S_OK && control2) {
            char name[260];
            float level = -1.0f;
            int muted = 0;
            if (describe(control2, name, (int)sizeof(name), &level, &muted)
                    && same_name(name, wanted)) {
                ISimpleAudioVolume* volume = NULL;
                if (control2->lpVtbl->QueryInterface(control2, &kSimpleAudioVolume,
                        (void**)&volume) == S_OK && volume) {
                    if (volume->lpVtbl->SetMasterVolume(volume, (float)percent / 100.0f, NULL)
                            == S_OK) {
                        changed++;
                    }
                    volume->lpVtbl->Release(volume);
                }
            }
            control2->lpVtbl->Release(control2);
        }
        control->lpVtbl->Release(control);
    }
    sessions->lpVtbl->Release(sessions);
    return changed;
}

// Mutes or unmutes every session whose executable matches `wanted`.
__declspec(dllexport) int mix_set_mute(const char* wanted, int mute) {
    if (!wanted || !wanted[0]) {
        return -1;
    }
    IAudioSessionEnumerator* sessions = NULL;
    if (FAILED(open_sessions(&sessions)) || !sessions) {
        return -1;
    }
    int count = 0;
    if (sessions->lpVtbl->GetCount(sessions, &count) != S_OK) {
        sessions->lpVtbl->Release(sessions);
        return -1;
    }
    int changed = 0;
    for (int i = 0; i < count; i++) {
        IAudioSessionControl* control = NULL;
        if (sessions->lpVtbl->GetSession(sessions, i, &control) != S_OK || !control) {
            continue;
        }
        IAudioSessionControl2* control2 = NULL;
        if (control->lpVtbl->QueryInterface(control, &kSessionControl2,
                (void**)&control2) == S_OK && control2) {
            char name[260];
            float level = -1.0f;
            int muted = 0;
            if (describe(control2, name, (int)sizeof(name), &level, &muted)
                    && same_name(name, wanted)) {
                ISimpleAudioVolume* volume = NULL;
                if (control2->lpVtbl->QueryInterface(control2, &kSimpleAudioVolume,
                        (void**)&volume) == S_OK && volume) {
                    if (volume->lpVtbl->SetMute(volume, mute ? TRUE : FALSE, NULL) == S_OK) {
                        changed++;
                    }
                    volume->lpVtbl->Release(volume);
                }
            }
            control2->lpVtbl->Release(control2);
        }
        control->lpVtbl->Release(control);
    }
    sessions->lpVtbl->Release(sessions);
    return changed;
}
