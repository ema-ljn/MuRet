#pragma once

#include "Core/Expected.h"
#include "Effects/ModelEffects.h"
#include "GameApi.h"
#include "Kernel/StepTime.h"
#include "Models/Pose.h"
#include "Models/Skeleton.h"

#include <glm/ext/vector_float3.hpp>

#include <string>
#include <utility>

// ADR 0030: a model effect's step at the world's pace. Its own step (0x5208a0 and its tail 0x52cb98) runs on the
// original's 40 ms marks, so its life, its rand() draws and what it creates keep the original's time; what that step
// moved, turned, grew, faded and animated spreads over every step, as far as one step goes.
namespace Client::Effects
{
// The effect as its own step found it.
struct ModelEffectBefore
{
    glm::vec3 position{};
    glm::vec3 angles{};
    float scale = 0.0f;
    float alpha = 0.0f;
    Models::AnimationState animation;
};

[[nodiscard]] GAME_API ModelEffectBefore BeforeTheOwnStep(const ModelEffect& effect);
// After the own step: the effect keeps this step's share of what it changed, and remembers the whole change for the
// steps up to the next mark. At 25 it keeps the step's values as they are.
GAME_API void SpreadTheOwnStep(ModelEffect& effect, const ModelEffectBefore& before, const Kernel::StepTime& time);
// Between two marks: the effect goes on with this step's share of the last change; its frame advances by `skeleton`'s
// action.
GAME_API void GoOnWithTheOwnStep(ModelEffect& effect, const Models::Skeleton* skeleton, const Kernel::StepTime& time);

template <typename OwnStep>
Core::Expected<void, std::string> StepAtTheWorldsPace(ModelEffect& effect, const Models::Skeleton* skeleton,
                                                      const Kernel::StepTime& time, OwnStep&& ownStep)
{
    if (!time.ReferenceStep()) // 0x52d220
    {
        GoOnWithTheOwnStep(effect, skeleton, time);
        return {};
    }
    const ModelEffectBefore before = BeforeTheOwnStep(effect);
    auto stepped = std::forward<OwnStep>(ownStep)();
    if (stepped.HasValue())
        SpreadTheOwnStep(effect, before, time);
    return stepped;
}
} // namespace Client::Effects
