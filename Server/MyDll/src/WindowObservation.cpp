#include "WindowObservation.h"

#include "ExecutableDirectory.h"
#include "RunIdentity.h"

#include <stdio.h>
#include <string.h>

namespace MyDll
{
namespace Boot
{
namespace
{
const DWORD MainWindowCell = 0x07300b60; // 0x0048fd48
const char IniName[] = "debug_mydll.ini";
const char* const CheckpointNames[WindowCheckpointCount] = {"window-terrain", "window-login", "window-roster",
                                                            "window-select", "window-close"};

LONG s_enabled;
LONG s_sampled[WindowCheckpointCount];

HWND ReadMainWindow()
{
    const void* const address = reinterpret_cast<const void*>(MainWindowCell);
    MEMORY_BASIC_INFORMATION region;
    if (!VirtualQuery(address, &region, sizeof(region)) || region.AllocationBase != GetModuleHandleA(NULL) ||
        region.State != MEM_COMMIT || region.Type != MEM_IMAGE || (region.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
        return NULL;
    HWND window = NULL;
    SIZE_T bytes = 0;
    if (!ReadProcessMemory(GetCurrentProcess(), address, &window, sizeof(window), &bytes) || bytes != sizeof(window))
        return NULL;
    return window;
}

bool WriteSample(WindowCheckpoint checkpoint, const WindowProcedureSample& sample)
{
    RunIdentity run;
    if (!ReadRunIdentity(run))
        return false;
    char path[64];
    FormatRunPath(path, CheckpointNames[checkpoint], "log", run);
    HANDLE file = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    char line[160];
    const int length = sprintf(line, "MYDLL_WNDPROC OWN_WINDOW=%u HWND=%08lx UNICODE=%u CLASS=%08lx WINDOW=%08lx\r\n",
                               sample.ownWindow ? 1U : 0U, reinterpret_cast<DWORD>(sample.window),
                               sample.unicode ? 1U : 0U, sample.classProcedure, sample.windowProcedure);
    DWORD written = 0;
    const DWORD size = static_cast<DWORD>(length);
    const bool complete = length > 0 && WriteFile(file, line, size, &written, NULL) && written == size;
    if (CloseHandle(file) && complete)
        return true;
    DeleteFileA(path);
    return false;
}
} // namespace

WindowProcedureSample ReadOwnWindowProcedure(HWND window)
{
    WindowProcedureSample sample = {false, false, window, 0, 0};
    DWORD pid = 0;
    if (!window || !GetWindowThreadProcessId(window, &pid) || pid != GetCurrentProcessId())
        return sample;
    sample.ownWindow = true;
    sample.unicode = IsWindowUnicode(window) != FALSE;
    sample.classProcedure = GetClassLongA(window, GCL_WNDPROC);
    sample.windowProcedure = static_cast<DWORD>(GetWindowLongA(window, GWL_WNDPROC));
    return sample;
}

WindowProcedureSample ReadGameServerWindowProcedure()
{
    return ReadOwnWindowProcedure(ReadMainWindow());
}

void ConfigureWindowObservation()
{
    char path[MAX_PATH];
    DWORD directory;
    if (!ExecutableDirectory(path, directory) || sizeof(IniName) > sizeof(path) - directory)
        return;
    memcpy(path + directory, IniName, sizeof(IniName));
    const char section[] = "Observer";
    const bool enabled = GetPrivateProfileIntA(section, "Enabled", 0, path) == 1 &&
                         GetPrivateProfileIntA(section, "WindowProcedure", 0, path) == 1;
    InterlockedExchange(&s_enabled, enabled ? 1 : 0);
}

void ObserveWindowProcedure(WindowCheckpoint checkpoint)
{
    if (checkpoint < 0 || checkpoint >= WindowCheckpointCount || InterlockedExchangeAdd(&s_enabled, 0) == 0)
        return;
    const DWORD lastError = GetLastError();
    if (InterlockedExchange(&s_sampled[checkpoint], 1) == 0 &&
        !WriteSample(checkpoint, ReadGameServerWindowProcedure()))
        OutputDebugStringA("MyDll could not record the window checkpoint.");
    SetLastError(lastError);
}
} // namespace Boot
} // namespace MyDll
