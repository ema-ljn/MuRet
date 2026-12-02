#pragma once

#include "CharacterLoadBinding.h"

#include <windows.h>

namespace MyDll
{
namespace Boot
{
typedef bool (*M1StillOwned)(const void* context);

enum M1F1Result
{
    M1F1NotConnected,
    M1F1NotSubmitted,
    M1F1NoReply,
    M1F1OwnershipLost,
    M1F1NotApplied,
    M1F1Applied,
    M1F1ReplyReady
};

#ifdef MYDLL_M1_ASYNC_QUALIFICATION
struct M1F1Job
{
    HANDLE thread;
    unsigned long generation;
    CharacterLoadRequest request;
    CharacterLoadDelivery reply;
    M1F1Result result;
};

bool StartM1F1Job(M1F1Job& job, unsigned long generation, const CharacterLoadRequest& request);
bool TakeM1F1Job(M1F1Job& job, M1F1Result& result, CharacterLoadDelivery& reply);
#endif

#ifdef MYDLL_M1_SAVE_QUALIFICATION
enum M1F4Result
{
    M1F4NotConnected,
    M1F4NotSent,
    M1F4NoAcknowledgement,
    M1F4Acknowledged
};

typedef void (*M1F4Completion)(unsigned, unsigned long, M1F4Result);

struct M1F4Job
{
    HANDLE thread;
    unsigned slot;
    unsigned long epoch;
    CharacterSaveRequest request;
    M1F4Completion complete;
};

bool M1F4JobIdle(M1F4Job& job);
bool StartM1F4Job(M1F4Job& job, unsigned slot, unsigned long epoch, const CharacterSaveRequest& request,
                  M1F4Completion complete);
#endif

#ifdef MYDLL_M1_RELAY_QUALIFICATION
bool ConfigureM1F1Relay(const char* fixtureIni);
#endif

M1F1Result QualifyM1F1(CharacterLoadBinding& binding, const CharacterLoadTicket& ticket, unsigned long generation,
                       CRITICAL_SECTION& owner, M1StillOwned stillOwned, const void* context, unsigned& replyBytes);
} // namespace Boot
} // namespace MyDll
