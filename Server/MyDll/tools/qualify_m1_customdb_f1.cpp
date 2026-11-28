#include "../src/CharacterSlotLifecycle.h"
#include "../src/CustomDbLoadDispatch.h"
#include "../src/CustomDbLoadReceiver.h"
#include "../src/Protocol/DataServerCharacter.h"

#include <stdio.h>
#include <string.h>
#include <winsock.h>

namespace
{
using namespace MyDll::Boot;
namespace DS = MyDll::Protocol::DataServer;
namespace DB = MyDll::Protocol::CustomDb;

// 06-selection-native-integration § Original DataServer reply captured during entry to Lorencia
const unsigned Slot = 4801;
const unsigned FixtureTagBytes = 6;
const unsigned ObjectStride = 0xd0c;
const unsigned ConnectedOffset = 0x04;
const unsigned SocketOffset = 0x10;
const unsigned NameOffset = 0x6a;
const unsigned MapOffset = 0xd9;
const unsigned CustomDbPort = 55079;
const DWORD IoTimeoutMs = 3000;
const unsigned ReadSliceBytes = 13;
const unsigned long ConnectionEpoch = 1;
const unsigned long PreviousGeneration = 1;
const unsigned long CurrentGeneration = 2;
const unsigned long FixtureSocket = 100;
const unsigned char Guard = 0xa5;

// 06-selection-native-integration § Isolated post-setup and CustomDB F1
const unsigned MarriageStateOffset = 0x04;
const unsigned PartnerOffset = 0x08;
const unsigned MarriageOffset = 0x14;
const unsigned PointsOffset = 0x1c;
const unsigned LevelOffset = 0x2c;
const unsigned ValidOffset = 0x34;
const unsigned MarriageSignBit = 0x80000000UL;

unsigned char s_objects[(Slot + 1) * ObjectStride];
unsigned char* const s_row = s_objects + Slot * ObjectStride;

struct FixtureCell
{
    unsigned char before;
    CharacterCell value;
    unsigned char after;
};

bool Check(bool condition, const char* step)
{
    if (!condition)
        printf("FAIL %s\n", step);
    return condition;
}

void StoreDword(unsigned char* bytes, unsigned offset, unsigned long value)
{
    for (unsigned i = 0; i < sizeof(value); ++i)
        bytes[offset + i] = static_cast<unsigned char>(value >> (8 * i));
}

bool IsFixtureTag(const char* tag)
{
    if (strlen(tag) != FixtureTagBytes)
        return false;
    for (unsigned i = 0; i < FixtureTagBytes; ++i)
        if (!strchr("0123456789abcdef", tag[i]))
            return false;
    return true;
}

bool ReadCapturedFixture(const char* path, const char* tag, char (&name)[DB::CharacterNameBytes + 1])
{
    FILE* file = fopen(path, "rb");
    if (!file)
        return false;
    unsigned char frame[DS::CharacterReplyBytes];
    const bool complete = fread(frame, 1, sizeof(frame), file) == sizeof(frame) && fgetc(file) == EOF && !ferror(file);
    fclose(file);
    DS::ExpectedCharacterReply expected = {Slot, "qmh", "qsh"};
    memcpy(expected.account + 3, tag, FixtureTagBytes);
    memcpy(expected.character + 3, tag, FixtureTagBytes);
    if (!complete || !DS::MatchesCharacterReply(frame, sizeof(frame), expected) || frame[DS::CharacterReplyMapOffset])
        return false;
    memcpy(name, expected.character, sizeof(expected.character));
    name[DB::CharacterNameBytes] = 0;
    return true;
}

int LoadFixtureRow(void* context, unsigned index)
{
    if (index != Slot)
        return 0;
    memcpy(s_row + NameOffset, context, DB::CharacterNameBytes + 1);
    s_row[MapOffset] = 0;
    StoreDword(s_row, ConnectedOffset, CharacterSlotPlaying);
    return 1;
}

int ReturnFixtureRow(void*, unsigned index)
{
    if (index != Slot)
        return 0;
    memset(s_row + NameOffset, 0, DB::CharacterNameBytes + 1);
    StoreDword(s_row, ConnectedOffset, CharacterSlotSelecting);
    return 1;
}

class CustomDbConnection
{
public:
    explicit CustomDbConnection(unsigned long generation);
    ~CustomDbConnection();
    bool Connect();
    bool Begin(CharacterLoadBinding& binding, const CharacterLoadTicket& ticket);
    bool ReadReply(const char* name, DB::LoadReply& parsed);
    CustomDbLoadDispatchResult Deliver(CharacterLoadBinding& binding);

private:
    CustomDbConnection(const CustomDbConnection&);
    CustomDbConnection& operator=(const CustomDbConnection&);
    static bool Submit(void* context, unsigned long generation, const CharacterLoadRequest& message);
    bool ReadChunk();

    CRITICAL_SECTION m_lock;
    SOCKET m_socket;
    CharacterLoadDelivery m_inbox[1];
    CustomDbLoadDispatch m_dispatch;
    CustomDbLoadReceiver m_receiver;
    bool m_submitted;
};

CustomDbConnection::CustomDbConnection(unsigned long generation)
    : m_socket(INVALID_SOCKET), m_dispatch(generation, m_inbox, 1, m_lock),
      m_receiver(generation, &CustomDbLoadDispatch::QueueReply, &m_dispatch), m_submitted(false)
{
    InitializeCriticalSection(&m_lock);
    memset(m_inbox, 0, sizeof(m_inbox));
}

CustomDbConnection::~CustomDbConnection()
{
    if (m_socket != INVALID_SOCKET)
        closesocket(m_socket);
    DeleteCriticalSection(&m_lock);
}

bool CustomDbConnection::Connect()
{
    m_socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (m_socket == INVALID_SOCKET)
        return false;
    const DWORD timeout = IoTimeoutMs;
    if (setsockopt(m_socket, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout)) ||
        setsockopt(m_socket, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout)))
        return false;
    sockaddr_in endpoint;
    memset(&endpoint, 0, sizeof(endpoint));
    endpoint.sin_family = AF_INET;
    endpoint.sin_port = htons(CustomDbPort);
    endpoint.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    return connect(m_socket, reinterpret_cast<const sockaddr*>(&endpoint), sizeof(endpoint)) == 0;
}

bool CustomDbConnection::Submit(void* context, unsigned long generation, const CharacterLoadRequest& message)
{
    CustomDbConnection& connection = *static_cast<CustomDbConnection*>(context);
    if (generation != connection.m_receiver.OriginGeneration() || connection.m_submitted)
        return false;
    connection.m_submitted = true;
    const char* bytes = reinterpret_cast<const char*>(message);
    const int length = sizeof(message);
    if (send(connection.m_socket, bytes, length, 0) != length)
        return false;
    printf("TX F1 bytes=%u generation=%lu\n", DB::LoadRequestBytes, generation);
    fflush(stdout);
    return true;
}

bool CustomDbConnection::Begin(CharacterLoadBinding& binding, const CharacterLoadTicket& ticket)
{
    const PostSetupActions actions = {this, &Submit, NULL};
    return binding.AdvanceTransport(m_receiver.OriginGeneration()) &&
           binding.BeginLoad(ticket, actions) == LoadSubmitted;
}

bool CustomDbConnection::ReadChunk()
{
    unsigned char chunk[ReadSliceBytes];
    const int read = recv(m_socket, reinterpret_cast<char*>(chunk), sizeof(chunk), 0);
    if (read == SOCKET_ERROR)
        printf("RECV error=%d\n", WSAGetLastError());
    else if (read == 0)
        puts("RECV EOF before reply");
    return read > 0 && m_receiver.Feed(chunk, read);
}

bool CustomDbConnection::ReadReply(const char* name, DB::LoadReply& parsed)
{
    const DWORD started = GetTickCount();
    while (!m_inbox[0].length)
        if (GetTickCount() - started >= IoTimeoutMs || !ReadChunk())
            return false;
    const CharacterLoadDelivery& delivery = m_inbox[0];
    if (!DB::ReadLoadReply(delivery.frame, delivery.length, parsed) || parsed.index != Slot ||
        strncmp(parsed.name, name, sizeof(parsed.name)) != 0 ||
        delivery.originGeneration != m_receiver.OriginGeneration())
        return false;
    printf("RX F1 bytes=%u generation=%lu identity=matched success=%u\n", delivery.length, delivery.originGeneration,
           parsed.succeeded ? 1u : 0u);
    return parsed.succeeded;
}

CustomDbLoadDispatchResult CustomDbConnection::Deliver(CharacterLoadBinding& binding)
{
    return m_dispatch.DispatchNext(binding);
}

bool CellMatches(const FixtureCell& cell, const DB::LoadReply& reply)
{
    CharacterCell expected;
    memset(expected, 0, sizeof(expected));
    const unsigned state = !reply.marriageValue ? 0 : (reply.marriageValue & MarriageSignBit ? 3 : 4);
    StoreDword(expected, MarriageStateOffset, state);
    memcpy(expected + PartnerOffset, reply.partner, sizeof(reply.partner));
    StoreDword(expected, MarriageOffset, reply.marriageValue);
    StoreDword(expected, PointsOffset, reply.points);
    StoreDword(expected, LevelOffset, reply.extendedLevel);
    StoreDword(expected, ValidOffset, 1);
    return cell.before == Guard && cell.after == Guard && !memcmp(cell.value, expected, sizeof(expected));
}

bool IsBlankPartner(const DB::LoadReply& reply)
{
    for (unsigned i = 0; i < sizeof(reply.partner) && reply.partner[i]; ++i)
        if (reply.partner[i] != ' ')
            return false;
    return true;
}

bool Qualify(char* name)
{
    FixtureCell cell;
    memset(&cell, Guard, sizeof(cell));
    StoreDword(s_row, 0, Slot);
    StoreDword(s_row, SocketOffset, FixtureSocket);
    StoreDword(s_row, ConnectedOffset, CharacterSlotConnected);
    CharacterLoadBinding binding(s_objects, sizeof(s_objects), Slot, cell.value);
    CharacterSlotLifecycle lifecycle(binding);
    if (!Check(lifecycle.AttachAfterStockAdd(ConnectionEpoch), "fixture connection attachment"))
        return false;
    StoreDword(s_row, ConnectedOffset, CharacterSlotSelecting);

    CustomDbConnection previous(PreviousGeneration);
    const CharacterLoadTicket first = lifecycle.LoadFromStock(ConnectionEpoch, &LoadFixtureRow, name);
    DB::LoadReply prior;
    if (!Check(first.serial && previous.Connect() && previous.Begin(binding, first),
               "first connection and F1 submission") ||
        !Check(previous.ReadReply(name, prior), "real F1 on first connection") ||
        !Check(lifecycle.ReturnToSelector(first, &ReturnFixtureRow, NULL), "fixture character retirement"))
        return false;

    CustomDbConnection current(CurrentGeneration);
    const CharacterLoadTicket second = lifecycle.LoadFromStock(ConnectionEpoch, &LoadFixtureRow, name);
    if (!Check(second.serial > first.serial && current.Connect() && current.Begin(binding, second),
               "same slot and name, new ticket and transport"))
        return false;
    const FixtureCell beforeStale = cell;
    if (!Check(previous.Deliver(binding) == LoadDispatchIgnored && !memcmp(&beforeStale, &cell, sizeof(cell)),
               "old real reply ignored after generation change"))
        return false;
    puts("PASS stale real F1 ignored without changing the new occupant's cell");

    DB::LoadReply reply;
    if (!Check(current.ReadReply(name, reply), "real F1 on second connection") ||
        !Check(current.Deliver(binding) == LoadDispatchApplied && binding.OwnsCurrentOccupant(second) &&
                   CellMatches(cell, reply),
               "current real F1 applied to the correct ticket and exact cell ranges") ||
        !Check(current.Deliver(binding) == LoadDispatchIdle, "reply applied once"))
        return false;
    printf("PASS applied cell: marriage=%lu points=%lu level=%lu partnerBlank=%u valid=1\n", reply.marriageValue,
           reply.points, reply.extendedLevel, IsBlankPartner(reply) ? 1u : 0u);
    return true;
}
} // namespace

int main(int argc, char** argv)
{
    if (argc != 3 || !IsFixtureTag(argv[2]))
    {
        puts("Usage: qualify_m1_customdb_f1 CAPTURE FIXTURE_TAG");
        return 2;
    }
    char name[DB::CharacterNameBytes + 1];
    if (!Check(ReadCapturedFixture(argv[1], argv[2], name), "captured disposable fixture identity and map"))
        return 3;
    WSADATA winsock;
    if (WSAStartup(MAKEWORD(2, 2), &winsock))
        return 4;
    const bool success = Qualify(name);
    WSACleanup();
    return success ? 0 : 5;
}
