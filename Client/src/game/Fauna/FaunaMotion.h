#pragma once

#include "Fauna/FaunaObject.h"
#include "GameApi.h"

#include <cstddef>
#include <cstdint>
#include <span>

namespace Client::Kernel
{
class StepTime;
}
namespace Client::Models
{
struct Skeleton;
}
namespace Client::Fauna
{
struct FaunaStepContext;
[[nodiscard]] const Kernel::StepTime& FaunaTime(const FaunaStepContext& context);
[[nodiscard]] double FaunaHeight(const FaunaStepContext& context, float x, float y);
[[nodiscard]] float FaunaSine(float phase);
[[nodiscard]] double FaunaWave(float sine);
[[nodiscard]] GAME_API std::int32_t TurnFaunaAngle(std::int32_t from, std::int32_t target, std::int32_t step);
// ADR 0030: the same turn by a share of its whole degrees, which the angle keeps.
[[nodiscard]] GAME_API float TurnFaunaAngleAtTheRate(float from, std::int32_t target, float step);
GAME_API void SteerFauna(FaunaObject& object, std::size_t index, std::span<FaunaObject> pool,
                         const Kernel::StepTime& time);
GAME_API void SetFaunaAction(FaunaObject& object, const Models::Skeleton& skeleton, std::uint8_t action);
void AdvanceFaunaAnimation(FaunaObject& object, const Models::Skeleton& skeleton, float speed);
void FinalizeFauna(FaunaObject& object, const Kernel::StepTime& time);
} // namespace Client::Fauna
