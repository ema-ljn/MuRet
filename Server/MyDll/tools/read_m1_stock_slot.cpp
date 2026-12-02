#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <tlhelp32.h>

namespace
{
const char OriginalPath[] = "C:\\MuRetM1Timing\\OriginalGameServer\\gameserver.exe";
const char CandidatePath[] = "C:\\MuRetM1Timing\\F1QualifiedGameServer\\gameserver.exe";
const DWORD GameServerImage = 0x00400000;
const DWORD NativeCursorLoad = 0x0045f145;
const DWORD NativeEmptyCheck = 0x0045f15f;
const DWORD NativeCursor = 0x04cee770;
const DWORD OriginalImage = 0x10000000;
const DWORD OriginalExtension = 0x1524f770;
const DWORD CandidateImage = 0x20000000;
const DWORD CandidateCellsRva = 0x049731b8;

enum
{
    FirstPlayer = 4800,
    EndPlayer = 5598,
    AllocatorEnd = 5600,
    SlotStride = 0xd0c,
    State = 4,
    Socket = 0x10,
    Account = 0x5f,
    Character = 0x6a,
    GuildNumber = 0x264,
    GuildNode = 0x268,
    IdentityBytes = 11,
    ExtensionStride = 0x58,
    ExtensionLevel = 0x2c,
    ExtensionLoaded = 0x34
};

class Handle
{
public:
    explicit Handle(HANDLE value) : m_value(value) {}
    ~Handle()
    {
        if (Valid())
            CloseHandle(m_value);
    }
    HANDLE Get() const
    {
        return m_value;
    }
    bool Valid() const
    {
        return m_value && m_value != INVALID_HANDLE_VALUE;
    }

private:
    Handle(const Handle&);
    Handle& operator=(const Handle&);
    HANDLE m_value;
};

bool Read(HANDLE process, DWORD address, void* data, unsigned size)
{
    SIZE_T bytes = 0;
    return ReadProcessMemory(process, reinterpret_cast<const void*>(address), data, size, &bytes) && bytes == size;
}

DWORD Dword(const unsigned char* bytes)
{
    DWORD result;
    memcpy(&result, bytes, sizeof(result));
    return result;
}

bool MatchesProcess(DWORD pid, bool original, DWORD& originalBase)
{
    const Handle modules(CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid));
    MODULEENTRY32 module;
    memset(&module, 0, sizeof(module));
    module.dwSize = sizeof(module);
    originalBase = GameServerImage;
    if (!modules.Valid() || !Module32First(modules.Get(), &module) ||
        reinterpret_cast<DWORD>(module.modBaseAddr) != GameServerImage ||
        _stricmp(module.szExePath, original ? OriginalPath : CandidatePath))
        return false;
    while (Module32Next(modules.Get(), &module))
        if (!_stricmp(module.szModule, "MyDll.dll"))
        {
            originalBase = reinterpret_cast<DWORD>(module.modBaseAddr);
            return true;
        }
    return original ? false : true;
}

bool ResolveStock(HANDLE process, DWORD& backing, DWORD& cursor)
{
    const unsigned char cursorLoad[] = {0xa1, 0x70, 0xe7, 0xce, 0x04};
    unsigned char found[sizeof(cursorLoad)];
    unsigned char empty[7];
    if (!Read(process, NativeCursorLoad, found, sizeof(found)) || memcmp(found, cursorLoad, sizeof(found)) ||
        !Read(process, NativeEmptyCheck, empty, sizeof(empty)) || empty[0] != 0x83 || empty[1] != 0xba || empty[6] ||
        !Read(process, NativeCursor, &cursor, sizeof(cursor)) || cursor < FirstPlayer || cursor >= AllocatorEnd)
        return false;
    const DWORD stateBacking = Dword(empty + 2);
    if (stateBacking < GameServerImage + State)
        return false;
    backing = stateBacking - State;
    return backing <= MAXDWORD - AllocatorEnd * SlotStride;
}

bool DisposeTag(const char* tag)
{
    return strlen(tag) == 6 && strspn(tag, "0123456789abcdef") == 6;
}

bool ParseNumber(const char* text, DWORD& out)
{
    char* end;
    if (!*text || strspn(text, "0123456789") != strlen(text))
        return false;
    out = strtoul(text, &end, 10);
    return *end == 0 && out != MAXDWORD;
}

struct Request
{
    DWORD pid;
    DWORD slot;
    const char* mode;
    bool original;
    char account[IdentityBytes];
    char character[IdentityBytes];
};

bool ParseRequest(int argc, char** argv, Request& request)
{
    if (argc != 6 || !ParseNumber(argv[1], request.pid) || !request.pid ||
        (strcmp(argv[2], "original") && strcmp(argv[2], "candidate")) || !DisposeTag(argv[3]) ||
        !ParseNumber(argv[5], request.slot) ||
        (request.slot && (request.slot < FirstPlayer || request.slot >= EndPlayer)))
        return false;
    request.original = !strcmp(argv[2], "original");
    request.mode = argv[4];
    if (!strcmp(request.mode, "cursor"))
        return true;
    if (!strcmp(request.mode, "empty"))
        return request.slot != 0;
    const bool second = !strcmp(request.mode, "b");
    if (!second && strcmp(request.mode, "a"))
        return false;
    sprintf(request.account, "%s%s", second ? "qml" : "qmh", argv[3]);
    sprintf(request.character, "%s%s", second ? "qsl" : "qsh", argv[3]);
    return true;
}

bool ReadMatchedSlot(HANDLE process, DWORD address, const Request& request, unsigned char* row, unsigned count)
{
    if (!Read(process, address, row, count))
        return false;
    if (!strcmp(request.mode, "empty"))
        return Dword(row + State) == 0 && Dword(row + Socket) == MAXDWORD;
    return Dword(row + State) == 3 && Dword(row + Socket) != MAXDWORD &&
           !memcmp(row + Account, request.account, IdentityBytes) &&
           !memcmp(row + Character, request.character, IdentityBytes);
}

bool PrintSlot(HANDLE process, DWORD backing, DWORD cursor, DWORD slot, const Request& request, FILETIME start,
               FILE* output, DWORD originalBase)
{
    const DWORD address = backing + slot * SlotStride;
    unsigned char row[GuildNode + sizeof(DWORD)], again[sizeof(row)];
    if (!ReadMatchedSlot(process, address, request, row, sizeof(row)))
        return false;
    unsigned char cell[ExtensionStride] = {0};
    const DWORD cellAddress =
        request.original ? originalBase - OriginalImage + OriginalExtension + (slot - FirstPlayer) * ExtensionStride
                         : originalBase - CandidateImage + CandidateCellsRva + (slot - FirstPlayer) * ExtensionStride;
    if (!Read(process, cellAddress, cell, sizeof(cell)))
        return false;
    if (!Read(process, address, again, sizeof(again)) || memcmp(row, again, sizeof(row)))
        return false;
    fprintf(output,
            "%lu %08lx%08lx %s cursor=%lu slot=%lu connected=%lu socket=%08lx guild=%lu guildAttached=%u "
            "extensionLoaded=%lu extensionLevel=%lu\n",
            request.pid, start.dwHighDateTime, start.dwLowDateTime, request.mode, cursor, slot, Dword(row + State),
            Dword(row + Socket), Dword(row + GuildNumber), Dword(row + GuildNode) ? 1U : 0U,
            Dword(cell + ExtensionLoaded), Dword(cell + ExtensionLevel));
    return true;
}

bool Snapshot(HANDLE process, const Request& request, FILETIME start, FILE* output, DWORD originalBase)
{
    DWORD backing, cursor;
    if (!ResolveStock(process, backing, cursor))
        return false;
    if (!strcmp(request.mode, "cursor"))
    {
        fprintf(output, "%lu %08lx%08lx cursor=%lu target=%lu\n", request.pid, start.dwHighDateTime,
                start.dwLowDateTime, cursor, request.slot);
        return true;
    }
    const DWORD first = request.slot ? request.slot : FirstPlayer;
    const DWORD end = request.slot ? first + 1 : EndPlayer;
    for (DWORD slot = first; slot < end; ++slot)
        if (PrintSlot(process, backing, cursor, slot, request, start, output, originalBase))
            return true;
    return false;
}
} // namespace

int main(int argc, char** argv)
{
    Request request = {0};
    DWORD originalBase = 0;
    if (!ParseRequest(argc, argv, request) || !MatchesProcess(request.pid, request.original, originalBase))
        return 2;
    const Handle process(OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, request.pid));
    FILETIME started, exited, kernel, user;
    if (!process.Valid() || !GetProcessTimes(process.Get(), &started, &exited, &kernel, &user))
        return 3;
    char path[MAX_PATH];
    sprintf(path, "C:\\MuRetM1Timing\\stock-slot-%lu-%08lx%08lx-%s-%lu.log", request.pid, started.dwHighDateTime,
            started.dwLowDateTime, request.mode, request.slot);
    FILE* file = fopen(path, "wb");
    if (!file)
        return 4;
    const bool found = Snapshot(process.Get(), request, started, file, originalBase);
    fclose(file);
    return found ? 0 : 5;
}
