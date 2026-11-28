#include "ExtendedCharacter.h"

#include <string.h>

namespace MyDll
{
namespace Protocol
{
namespace CustomDb
{
namespace
{
enum
{
    CommandOffset = 2,
    LoadCharacter = 0xf1,
    IndexOffset = 3,
    NameOffset = 5,
    NameTerminator = NameOffset + CharacterNameBytes,
    StatusOffset = 16,
    StatusSuccess = 0,
    StatusNoName = 1,
    StatusSqlFailure = 3,
    MarriageOffset = 17,
    PartnerOffset = 21,
    PartnerTerminator = PartnerOffset + CharacterNameBytes,
    PointsOffset = 32,
    ExtendedLevelOffset = 36,
    SaveCharacter = 0xf4,
    SaveMarriageOffset = 16,
    SavePointsOffset = 20,
    SavePartnerOffset = 24,
    SaveLeadershipOffset = 35
};

unsigned ReadWord(const unsigned char* bytes)
{
    return bytes[0] | (static_cast<unsigned>(bytes[1]) << 8);
}

unsigned long ReadDword(const unsigned char* bytes)
{
    return static_cast<unsigned long>(ReadWord(bytes)) | (static_cast<unsigned long>(ReadWord(bytes + 2)) << 16);
}

void WriteDword(unsigned char* bytes, unsigned long value)
{
    for (unsigned i = 0; i < 4; ++i)
        bytes[i] = static_cast<unsigned char>(value >> (8 * i));
}

void WriteRequestHeader(unsigned char* bytes, unsigned size, unsigned command, unsigned index)
{
    memset(bytes, 0, size);
    bytes[0] = static_cast<unsigned char>(size);
    bytes[CommandOffset] = static_cast<unsigned char>(command);
    bytes[IndexOffset] = static_cast<unsigned char>(index);
    bytes[IndexOffset + 1] = static_cast<unsigned char>(index >> 8);
}

bool IsSuccessFrame(const unsigned char* frame, unsigned length)
{
    return length == LoadSuccessBytes && frame[StatusOffset] == StatusSuccess && frame[PartnerTerminator] == 0;
}

bool IsFailureFrame(const unsigned char* frame, unsigned length)
{
    return length == LoadFailureBytes &&
           (frame[StatusOffset] == StatusNoName || frame[StatusOffset] == StatusSqlFailure);
}
} // namespace

// 0x10025806
bool BuildLoadRequest(unsigned index, const char (&name)[CharacterNameBytes + 1],
                      unsigned char (&out)[LoadRequestBytes])
{
    WriteRequestHeader(out, sizeof(out), LoadCharacter, index);
    strncpy(reinterpret_cast<char*>(out + NameOffset), name, CharacterNameBytes);
    out[NameTerminator] = 0;
    return true;
}

// 0x10025401
bool BuildSaveRequest(unsigned index, const char (&name)[CharacterNameBytes + 1], const SaveFields& fields,
                      unsigned char (&out)[SaveRequestBytes])
{
    WriteRequestHeader(out, sizeof(out), SaveCharacter, index);
    strncpy(reinterpret_cast<char*>(out + NameOffset), name, CharacterNameBytes);
    WriteDword(out + SaveMarriageOffset, fields.marriageValue);
    WriteDword(out + SavePointsOffset, fields.points);
    memcpy(out + SavePartnerOffset, fields.partner, sizeof(fields.partner));
    WriteDword(out + SaveLeadershipOffset, fields.leadership);
    return true;
}

unsigned LoadReplyFrameBytes(const unsigned char* prefix, unsigned length)
{
    if (!prefix || length < LoadReplyPrefixBytes || prefix[CommandOffset] != LoadCharacter)
        return 0;
    const unsigned declared = ReadWord(prefix);
    return declared == LoadSuccessBytes || declared == LoadFailureBytes ? declared : 0;
}

bool ReadLoadReply(const unsigned char* frame, unsigned length, LoadReply& out)
{
    const unsigned expected = LoadReplyFrameBytes(frame, length);
    if (!expected || expected != length || frame[NameTerminator] != 0)
        return false;
    const bool success = IsSuccessFrame(frame, length);
    if (!success && !IsFailureFrame(frame, length))
        return false;

    memset(&out, 0, sizeof(out));
    out.index = ReadWord(frame + IndexOffset);
    memcpy(out.name, frame + NameOffset, CharacterNameBytes);
    out.succeeded = success;
    if (success)
    {
        out.marriageValue = ReadDword(frame + MarriageOffset);
        memcpy(out.partner, frame + PartnerOffset, CharacterNameBytes);
        out.points = ReadDword(frame + PointsOffset);
        out.extendedLevel = ReadDword(frame + ExtendedLevelOffset);
    }
    return true;
}
} // namespace CustomDb
} // namespace Protocol
} // namespace MyDll
