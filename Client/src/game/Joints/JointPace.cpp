#include "Joints/JointPace.h"

#include "Kernel/DrawTailState.h"
#include "Kernel/StepChange.h"
#include "Kernel/StepTime.h"

#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <span>
#include <vector>

namespace Client::Joints
{
namespace
{
// The tail's first stretch, which the step places around the joint's position (0x53553f), goes where the joint goes.
void MoveTheHead(Kernel::JointState& joint, const glm::vec3& offset)
{
    if (offset == glm::vec3(0.0f))
        return;
    for (glm::vec3& point : joint.points.front())
        point += offset;
}
} // namespace

std::vector<JointBefore> BeforeTheOwnSteps(std::span<const Kernel::JointState> joints)
{
    std::vector<JointBefore> before;
    before.reserve(joints.size());
    for (const Kernel::JointState& joint : joints)
        before.push_back({joint.alive, joint.position, joint.angles, joint.light, joint.width});
    return before;
}

void SpreadTheOwnSteps(std::span<Kernel::JointState> joints, std::span<const JointBefore> before,
                       const Kernel::StepTime& time)
{
    for (std::size_t slot = 0; slot < joints.size() && slot < before.size(); ++slot)
    {
        Kernel::JointState& joint = joints[slot];
        Kernel::StepChange& change = joint.stepChange;
        const JointBefore& was = before[slot];
        if (!joint.alive || !was.alive)
        {
            change = {};
            continue;
        }
        const glm::vec3 placed = joint.position;
        for (glm::vec3::length_type axis = 0; axis < glm::vec3::length(); ++axis)
        {
            change.motion[axis] = placed[axis] - was.position[axis];
            joint.position[axis] = time.Spread(was.position[axis], placed[axis]); // 0x53c670
            change.turn[axis] = Kernel::TurnBetween(was.angles[axis], joint.angles[axis]);
            joint.angles[axis] = time.Spread(joint.angles[axis] - change.turn[axis], joint.angles[axis]); // 0x53c670
            change.fade[axis] = joint.light[axis] - was.light[axis];
            joint.light[axis] = time.Spread(was.light[axis], joint.light[axis]); // 0x53c670
        }
        change.growth = joint.width - was.width;
        joint.width = time.Spread(was.width, joint.width); // 0x53c670
        MoveTheHead(joint, joint.position - placed);
    }
}

void GoOnWithTheOwnSteps(std::span<Kernel::JointState> joints, const Kernel::StepTime& time)
{
    for (Kernel::JointState& joint : joints)
    {
        if (!joint.alive)
            continue;
        const Kernel::StepChange& change = joint.stepChange;
        glm::vec3 move{};
        for (glm::vec3::length_type axis = 0; axis < glm::vec3::length(); ++axis)
        {
            move[axis] = time.Rate(change.motion[axis]);                                             // 0x53c670
            joint.angles[axis] += time.Rate(change.turn[axis]);                                      // 0x53c670
            joint.light[axis] = Kernel::GoOnToZero(joint.light[axis], time.Rate(change.fade[axis])); // 0x53c670
        }
        joint.position += move;
        joint.width = Kernel::GoOnToZero(joint.width, time.Rate(change.growth)); // 0x53c670
        MoveTheHead(joint, move);
    }
}
} // namespace Client::Joints
