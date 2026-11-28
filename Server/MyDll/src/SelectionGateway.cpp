#include "SelectionGateway.h"
#include "ExecutableDirectory.h"
#include "HostBoot.h"
#include "Observer.h"
#include "Protocol/Selection.h"
#include "Protocol/Wire.h"
#include "Protocol/WorldEntry.h"
#include "WindowObservation.h"

#ifdef MYDLL_M1_F1_QUALIFICATION
#include "M1Qualification.h"
#endif

#include <excpt.h>
#include <string.h>

namespace MyDll
{
namespace Boot
{
namespace
{
using namespace Protocol;
const int FirstPlayer = 0x12c0;
const int EndPlayer = 0x15de;
const unsigned ObjectStride = 0xd0c;
const unsigned ObjectIndex = 0;
const unsigned ObjectConnected = 4;
const unsigned ObjectSocket = 0x10;
const DWORD OnSelector = 2;
const DWORD NoSocket = MAXDWORD;
const DWORD ReceiveClosed = 0x80004005UL;
const DWORD SendConsumed = 1;
const unsigned ShortSubcodeOffset = 3;
const char IniName[] = "mx_config.ini";
const unsigned DefaultMgLevel = 220;
const unsigned DefaultDlLevel = 300;

struct CreateSlot
{
    CreateRequest request;
    DWORD socket;
};

struct ListContext
{
    const unsigned char* source;
    int slot;
};

SelectionHost s_stockHost;
CreateSlot s_creates[EndPlayer - FirstPlayer];
CRITICAL_SECTION s_createLock;
DWORD s_listTls = TLS_OUT_OF_INDEXES;
unsigned s_mgLevel;
unsigned s_dlLevel;

class CreateLock
{
public:
    CreateLock()
    {
        EnterCriticalSection(&s_createLock);
    }
    ~CreateLock()
    {
        LeaveCriticalSection(&s_createLock);
    }

private:
    CreateLock(const CreateLock&);
    CreateLock& operator=(const CreateLock&);
};

bool IsPlayer(int index)
{
    return index >= FirstPlayer && index < EndPlayer;
}

DWORD ObjectField(const unsigned char* object, unsigned offset)
{
    DWORD value;
    memcpy(&value, object + offset, sizeof(value));
    return value;
}

DWORD SelectorSocket(int index)
{
    const unsigned char* object = s_stockHost.objects + static_cast<unsigned>(index) * ObjectStride;
    if (ObjectField(object, ObjectIndex) != static_cast<DWORD>(index) ||
        ObjectField(object, ObjectConnected) != OnSelector)
        return NoSocket;
    return ObjectField(object, ObjectSocket);
}

bool SaveCreate(int index, const unsigned char* packet)
{
    CreateLock lock;
    const DWORD socket = SelectorSocket(index);
    if (socket == NoSocket)
        return false;
    CreateSlot& slot = s_creates[index - FirstPlayer];
    if (slot.socket != socket)
        memset(&slot, 0, sizeof(slot));
    if (!BeginCreate(slot.request, packet))
        return false;
    slot.socket = socket;
    return true;
}

bool TakeCreate(int index, const unsigned char* packet, unsigned char (&out)[ClientCreateBytes])
{
    CreateLock lock;
    const DWORD socket = SelectorSocket(index);
    CreateSlot& slot = s_creates[index - FirstPlayer];
    if (socket == NoSocket || slot.socket != socket)
        return false;
    return ExpandCreate(slot.request, packet, out);
}

bool MayReceive(Route route, int index, const unsigned char* packet)
{
    switch (route)
    {
    case Stock:
        return true;
    case RequestList:
        return SelectorSocket(index) != NoSocket;
    case RequestCreate:
        return SaveCreate(index, packet);
    default:
        return false;
    }
}

void SampleWindowForRequest(unsigned head, const unsigned char* packet, DWORD length, Route route, bool delegate)
{
    if (!packet || length <= ShortSubcodeOffset || packet[0] != ShortFrame)
        return;
    if (delegate && route == RequestList)
        ObserveWindowProcedure(WindowAtRoster);
    else if (delegate && head == Account && packet[ShortSubcodeOffset] == Login)
        ObserveWindowProcedure(WindowAtLogin);
    else if (delegate && head == Account && packet[ShortSubcodeOffset] == Close)
        ObserveWindowProcedure(WindowAtClose);
    else if (!delegate && head == Character && length == SelectCharacterBytes && packet[1] == length &&
             packet[2] == Character && packet[ShortSubcodeOffset] == MapJoin)
        ObserveWindowProcedure(WindowAtSelect);
}

DWORD __cdecl ReceiveSelection(DWORD proto, DWORD packet, DWORD length, int index, DWORD encrypted, DWORD serial)
{
    const unsigned char* bytes = reinterpret_cast<const unsigned char*>(packet);
    const bool isPlayer = IsPlayer(index);
    const Route route = isPlayer ? ReceiveRoute(proto, bytes, length, encrypted) : Closed;
    const unsigned char head = static_cast<unsigned char>(proto);
    bool delegate = isPlayer && MayReceive(route, index, bytes);
#ifdef MYDLL_M1_F1_QUALIFICATION
    if (isPlayer && !delegate)
        delegate = BeginM1QualificationSelection(head, bytes, length, index, encrypted);
#ifdef MYDLL_M2_WALK_QUALIFICATION
    if (isPlayer && !delegate)
        delegate = AdmitM2FixtureWalk(head, bytes, length, index, encrypted);
#endif
#ifdef MYDLL_M3_SHOP_QUALIFICATION
    if (isPlayer && !delegate)
        delegate = AdmitM3FixtureShop(head, bytes, length, index, encrypted);
#endif
#endif
    if (isPlayer)
        SampleWindowForRequest(head, bytes, length, route, delegate);
    RecordObservation(true, packet, length, delegate ? Delegated : BlockedByProfile);
    if (!delegate)
        return ReceiveClosed;
#ifdef MYDLL_M1_F1_QUALIFICATION
    if (head == Account && length > ShortSubcodeOffset && bytes[ShortSubcodeOffset] == Close)
        RevokeM1Qualification(index);
#endif
    s_stockHost.receive(head, packet, length, index, encrypted, serial);
    return 0;
}

ListContext* CurrentList()
{
    const DWORD lastError = GetLastError();
    ListContext* const context = static_cast<ListContext*>(TlsGetValue(s_listTls));
    SetLastError(lastError);
    return context;
}

unsigned MakeList(int index, const unsigned char* packet, unsigned char (&out)[ShortFrameLimit])
{
    const ListContext* context = CurrentList();
    if (!context || context->slot != index || SelectorSocket(index) == NoSocket)
        return 0;
    return ExpandList(packet, context->source, s_mgLevel, s_dlLevel, out);
}

DWORD Deliver(int index, char* packet, DWORD length)
{
    RecordObservation(false, reinterpret_cast<DWORD>(packet), length, Delegated);
    return s_stockHost.send(index, packet, length);
}

DWORD __cdecl SendSelection(int index, char* packet, DWORD length)
{
    const unsigned char* bytes = reinterpret_cast<const unsigned char*>(packet);
    const Route route = IsPlayer(index) ? SendRoute(bytes, length) : Closed;
    if (route == ResetAndSend)
    {
#ifdef MYDLL_M1_F1_QUALIFICATION
        NoteM1QualificationGreeting(index);
#endif
        CreateLock lock;
        CreateSlot& slot = s_creates[index - FirstPlayer];
        memset(&slot, 0, sizeof(slot));
    }
    if (route == Stock || route == ResetAndSend)
        return Deliver(index, packet, length);
    if (route == SendCreate)
    {
        unsigned char reply[ClientCreateBytes];
        if (TakeCreate(index, bytes, reply))
            return Deliver(index, reinterpret_cast<char*>(reply), sizeof(reply));
    }
    if (route == SendList || route == SendNotice)
    {
        unsigned char out[ShortFrameLimit];
        const unsigned size = route == SendList ? MakeList(index, bytes, out) : ExpandNotice(bytes, length, out);
        if (size)
            return Deliver(index, reinterpret_cast<char*>(out), size);
    }
#ifdef MYDLL_M1_F1_QUALIFICATION
    if (IsPlayer(index))
    {
#ifdef MYDLL_M1_GUILD_QUALIFICATION
        GuildEntryFrames guild;
        if (FormatM1QualificationGuildSend(index, bytes, length, guild))
        {
            Deliver(index, reinterpret_cast<char*>(guild.member), sizeof(guild.member));
            return Deliver(index, reinterpret_cast<char*>(guild.identity), sizeof(guild.identity));
        }
#endif
        unsigned char qualified[MaxClientInventoryBytes];
        const unsigned size = FormatM1QualificationSend(index, bytes, length, qualified);
        if (size)
            return Deliver(index, reinterpret_cast<char*>(qualified), size);
    }
#endif
    RecordObservation(false, reinterpret_cast<DWORD>(packet), length, BlockedByProfile);
    return SendConsumed;
}

int ReadFault(DWORD code)
{
    return code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_IN_PAGE_ERROR || code == EXCEPTION_GUARD_PAGE
               ? EXCEPTION_EXECUTE_HANDLER
               : EXCEPTION_CONTINUE_SEARCH;
}

bool CopyIncomingList(DWORD address, unsigned char (&copy)[MaxDbListBytes])
{
    if (!address || address > MAXDWORD - (MaxDbListBytes - 1))
        return false;
    __try
    {
        const unsigned char* source = reinterpret_cast<const unsigned char*>(address);
        memcpy(copy, source, DbListHeaderBytes);
        const unsigned size = DbListSize(copy);
        if (!size)
            return false;
        memcpy(copy + DbListHeaderBytes, source + DbListHeaderBytes, size - DbListHeaderBytes);
    }
    __except (ReadFault(GetExceptionCode()))
    {
        return false;
    }
    return true;
}

void __stdcall ReceiveList(DWORD address)
{
    unsigned char source[MaxDbListBytes];
    if (!CopyIncomingList(address, source))
        return;
    const int slot = static_cast<int>(DbListSlot(source));
    if (!IsPlayer(slot) || SelectorSocket(slot) == NoSocket)
        return;
    unsigned char compact[MaxStockDbListBytes];
    CompactDbList(source, compact);
    ListContext context = {source, slot};
    ListContext* const prior = CurrentList();
    if (!TlsSetValue(s_listTls, &context))
        return;
    __try
    {
        s_stockHost.list(compact);
    }
    __finally
    {
        if (!TlsSetValue(s_listTls, prior))
            ExitProcess(2);
    }
#ifdef MYDLL_M1_F1_QUALIFICATION
    ArmM1Qualification(source, slot);
#endif
}

} // namespace

bool BindSelection(BootSession& session, const SelectionHost& host, unsigned mgLevel, unsigned dlLevel)
{
    if (!host.receive || !host.send || !host.list || !host.objects || s_listTls != TLS_OUT_OF_INDEXES)
        return false;
    const DWORD tls = TlsAlloc();
    if (tls == TLS_OUT_OF_INDEXES)
        return false;
    if (!InitializeCriticalSectionAndSpinCount(&s_createLock, 0))
    {
        TlsFree(tls);
        return false;
    }
    s_listTls = tls;
    s_stockHost = host;
    s_mgLevel = mgLevel;
    s_dlLevel = dlLevel;
    session.receive = &ReceiveSelection;
    session.send = &SendSelection;
    session.characterList = &ReceiveList;
    session.wire = &XorWire;
    return true;
}

bool ConfigureSelection(BootSession& session)
{
    char path[MAX_PATH];
    DWORD directory;
    if (!ExecutableDirectory(path, directory) || sizeof(IniName) > sizeof(path) - directory)
        return false;
    memcpy(path + directory, IniName, sizeof(IniName));
    const unsigned mgLevel = static_cast<WORD>(GetPrivateProfileIntA("Common", "Lv01", DefaultMgLevel, path));
    const unsigned dlLevel = static_cast<WORD>(GetPrivateProfileIntA("Common", "Lv02", DefaultDlLevel, path));
    const SelectionHost stock = {reinterpret_cast<NativeReceive>(0x00414180), reinterpret_cast<SendHook>(0x00440240),
                                 reinterpret_cast<NativeList>(0x0040f6c0), GameServer102iObjects()};
    return BindSelection(session, stock, mgLevel, dlLevel);
}
} // namespace Boot
} // namespace MyDll
