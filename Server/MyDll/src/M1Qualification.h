#pragma once

#include "Protocol/WorldEntry.h"
#ifdef MYDLL_M1_GUILD_QUALIFICATION
#include "Protocol/GuildEntry.h"
#endif

#include <windows.h>

namespace MyDll
{
namespace Boot
{
enum
{
    M1QualificationExtraSlots = 2
};

bool ConfigureM1Qualification();
void ArmM1Qualification(const unsigned char* roster, unsigned slot);
void NoteM1QualificationGreeting(unsigned slot);
void RevokeM1Qualification(unsigned slot);
bool BeginM1QualificationSelection(unsigned head, const unsigned char* packet, unsigned bytes, unsigned slot,
                                   unsigned encrypted);
unsigned FormatM1QualificationSend(unsigned slot, const unsigned char* packet, unsigned bytes,
                                   unsigned char (&out)[Protocol::MaxClientInventoryBytes]);
#ifdef MYDLL_M1_GUILD_QUALIFICATION
bool FormatM1QualificationGuildSend(unsigned slot, const unsigned char* packet, unsigned bytes,
                                    Protocol::GuildEntryFrames& out);
#endif
int __stdcall M1QualificationSetCharacter(DWORD frame, DWORD index);
void __stdcall M1QualificationPostCharacter(DWORD index);
void __stdcall M1QualificationCloseCharacter(DWORD index);
#ifdef MYDLL_M2_WALK_QUALIFICATION
bool AdmitM2FixtureWalk(unsigned head, const unsigned char* packet, unsigned length, unsigned slot, unsigned encrypted);
#endif
#ifdef MYDLL_M3_SHOP_QUALIFICATION
bool AdmitM3FixtureShop(unsigned head, const unsigned char* packet, unsigned length, unsigned slot, unsigned encrypted);
#endif
} // namespace Boot
} // namespace MyDll
