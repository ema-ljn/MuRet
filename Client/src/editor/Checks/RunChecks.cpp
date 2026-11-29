#include "Checks/RunChecks.h"

#include "Checks/CellChecks.h"
#include "Checks/FileChecks.h"
#include "Checks/Finding.h"
#include "Checks/GateChecks.h"
#include "Checks/ObjectChecks.h"
#include "Checks/SpawnChecks.h"
#include "Document/DocumentState.h"

#include <cstddef>
#include <map>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Checks
{
std::vector<Finding> RunChecks(const Document::DocumentState& state)
{
    std::vector<Finding> findings;
    CheckObjects(state, findings);
    CheckSpawns(state, findings);
    CheckGates(state, findings);
    CheckCells(state, findings);
    CheckFiles(state, findings);
    return findings;
}

std::vector<Finding> NewFindings(std::span<const Finding> current, std::span<const Finding> original)
{
    std::map<std::pair<std::string_view, std::string_view>, std::size_t> originals;
    for (const Finding& finding : original)
    {
        ++originals[{finding.code, finding.identity}];
    }
    std::vector<Finding> added;
    for (const Finding& finding : current)
    {
        const auto old = originals.find({finding.code, finding.identity});
        if (old != originals.end() && old->second > 0)
        {
            --old->second;
            continue;
        }
        added.push_back(finding);
    }
    return added;
}
} // namespace Client::Checks
