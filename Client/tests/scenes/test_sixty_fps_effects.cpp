#include "test_sixty_fps_support.h"

#include "Effects/ModelEffects.h"
#include "Kernel/LoopTiming.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

// ADR 0030: at 60 steps a second the effects live and travel the original pace's wall time.
namespace
{
using Client::Kernel::StepRate;
using Client::Tests::SixtyFps::Instant;
using Client::Tests::SixtyFps::OriginalStep;
using Client::Tests::SixtyFps::PaceRun;
using Client::Tests::SixtyFps::SharedInstant;
using namespace std::chrono_literals;

// Lorencia's free floor outside the safe zone (GameT16MapWalk).
constexpr std::uint8_t FieldX = 70;
constexpr std::uint8_t FieldY = 70;
constexpr std::uint8_t Lorencia = 0;
// 0x51c8e8: the 0x115 lives 10 steps and moves 60 a step, with no rand().
constexpr std::int16_t Piercing = 0x115;

struct EffectLife
{
    std::optional<Instant> death;
    // Its position at each instant both paces share while it lives.
    std::vector<glm::vec3> shared;
};

EffectLife PiercingAt(StepRate rate)
{
    const auto run = std::make_unique<PaceRun>(rate);
    run->Enter(Lorencia, FieldX, FieldY);
    if (::testing::Test::HasFatalFailure())
        return {};
    auto& effects = run->World().Map().effects;
    const auto slot = effects.CreatePiercingEffect({.type = Piercing, .position = run->Hero().position});
    EXPECT_TRUE(slot.has_value());
    if (!slot.has_value())
        return {};
    EffectLife life;
    life.death = run->RunUntil(
        [&run, &effects, &life, slot]()
        {
            const auto& effect = effects.Effects()[*slot];
            if (effect.alive && run->Now() % SharedInstant == Instant{})
                life.shared.push_back(effect.transform.position);
            return !effect.alive;
        },
        3s);
    return life;
}

TEST(SixtyFpsEffectsTest, AModelEffectLivesAndTravelsTheSame)
{
    const EffectLife original = PiercingAt(StepRate::Original);
    const EffectLife sixty = PiercingAt(StepRate::Sixty);
    ASSERT_TRUE(original.death.has_value());
    ASSERT_TRUE(sixty.death.has_value());
    EXPECT_LE(*sixty.death, *original.death + OriginalStep);
    EXPECT_GE(*sixty.death, *original.death - OriginalStep);
    ASSERT_FALSE(original.shared.empty());
    ASSERT_EQ(sixty.shared.size(), original.shared.size());
    for (std::size_t sample = 0; sample < original.shared.size(); ++sample)
        EXPECT_LT(glm::distance(sixty.shared[sample], original.shared[sample]), 1.0f) << sample;
}
} // namespace
