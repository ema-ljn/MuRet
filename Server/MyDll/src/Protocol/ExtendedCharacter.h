#pragma once

namespace MyDll
{
namespace Protocol
{
namespace CustomDb
{
// 06-selection-native-integration § Isolated post-setup and CustomDB F1
enum
{
    CharacterNameBytes = 10,
    LoadRequestBytes = 16,
    LoadReplyPrefixBytes = 3,
    LoadFailureBytes = 17,
    LoadSuccessBytes = 40,
    SaveRequestBytes = 39,
    SaveAcknowledgement = 1
};

struct LoadReply
{
    unsigned index;
    char name[CharacterNameBytes + 1];
    bool succeeded;
    unsigned long marriageValue;
    char partner[CharacterNameBytes];
    unsigned long points;
    unsigned long extendedLevel;
};

struct SaveFields
{
    unsigned long marriageValue;
    char partner[CharacterNameBytes];
    unsigned long points;
    unsigned short leadership;
};

bool BuildLoadRequest(unsigned index, const char (&name)[CharacterNameBytes + 1],
                      unsigned char (&out)[LoadRequestBytes]);
bool BuildSaveRequest(unsigned index, const char (&name)[CharacterNameBytes + 1], const SaveFields& fields,
                      unsigned char (&out)[SaveRequestBytes]);
unsigned LoadReplyFrameBytes(const unsigned char* prefix, unsigned length);
bool ReadLoadReply(const unsigned char* frame, unsigned length, LoadReply& out);
} // namespace CustomDb
} // namespace Protocol
} // namespace MyDll
