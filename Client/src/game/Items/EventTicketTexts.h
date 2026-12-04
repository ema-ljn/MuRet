#pragma once

#include "GameApi.h"

#include <glm/ext/vector_float2.hpp>

#include <cstdint>
#include <string>

namespace Client::Kernel
{
class WorldState;
}

namespace Client::Items
{
// The globals the ticket's text 27 runs over: 0x6c9ddc (the object collapse's counter), 0x6c9de0 (its delay) and
// 0x6c9de4/0x6c9de8 (the items' pulse of 0x609640). The defaults are the .data's.
struct EventTicketGlobals
{
    std::int32_t collapseCounter = -1;
    float collapseDelay = -1.0f;
    glm::vec2 itemPulse{0.5f, 0.01f};
};

[[nodiscard]] GAME_API EventTicketGlobals EventTicketGlobalsOf(const Kernel::WorldState& world);

// The ticket's texts (0x1c0c of level 2), which 0x5b1d60 (the index is Item.bmd+0x2d) and 0x5b3835 (the item's
// durability, D+0x1a) print with "%s": the bytes at 0x6c9350 + index · 100 up to their '\0', as c32bbd5f's .data holds
// them. 0 to 9 are the ten prizes, in Korean (EUC-KR); from 10 on, the format strings and file names that follow. 27
// starts at the collapse counter and runs over the globals up to their first 0 byte (0x6c9dec starts with one).
[[nodiscard]] GAME_API std::string EventTicketTextOf(std::uint8_t index, const EventTicketGlobals& globals);
} // namespace Client::Items
