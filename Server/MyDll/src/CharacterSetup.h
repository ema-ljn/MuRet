#pragma once

#include <stddef.h>

namespace MyDll
{
namespace Boot
{
inline bool IsPlayableCharacterIndex(unsigned index)
{
    const unsigned firstPlayer = 0x12c0;
    const unsigned endPlayer = 0x15de;
    return index >= firstPlayer && index < endPlayer;
}

typedef int(__cdecl* StockCharacterSetup)(unsigned char*, unsigned);

int SetUpCharacter(unsigned char* character, size_t writableBytes, unsigned index, StockCharacterSetup stockSetup);
} // namespace Boot
} // namespace MyDll
