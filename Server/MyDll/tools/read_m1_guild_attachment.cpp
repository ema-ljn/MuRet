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
// 06-selection-native-integration: DGGuildMemberInfoRequest and wsJoinServerCli.
const DWORD CharacterNameOperand = 0x0042c499;
const DWORD ExDbReceiveBuffer = 0x06b9e0c0 + 0xc801c;
const unsigned ExDbReadBytes = 4096;
const unsigned ExDbMemberReplyBytes = 26;
const unsigned ExDbGuildName = 3;
const unsigned ExDbMemberName = 12;
const unsigned char ExDbMemberHeader[] = {0xc1, 0x1a, 0x35};
const unsigned char NameOperandPrefix[] = {0x69, 0xc0, 0x0c, 0x0d, 0, 0, 0x05};

enum
{
    FirstPlayer = 4800,
    EndPlayer = 5598,
    Playing = 3,
    ObjectStride = 0xd0c,
    Connected = 0x04,
    Account = 0x5f,
    Name = 0x6a,
    GuildNumber = 0x264,
    GuildPointer = 0x268,
    GuildName = 0x26c,
    CharacterBytes = 10,
    GuildBytes = 8,
    MarkBytes = 32,
    NodeNumber = 0,
    NodeName = 4,
    NodeMark = NodeName + GuildBytes + 1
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
    bool Valid() const
    {
        return m_value && m_value != INVALID_HANDLE_VALUE;
    }
    HANDLE Get() const
    {
        return m_value;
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
    DWORD value;
    memcpy(&value, bytes, sizeof(value));
    return value;
}

bool MatchesProcess(DWORD pid, const char* path)
{
    const Handle modules(CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid));
    MODULEENTRY32 entry;
    memset(&entry, 0, sizeof(entry));
    entry.dwSize = sizeof(entry);
    return modules.Valid() && Module32First(modules.Get(), &entry) &&
           reinterpret_cast<DWORD>(entry.modBaseAddr) == GameServerImage && !_stricmp(entry.szExePath, path);
}

DWORD ResolveObjects(HANDLE process)
{
    unsigned char instruction[sizeof(NameOperandPrefix) + sizeof(DWORD)];
    if (!Read(process, CharacterNameOperand, instruction, sizeof(instruction)) ||
        memcmp(instruction, NameOperandPrefix, sizeof(NameOperandPrefix)))
        return 0;
    const DWORD nameBase = Dword(instruction + sizeof(NameOperandPrefix));
    return nameBase >= GameServerImage ? nameBase - Name : 0;
}

struct Fixture
{
    char account[CharacterBytes + 1];
    char name[CharacterBytes + 1];
    char guild[GuildBytes + 1];
};

struct Attachment
{
    unsigned slot;
    DWORD guildNumber;
    unsigned char mark[MarkBytes];
};

bool MatchesStableRow(HANDLE process, DWORD address, const unsigned char* row, unsigned size)
{
    unsigned char check[GuildName + GuildBytes + 1];
    return size == sizeof(check) && Read(process, address, check, sizeof(check)) && !memcmp(check, row, sizeof(check));
}

bool ReadAttachment(HANDLE process, DWORD address, const Fixture& fixture, Attachment& attachment)
{
    unsigned char row[GuildName + GuildBytes + 1];
    if (!Read(process, address, row, sizeof(row)) || Dword(row + Connected) != Playing ||
        memcmp(row + Name, fixture.name, sizeof(fixture.name)) ||
        memcmp(row + Account, fixture.account, sizeof(fixture.account)) ||
        memcmp(row + GuildName, fixture.guild, sizeof(fixture.guild)))
        return false;

    const DWORD number = Dword(row + GuildNumber);
    const DWORD nodeAddress = Dword(row + GuildPointer);
    if (!fixture.guild[0])
    {
        if (number || nodeAddress || !MatchesStableRow(process, address, row, sizeof(row)))
            return false;
        attachment.guildNumber = 0;
        memset(attachment.mark, 0, sizeof(attachment.mark));
        return true;
    }
    unsigned char node[NodeMark + MarkBytes];
    if (!number || number > 0xffff || !nodeAddress || !Read(process, nodeAddress, node, sizeof(node)) ||
        Dword(node + NodeNumber) != number || memcmp(node + NodeName, fixture.guild, sizeof(fixture.guild)) ||
        !MatchesStableRow(process, address, row, sizeof(row)))
        return false;
    attachment.guildNumber = number;
    memcpy(attachment.mark, node + NodeMark, sizeof(attachment.mark));
    return true;
}

bool FindAttachment(HANDLE process, DWORD backing, const Fixture& fixture, Attachment& attachment)
{
    for (unsigned index = FirstPlayer; index < EndPlayer; ++index)
    {
        if (ReadAttachment(process, backing + index * ObjectStride, fixture, attachment))
        {
            attachment.slot = index;
            return true;
        }
    }
    return false;
}

bool ReadMemberReply(HANDLE process, const Fixture& fixture, unsigned char (&reply)[ExDbMemberReplyBytes])
{
    unsigned char buffer[ExDbReadBytes];
    if (!Read(process, ExDbReceiveBuffer, buffer, sizeof(buffer)))
        return false;
    for (unsigned offset = 0; offset <= sizeof(buffer) - sizeof(reply); ++offset)
    {
        const unsigned char* const frame = buffer + offset;
        if (memcmp(frame, ExDbMemberHeader, sizeof(ExDbMemberHeader)) ||
            memcmp(frame + ExDbGuildName, fixture.guild, sizeof(fixture.guild)) ||
            memcmp(frame + ExDbMemberName, fixture.name, CharacterBytes))
            continue;
        return Read(process, ExDbReceiveBuffer + offset, reply, sizeof(reply)) && !memcmp(frame, reply, sizeof(reply));
    }
    return false;
}

void EncodeHex(const unsigned char* bytes, unsigned size, char* encoded)
{
    const char digits[] = "0123456789abcdef";
    for (unsigned i = 0; i < size; ++i)
    {
        *encoded++ = digits[bytes[i] >> 4];
        *encoded++ = digits[bytes[i] & 15];
    }
    *encoded = '\0';
}

bool Record(DWORD pid, const Fixture& fixture, const Attachment& attachment,
            const unsigned char (&reply)[ExDbMemberReplyBytes], bool hasReply)
{
    char path[MAX_PATH];
    const bool member = fixture.guild[0] != '\0';
    sprintf(path, "C:\\MuRetM1Timing\\guild-attachment-%s-%lu.json", member ? fixture.guild : fixture.name, pid);
    char mark[MarkBytes * 2 + 1];
    char replyJson[ExDbMemberReplyBytes * 2 + 3] = "null";
    EncodeHex(attachment.mark, sizeof(attachment.mark), mark);
    if (hasReply)
    {
        replyJson[0] = '"';
        EncodeHex(reply, sizeof(reply), replyJson + 1);
        replyJson[sizeof(replyJson) - 2] = '"';
        replyJson[sizeof(replyJson) - 1] = '\0';
    }
    char guildJson[GuildBytes + 3] = "null";
    if (member)
        sprintf(guildJson, "\"%s\"", fixture.guild);
    char report[512];
    const DWORD length = sprintf(report,
                                 "{\"pid\":%lu,\"slot\":%u,\"character\":\"%s\",\"guild\":%s,"
                                 "\"connected\":%u,\"guild_number\":%lu,\"stock_guild_attached\":%s,"
                                 "\"crest_hex\":\"%s\",\"exdb_receive_buffer_hex\":%s}\n",
                                 pid, attachment.slot, fixture.name, guildJson, static_cast<unsigned>(Playing),
                                 attachment.guildNumber, member ? "true" : "false", mark, replyJson);
    const Handle out(CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL));
    DWORD written = 0;
    return out.Valid() && WriteFile(out.Get(), report, length, &written, NULL) && written == length;
}
} // namespace

int main(int argc, char** argv)
{
    if ((argc != 3 && argc != 4) || strlen(argv[2]) != 6 || strspn(argv[2], "0123456789abcdef") != 6)
        return 1;
    const bool control = argc == 4 && !strcmp(argv[3], "control");
    if (argc == 4 && !control && strcmp(argv[3], "member"))
        return 1;
    char* end = NULL;
    const DWORD pid = strtoul(argv[1], &end, 10);
    if (!pid || *end || !MatchesProcess(pid, argc == 3 ? OriginalPath : CandidatePath))
        return 2;
    const Handle process(OpenProcess(PROCESS_VM_READ, FALSE, pid));
    if (!process.Valid())
        return 3;
    const DWORD backing = ResolveObjects(process.Get());
    if (!backing)
        return 4;

    Fixture fixture = {0};
    sprintf(fixture.account, control ? "qml%s" : "qmh%s", argv[2]);
    sprintf(fixture.name, control ? "qsl%s" : "qsh%s", argv[2]);
    if (!control)
        sprintf(fixture.guild, "qg%s", argv[2]);
    Attachment attachment;
    if (!FindAttachment(process.Get(), backing, fixture, attachment))
        return 5;
    unsigned char reply[ExDbMemberReplyBytes];
    const bool hasReply = !control && ReadMemberReply(process.Get(), fixture, reply);
    return Record(pid, fixture, attachment, reply, hasReply) ? 0 : 6;
}
