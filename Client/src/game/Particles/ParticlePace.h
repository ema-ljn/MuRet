#pragma once

#include "GameApi.h"
#include "Kernel/StepTime.h"
#include "Particles/Particles.h"

#include <glm/ext/vector_float3.hpp>

#include <span>
#include <utility>
#include <vector>

// ADR 0030: the particles' step (0x5446e0) at the world's pace. Each particle's own step runs on the original's 40 ms
// marks, so its life, its rand() draws and what it creates are the original's; what that step moved, turned, faded,
// grew and spun spreads over every step.
namespace Client::Particles
{
// A particle as its own step found it.
struct ParticleBefore
{
    bool alive = false;
    glm::vec3 position{};
    glm::vec3 angles{};
    glm::vec3 light{};
    float scale = 0.0f;
    float rotation = 0.0f;
};

[[nodiscard]] GAME_API std::vector<ParticleBefore> BeforeTheOwnSteps(std::span<const Particle> particles);
// After the own steps: each particle keeps this step's share of what it changed and remembers the whole change. At 25
// it keeps the step's values as they are.
GAME_API void SpreadTheOwnSteps(std::span<Particle> particles, std::span<const ParticleBefore> before,
                                const Kernel::StepTime& time);
// Between two marks: each particle goes on with this step's share of its last change.
GAME_API void GoOnWithTheOwnSteps(std::span<Particle> particles, const Kernel::StepTime& time);

template <typename OwnSteps>
auto StepParticlesAtTheWorldsPace(std::span<Particle> particles, const Kernel::StepTime& time,
                                  OwnSteps&& ownSteps) -> decltype(std::forward<OwnSteps>(ownSteps)())
{
    if (!time.ReferenceStep()) // 0x5446e0
    {
        GoOnWithTheOwnSteps(particles, time);
        return {};
    }
    const std::vector<ParticleBefore> before = BeforeTheOwnSteps(particles);
    auto stepped = std::forward<OwnSteps>(ownSteps)();
    if (stepped.HasValue())
        SpreadTheOwnSteps(particles, before, time);
    return stepped;
}
} // namespace Client::Particles
