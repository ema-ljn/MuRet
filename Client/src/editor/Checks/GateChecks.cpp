#include "Checks/GateChecks.h"

#include "Checks/AttributeCells.h"
#include "Checks/Finding.h"
#include "Checks/FindingCodes.h"
#include "Checks/Identity.h"
#include "Data/Terrain/TerrainAttributesFile.h"
#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"
#include "ServerData/GateFile.h"
#include "ServerData/ServerAttributesFile.h"
#include "ServerData/ServerMaps.h"
#include "Tables/GateRecord.h"
#include "Tables/GateTableFile.h"

#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Checks
{
namespace
{
using ServerData::ServerGate;

constexpr Tables::GateRecord NoGate{};

struct SideGates
{
    Document::Side side = Document::Side::Server;
    std::vector<ServerGate> gates;
    // The index of the first gate with each number, as GateOf reads the server's file.
    std::map<int, std::size_t> byNumber;
};

SideGates Indexed(Document::Side side, std::vector<ServerGate> gates)
{
    SideGates indexed{side, std::move(gates), {}};
    for (std::size_t index = 0; index < indexed.gates.size(); ++index)
    {
        indexed.byNumber.try_emplace(indexed.gates[index].number, index);
    }
    return indexed;
}

SideGates ClientGates(const Document::DocumentState& state)
{
    std::vector<ServerGate> gates;
    for (std::size_t number = 0; number < state.clientGates.gates.size(); ++number)
    {
        const Tables::GateRecord& record = state.clientGates.gates[number];
        if (record != NoGate)
        {
            gates.push_back({static_cast<int>(number), record.flag, record.map, record.x1, record.y1, record.x2,
                             record.y2, record.target, record.direction, record.level});
        }
    }
    return Indexed(Document::Side::Client, std::move(gates));
}

// GetGate (0x491500): the target is the gate itself when it is 0.
const ServerGate* LandingOf(const SideGates& side, const ServerGate& gate)
{
    if (gate.target == 0)
    {
        return &gate;
    }
    const auto target = side.byNumber.find(gate.target);
    return target == side.byNumber.end() ? nullptr : &side.gates[target->second];
}

// GetGate (0x491500): [x1, x2) × [y1, y2), one column or row when its side is not positive.
template <typename Attribute> bool IsBlocked(const ServerGate& landing, Attribute attribute)
{
    const int right = landing.x2 - landing.x1 > 0 ? landing.x2 : landing.x1 + 1;
    const int bottom = landing.y2 - landing.y1 > 0 ? landing.y2 : landing.y1 + 1;
    for (int y = landing.y1; y < bottom; ++y)
    {
        for (int x = landing.x1; x < right; ++x)
        {
            if ((attribute(x, y) & LandingBlockedBits) == 0)
            {
                return false;
            }
        }
    }
    return true;
}

bool IsLandingBlocked(const Document::DocumentState& state, Document::Side side, const ServerGate& landing)
{
    if (side == Document::Side::Server)
    {
        const ServerData::ServerAttributesFile* attributes = ServerAttributesOf(state, landing.map);
        return attributes != nullptr &&
               IsBlocked(landing, [&](int x, int y) { return ServerAttribute(*attributes, x, y); });
    }
    const Data::Terrain::TerrainAttributesFile* attributes = ClientAttributesOf(state, landing.map);
    return attributes != nullptr &&
           IsBlocked(landing, [&](int x, int y) { return ClientAttribute(*attributes, x, y); });
}

std::string_view SideName(Document::Side side)
{
    return side == Document::Side::Server ? "gate.txt" : "Gate.bmd";
}

std::string GateIdentity(Document::Side side, const ServerGate& gate)
{
    const std::vector<int> values{gate.number, gate.flag, gate.map,    gate.x1,        gate.y1,
                                  gate.x2,     gate.y2,   gate.target, gate.direction, gate.level};
    return std::string(SideName(side)) + " gate " + Joined(values);
}

bool IsLoaded(int map)
{
    return ServerData::ServerAttributesNumber(map).has_value();
}

void CheckSide(const Document::DocumentState& state, const SideGates& side, const SideGates& other,
               std::vector<Finding>& findings)
{
    for (const ServerGate& gate : side.gates)
    {
        const auto add = [&](std::string_view code, Severity severity, const std::string& what)
        {
            findings.push_back(
                {code, severity, GatePlace{gate.number, side.side},
                 "Gate " + std::to_string(gate.number) + " of " + std::string(SideName(side.side)) + what,
                 GateIdentity(side.side, gate)});
        };
        const ServerGate* landing = LandingOf(side, gate);
        if (landing == nullptr)
        {
            add(Codes::GateTargetMissing, Severity::Error, ": no gate " + std::to_string(gate.target) + " to land on");
        }
        if (side.side == Document::Side::Server && (!IsLoaded(gate.map) || (landing && !IsLoaded(landing->map))))
        {
            add(Codes::GateMapNotLoaded, Severity::Error,
                ": the server loads no attributes for its map or its target's");
        }
        if (landing != nullptr && IsLandingBlocked(state, side.side, *landing))
        {
            add(Codes::GateTargetBlocked, Severity::Error, ": every cell where the player lands is blocked");
        }
        if (!other.byNumber.contains(gate.number))
        {
            add(Codes::GateOneSide, Severity::Warning, ": the other side has no gate with its number");
        }
    }
}
} // namespace

void CheckGates(const Document::DocumentState& state, std::vector<Finding>& findings)
{
    const SideGates server = Indexed(Document::Side::Server, state.serverGates.Gates());
    const SideGates client = ClientGates(state);
    CheckSide(state, server, client, findings);
    CheckSide(state, client, server, findings);
}
} // namespace Client::Checks
