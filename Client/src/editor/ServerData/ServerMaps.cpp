#include "ServerData/ServerMaps.h"

#include <array>
#include <cstdint>
#include <optional>

namespace Client::ServerData
{
namespace
{
struct LoadedMaps
{
    int first = 0;
    int last = 0;
    std::uint8_t number = 0;
};

constexpr int OneFilePerMapLast = 10;
constexpr std::array<LoadedMaps, 7> SharedFiles{{
    {11, 17, 12},
    {18, 23, 19},
    {24, 24, 25},
    {30, 30, 31},
    {31, 31, 32},
    {33, 33, 34},
    {34, 34, 35},
}};
} // namespace

std::optional<std::uint8_t> ServerAttributesNumber(int map) noexcept
{
    if (map >= 0 && map <= OneFilePerMapLast)
    {
        return static_cast<std::uint8_t>(map + 1);
    }
    for (const LoadedMaps& maps : SharedFiles)
    {
        if (map >= maps.first && map <= maps.last)
        {
            return maps.number;
        }
    }
    return std::nullopt;
}
} // namespace Client::ServerData
