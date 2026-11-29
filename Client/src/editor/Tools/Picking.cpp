#include "Tools/Picking.h"

#include "Data/Terrain/TerrainObjects.h"
#include "Data/Terrain/TerrainObjectsFile.h"
#include "Document/DocumentState.h"
#include "Document/GateCommands.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "Tables/GateTable.h"
#include "Tools/Brush.h"
#include "Tools/WorldMaps.h"

#include <glm/ext/vector_float2.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <variant>
#include <vector>

namespace Client::Tools
{
namespace
{
class NearestPick
{
public:
    explicit NearestPick(float reach) : m_squaredDistance(reach * reach) {}

    void Consider(Pick pick, float squaredDistance)
    {
        if (std::isfinite(squaredDistance) && squaredDistance <= m_squaredDistance &&
            (squaredDistance < m_squaredDistance || std::holds_alternative<std::monostate>(m_pick)))
        {
            m_pick = pick;
            m_squaredDistance = squaredDistance;
        }
    }

    [[nodiscard]] Pick Get() const
    {
        return m_pick;
    }

private:
    float m_squaredDistance;
    Pick m_pick;
};

bool Contains(glm::vec2 point, glm::vec2 min, glm::vec2 max)
{
    return min.x <= point.x && point.x <= max.x && min.y <= point.y && point.y <= max.y;
}

bool ContainsCellRectangle(glm::vec2 point, int x1, int y1, int x2, int y2)
{
    const glm::vec2 min = VertexPosition(std::min(x1, x2), std::min(y1, y2));
    const glm::vec2 max = VertexPosition(std::max(x1, x2), std::max(y1, y2)) + VertexPosition(1, 1);
    return min.x <= point.x && point.x < max.x && min.y <= point.y && point.y < max.y;
}

glm::vec2 ObjectPosition(const Data::Terrain::TerrainObject& object)
{
    return {object.position[0], object.position[1]};
}

void PickSpawns(const ServerData::MonsterSetBaseFile& spawns, std::span<const int> maps, glm::vec2 point,
                NearestPick& nearest)
{
    const auto& sections = spawns.Sections();
    for (std::size_t section = 0; section < sections.size(); ++section)
    {
        const bool area = ServerData::HasArea(sections[section].arrangement);
        const auto& rows = sections[section].spawns;
        for (std::size_t index = 0; index < rows.size(); ++index)
        {
            const ServerData::MonsterSpawn& spawn = rows[index];
            if (!std::ranges::binary_search(maps, spawn.map))
            {
                continue;
            }
            if (!area)
            {
                nearest.Consider(PickedSpawn{section, index}, SquaredDistance(point, CellCenter(spawn.x, spawn.y)));
            }
            else if (ContainsCellRectangle(point, spawn.x, spawn.y, spawn.x2, spawn.y2))
            {
                nearest.Consider(PickedSpawn{section, index}, 0.0f);
            }
        }
    }
}

template <typename Gate> bool ContainsGate(const Gate& gate, std::span<const int> maps, glm::vec2 point)
{
    return std::ranges::binary_search(maps, gate.map) &&
           ContainsCellRectangle(point, gate.x1, gate.y1, gate.x2, gate.y2);
}

void PickGates(const Document::DocumentState& state, std::span<const int> maps, glm::vec2 point, NearestPick& nearest)
{
    for (int number = 0; number < static_cast<int>(Tables::GateCount); ++number)
    {
        const Document::GateSides sides = Document::GateOf(state, number);
        if ((sides.server && ContainsGate(*sides.server, maps, point)) ||
            (sides.client && ContainsGate(*sides.client, maps, point)))
        {
            nearest.Consider(PickedGate{number}, 0.0f);
            return;
        }
    }
}

void PickObjects(const Document::World& world, glm::vec2 point, NearestPick& nearest)
{
    if (!world.objects)
    {
        return;
    }
    const auto& objects = world.objects->objects;
    for (std::size_t index = 0; index < objects.size(); ++index)
    {
        nearest.Consider(PickedObject{index}, SquaredDistance(point, ObjectPosition(objects[index])));
    }
}
} // namespace

Pick PickAt(const Document::DocumentState& state, std::uint8_t world, glm::vec2 point, float reach)
{
    if (!(reach >= 0.0f) || !std::isfinite(point.x) || !std::isfinite(point.y))
    {
        return {};
    }
    NearestPick nearest(reach);
    const std::vector<int> maps = ServerMapsOfWorld(world);
    if (!maps.empty())
    {
        PickSpawns(state.spawns, maps, point, nearest);
        PickGates(state, maps, point, nearest);
    }
    const auto shown = state.worlds.find(world);
    if (shown != state.worlds.end())
    {
        PickObjects(shown->second, point, nearest);
    }
    return nearest.Get();
}

std::vector<std::size_t> ObjectsIn(const Document::World& world, glm::vec2 a, glm::vec2 b)
{
    if (!world.objects)
    {
        return {};
    }
    const glm::vec2 min{std::min(a.x, b.x), std::min(a.y, b.y)};
    const glm::vec2 max{std::max(a.x, b.x), std::max(a.y, b.y)};
    std::vector<std::size_t> indices;
    const auto& objects = world.objects->objects;
    for (std::size_t index = 0; index < objects.size(); ++index)
    {
        if (Contains(ObjectPosition(objects[index]), min, max))
        {
            indices.push_back(index);
        }
    }
    return indices;
}
} // namespace Client::Tools
