#include "test_sixty_fps_support.h"

#include "Effects/ModelEffects.h"
#include "Kernel/LoopTiming.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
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
// ADR 0030: between two 40 ms marks the 60 FPS steps go on at the last step's speed, so a path that speeds up or slows
// down ends a few hundredths of its length away from the original's.
constexpr float TravelTolerance = 0.05f;

struct EffectLife
{
    std::optional<Instant> death;
    // Its position at each instant both paces share while it lives.
    std::vector<glm::vec3> shared;
    // Its longest step, where it was last seen alive and how far that is from where it was made.
    float topStep = 0.0f;
    glm::vec3 last{};
    float travel = 0.0f;
    // The steps from its first move to its last, and the ones of them it moved in.
    int movingSpan = 0;
    int moves = 0;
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
    const glm::vec3 made = effects.Effects()[*slot].transform.position;
    glm::vec3 last = made;
    int step = 0;
    std::optional<int> firstMove;
    life.death = run->RunUntil(
        [&run, &effects, &life, &last, &step, &firstMove, made, slot]()
        {
            ++step;
            const auto& effect = effects.Effects()[*slot];
            if (!effect.alive)
                return true;
            if (run->Now() % SharedInstant == Instant{})
                life.shared.push_back(effect.transform.position);
            if (effect.transform.position != last)
            {
                firstMove = firstMove.value_or(step);
                life.movingSpan = step - *firstMove + 1;
                ++life.moves;
            }
            life.topStep = std::max(life.topStep, glm::distance(effect.transform.position, last));
            last = effect.transform.position;
            life.last = last;
            life.travel = glm::distance(last, made);
            return false;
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
    // The original jumps once every 40 ms and the 60 FPS path goes on between the jumps with the last jump's speed: at
    // a shared instant they are at most one of the original's steps apart, and as its speed changes the path ends a
    // few hundredths of the way off.
    for (std::size_t sample = 0; sample < original.shared.size(); ++sample)
        EXPECT_LE(glm::distance(sixty.shared[sample], original.shared[sample]), original.topStep) << sample;
    EXPECT_LE(glm::distance(sixty.last, original.last), original.travel * TravelTolerance);
}

// At 25 it jumps once every 40 ms; at 60 it goes on in every step between the jumps.
TEST(SixtyFpsEffectsTest, AModelEffectMovesInEveryStep)
{
    const EffectLife sixty = PiercingAt(StepRate::Sixty);
    ASSERT_GT(sixty.moves, 1);
    EXPECT_EQ(sixty.moves, sixty.movingSpan);
}
} // namespace
