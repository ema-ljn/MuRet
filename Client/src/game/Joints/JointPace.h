#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Kernel/DrawTailState.h"
#include "Kernel/StepTime.h"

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
// Between two marks: each joint goes on with this step's share of its last change.
GAME_API void GoOnWithTheOwnSteps(std::span<Kernel::JointState> joints, const Kernel::StepTime& time);

template <typename OwnSteps>
Core::Expected<void, std::string> StepJointsAtTheWorldsPace(std::span<Kernel::JointState> joints,
                                                            const Kernel::StepTime& time, OwnSteps&& ownSteps)
{
    if (!time.ReferenceStep()) // 0x53c670
    {
        GoOnWithTheOwnSteps(joints, time);
        return {};
    }
    const std::vector<JointBefore> before = BeforeTheOwnSteps(joints);
    auto stepped = std::forward<OwnSteps>(ownSteps)();
    if (stepped.HasValue())
        SpreadTheOwnSteps(joints, before, time);
    return stepped;
}
} // namespace Client::Joints
