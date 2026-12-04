#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Kernel/DrawTailState.h"
#include "Kernel/StepTime.h"
#include "Particles/StepEmissions.h"

#include <glm/ext/vector_float3.hpp>

#include <span>
#include <string>
#include <utility>
#include <vector>

// ADR 0030: the joints' step (0x53c670) at the world's pace. Each joint's own step, with its tail's new point, runs on
// the original's 40 ms marks, so its life, its rand() draws, what it creates and the time its tail spans are the
// original's; what that step moved, turned, faded and widened spreads over every step, and the tail's first stretch
// goes with the joint.
namespace Client::Joints
{
// A joint as its own step found it.
struct JointBefore
{
    bool alive = false;
    glm::vec3 position{};
    glm::vec3 angles{};
    glm::vec3 light{};
    float width = 0.0f;
};

[[nodiscard]] GAME_API std::vector<JointBefore> BeforeTheOwnSteps(std::span<const Kernel::JointState> joints);
// After the own steps: each joint keeps this step's share of what it changed and remembers the whole change. At 25 it
// keeps the step's values as they are.
GAME_API void SpreadTheOwnSteps(std::span<Kernel::JointState> joints, std::span<const JointBefore> before,
                                const Kernel::StepTime& time);
// Between two marks: each joint goes on with this step's share of its last change, and one an actor's draw made counts
// its life.
GAME_API void GoOnWithTheOwnSteps(std::span<Kernel::JointState> joints, const Kernel::StepTime& time);

// What an actor's draw makes (the wings' beams, the monsters' links), it makes in every draw at 60, as the original
// makes it in every frame: each one counts its life on every step, so it lives as many draws as it lives frames in the
// original, and the sets never pile up between two marks. At 25 every step is a mark and nothing changes.
[[nodiscard]] GAME_API std::vector<bool> AliveBeforeTheDraw(std::span<const Kernel::JointState> joints);
GAME_API void MarkWhatTheDrawMade(std::span<Kernel::JointState> joints, const std::vector<bool>& aliveBefore);

template <typename Draw> auto DrawMakingJoints(std::span<Kernel::JointState> joints, Draw&& draw)
{
    const std::vector<bool> aliveBefore = AliveBeforeTheDraw(joints);
    auto drawn = std::forward<Draw>(draw)();
    MarkWhatTheDrawMade(joints, aliveBefore);
    return drawn;
}

// What each joint's own step leaves for the draw (Particles/StepEmissions.h), by slot; whoever steps the joints keeps
// them from one step to the next.
using JointEmissions = std::vector<Particles::StepEmissions>;
// After the own steps: where each living joint left them; a dead one's are dropped.
GAME_API void KeepTheEmissions(std::span<const Kernel::JointState> joints, JointEmissions& emissions);
// Between two marks: each living joint's again, where it went since; a dead one's are dropped.
GAME_API void EmitWhatTheOwnStepsLeft(std::span<const Kernel::JointState> joints, JointEmissions& emissions,
                                      const Particles::EmissionTables& tables);

// `ownSteps` takes the emissions to record each joint's in.
template <typename OwnSteps>
Core::Expected<void, std::string>
StepJointsAtTheWorldsPace(std::span<Kernel::JointState> joints, const Kernel::StepTime& time, JointEmissions& emissions,
                          const Particles::EmissionTables& tables, OwnSteps&& ownSteps)
{
    emissions.resize(joints.size());
    if (!time.ReferenceStep()) // 0x53c670
    {
        GoOnWithTheOwnSteps(joints, time);
        EmitWhatTheOwnStepsLeft(joints, emissions, tables);
        return {};
    }
    const std::vector<JointBefore> before = BeforeTheOwnSteps(joints);
    auto stepped = std::forward<OwnSteps>(ownSteps)(std::span<Particles::StepEmissions>(emissions));
    if (stepped.HasValue())
    {
        SpreadTheOwnSteps(joints, before, time);
        KeepTheEmissions(joints, emissions);
    }
    return stepped;
}
} // namespace Client::Joints
