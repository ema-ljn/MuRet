#include "Checks/SpawnChecks.h"

#include "Checks/AttributeCells.h"
#include "Checks/Finding.h"
#include "Checks/FindingCodes.h"
#include "Checks/Identity.h"
#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "ServerData/MonsterTypes.h"
#include "ServerData/ServerAttributesFile.h"
#include "ServerData/ServerMaps.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace Client::Checks
{
namespace
{
using ServerData::MonsterSpawn;

// The repack's table: 0x2000 records, LoadSetBase stops at 0x1fff (CARGA_MYDLL_EN_GS.md).
constexpr int LargestMonsterCount = 0x1fff;
constexpr int LargestByte = 255;
constexpr int LargestWord = 65535;
constexpr int RandomDirection = -1;
constexpr int RandomSpotArrangement = 2;
// The spot moves up to 3 cells at load and GetPosition looks up to 3 cells around that.
constexpr int RandomSpotReach = 6;

bool FitsAByte(int value)
{
    return value >= 0 && value <= LargestByte;
}

bool IsTruncated(const MonsterSpawn& spawn, int arrangement)
{
    const bool area = ServerData::HasArea(arrangement);
    return !FitsAByte(spawn.map) || !FitsAByte(spawn.distance) || !FitsAByte(spawn.x) || !FitsAByte(spawn.y) ||
           (area && (!FitsAByte(spawn.x2) || !FitsAByte(spawn.y2))) || spawn.type < 0 || spawn.type > LargestWord ||
           spawn.direction < RandomDirection || spawn.direction > LargestByte;
}

// What the table keeps of a value: its low byte.
int Stored(int value)
{
    return static_cast<std::uint8_t>(value);
}

struct Area
{
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
};

// Where GetPosition (0x40cbb0) looks, or nothing for a fixed spawn.
std::optional<Area> AreaOf(const MonsterSpawn& spawn, int arrangement)
{
    const int x = Stored(spawn.x);
    const int y = Stored(spawn.y);
    if (ServerData::HasArea(arrangement))
    {
        return Area{x, y, x + std::max(Stored(spawn.x2) - x, 1), y + std::max(Stored(spawn.y2) - y, 1)};
    }
    if (arrangement == RandomSpotArrangement)
    {
        return Area{x - RandomSpotReach, y - RandomSpotReach, x + RandomSpotReach + 1, y + RandomSpotReach + 1};
    }
    return std::nullopt;
}

bool HasAFreeCell(const ServerData::ServerAttributesFile& attributes, Area area)
{
    for (int y = area.top; y < area.bottom; ++y)
    {
        for (int x = area.left; x < area.right; ++x)
        {
            if ((ServerAttribute(attributes, x, y) & SpawnBlockedBits) == 0)
            {
                return true;
            }
        }
    }
    return false;
}

std::string SpawnIdentity(const MonsterSpawn& spawn, int arrangement)
{
    const std::vector<int> values{arrangement, spawn.type, spawn.map, spawn.distance,  spawn.x,
                                  spawn.y,     spawn.x2,   spawn.y2,  spawn.direction, spawn.count};
    return "spawn " + Joined(values);
}

std::string Named(std::size_t section, std::size_t index, const MonsterSpawn& spawn)
{
    return "Spawn " + std::to_string(index) + " of section " + std::to_string(section) + " (type " +
           std::to_string(spawn.type) + ")";
}
} // namespace

void CheckSpawns(const Document::DocumentState& state, std::vector<Finding>& findings)
{
    std::set<int> types;
    for (const ServerData::MonsterType& type : state.monsterTypes)
    {
        types.insert(type.index);
    }
    const std::vector<ServerData::MonsterSetBaseSection>& sections = state.spawns.Sections();
    long long monsters = 0;
    for (std::size_t section = 0; section < sections.size(); ++section)
    {
        const int arrangement = sections[section].arrangement;
        for (std::size_t index = 0; index < sections[section].spawns.size(); ++index)
        {
            const MonsterSpawn& spawn = sections[section].spawns[index];
            monsters += ServerData::HasArea(arrangement) ? std::max(spawn.count, 1) : 1;
            const auto add = [&](std::string_view code, const std::string& what)
            {
                findings.push_back({code, Severity::Error, SpawnPlace{section, index},
                                    Named(section, index, spawn) + what, SpawnIdentity(spawn, arrangement)});
            };
            if (!types.contains(spawn.type))
            {
                add(Codes::SpawnTypeUnknown, ": the type is not in Monster.txt");
            }
            if (!ServerData::ServerAttributesNumber(Stored(spawn.map)))
            {
                add(Codes::SpawnMapNotLoaded,
                    ": the server loads no attributes for map " + std::to_string(Stored(spawn.map)));
            }
            if (IsTruncated(spawn, arrangement))
            {
                add(Codes::SpawnValueTruncated, ": a value does not fit the server's table");
            }
            const std::optional<Area> area = AreaOf(spawn, arrangement);
            const ServerData::ServerAttributesFile* attributes = ServerAttributesOf(state, Stored(spawn.map));
            if (area && attributes != nullptr && !HasAFreeCell(*attributes, *area))
            {
                add(Codes::SpawnAreaBlocked, ": no free cell where the server places it");
            }
        }
    }
    if (monsters > LargestMonsterCount)
    {
        findings.push_back(
            {Codes::TooManySpawns, Severity::Error, FilePlace{{Document::FileKind::Spawns, 0}},
             std::to_string(monsters) + " monsters; the server's table holds " + std::to_string(LargestMonsterCount),
             Document::OriginalName({Document::FileKind::Spawns, 0})});
    }
}
} // namespace Client::Checks
