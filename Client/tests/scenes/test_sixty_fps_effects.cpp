#include "test_sixty_fps_support.h"

#include "Effects/ModelEffects.h"
#include "Joints/FaunaJointCreation.h"
#include "Kernel/DrawTailState.h"
#include "Kernel/JointRequest.h"
#include "Kernel/LoopTiming.h"
#include "Particles/Particles.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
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

// Lorencia's free floor outside the safe zone (GameT16MapWalk).
constexpr std::uint8_t FieldX = 70;
constexpr std::uint8_t FieldY = 70;
constexpr std::uint8_t Lorencia = 0;
// 0x51c8e8: the 0x115 lives 10 steps and moves 60 a step, with no rand().
constexpr std::int16_t Piercing = 0x115;
// ADR 0030: between two 40 ms marks the 60 FPS steps go on at the last step's speed, so a path that speeds up or slows
// down ends a few hundredths of its length away from the original's.
constexpr float TravelTolerance = 0.05f;
// What a thing lives at most here.
constexpr Instant Lifetime = std::chrono::seconds{6};
// The kill beam starts away from the hero and turns back to it (test_kill_beam_joints).
constexpr glm::vec3 KillBeamStart{300.0f, 0.0f, 0.0f};
constexpr float KillBeamWidth = 20.0f;
// The spark goes a tenth of the way to its center each step.
constexpr glm::vec3 SparkReach{300.0f, 0.0f, 0.0f};

// What a test sees of a living thing in one step.
struct Seen
{
    glm::vec3 position{};
    glm::vec3 light{};
    std::int32_t tail = 0;
};

// One counter of the steps from a thing's first change to its last, and of the ones of them it changed in.
struct Changes
{
    int span = 0;
    int count = 0;
    std::optional<int> first;

    void Add(int step, bool changed)
    {
        if (!changed)
            return;
        first = first.value_or(step);
        span = step - *first + 1;
        ++count;
    }
};

struct Life
{
    std::optional<Instant> death;
    // What it was at each instant both paces share while it lives.
    std::vector<Seen> shared;
    // Its longest step, where it was last seen alive and the length of its path there.
    float topStep = 0.0f;
    glm::vec3 last{};
    float path = 0.0f;
    Changes moves;
    Changes fades;
};

using Create = std::function<std::optional<std::size_t>(PaceRun&)>;
using Read = std::function<std::optional<Seen>(PaceRun&, std::size_t)>;

// Makes one thing in the T16 world at `rate` and follows it until it dies.
Life Follow(StepRate rate, const Create& create, const Read& read)
{
    const auto run = std::make_unique<PaceRun>(rate);
    run->Enter(Lorencia, FieldX, FieldY);
    if (::testing::Test::HasFatalFailure())
        return {};
    const auto slot = create(*run);
    EXPECT_TRUE(slot.has_value());
    if (!slot.has_value())
        return {};
    Life life;
    Seen last = read(*run, *slot).value_or(Seen{});
    int step = 0;
    life.death = run->RunUntil(
        [&]()
        {
            ++step;
            const std::optional<Seen> seen = read(*run, *slot);
            if (!seen.has_value())
                return true;
            if (run->Now() % SharedInstant == Instant{})
                life.shared.push_back(*seen);
            const float stepLength = glm::distance(seen->position, last.position);
            life.moves.Add(step, seen->position != last.position);
            life.fades.Add(step, seen->light != last.light);
            life.topStep = std::max(life.topStep, stepLength);
            life.path += stepLength;
            last = *seen;
            life.last = seen->position;
            return false;
        },
        Lifetime);
    return life;
}

// The original jumps once every 40 ms and the 60 FPS path goes on between the jumps with the last jump's speed: at a
// shared instant they are at most one of the original's steps apart, and as its speed or heading changes the path ends
// a few hundredths of its length off. Both die within one original step.
void ExpectTheSameLife(const Life& original, const Life& sixty)
{
    ASSERT_TRUE(original.death.has_value());
    ASSERT_TRUE(sixty.death.has_value());
    EXPECT_LE(*sixty.death, *original.death + OriginalStep);
    EXPECT_GE(*sixty.death, *original.death - OriginalStep);
    ASSERT_FALSE(original.shared.empty());
    ASSERT_EQ(sixty.shared.size(), original.shared.size());
    for (std::size_t sample = 0; sample < original.shared.size(); ++sample)
        EXPECT_LE(glm::distance(sixty.shared[sample].position, original.shared[sample].position), original.topStep)
            << sample;
    EXPECT_LE(glm::distance(sixty.last, original.last), original.path * TravelTolerance);
}

std::optional<std::size_t> CreatePiercing(PaceRun& run)
{
    return run.World().Map().effects.CreatePiercingEffect({.type = Piercing, .position = run.Hero().position});
}

std::optional<Seen> ReadEffect(PaceRun& run, std::size_t slot)
{
    const Client::Effects::ModelEffect& effect = run.World().Map().effects.Effects()[slot];
    if (!effect.alive)
        return std::nullopt;
    return Seen{.position = effect.transform.position, .light = effect.light};
}

// 0x505169: the killer's 618/0, owned by the hero, which turns away from it and comes back.
std::optional<std::size_t> CreateKillBeam(PaceRun& run)
{
    glm::vec3 from = run.Hero().position + KillBeamStart;
    glm::vec3 to = from;
    glm::vec3 angles{};
    const Client::Kernel::JointRequest request{.type = Client::Joints::KillBeamJoint,
                                               .firstPosition = from,
                                               .secondPosition = to,
                                               .angles = angles,
                                               .subtype = 0,
                                               .ownerContext = &run.Hero(),
                                               .scale = KillBeamWidth,
                                               .key = -1,
                                               .skill = 0,
                                               .skillSerial = 0,
                                               .target = -1};
    const auto created = Client::Joints::CreateFaunaJoint(run.World().DrawTail().joints, request, run.Random());
    EXPECT_TRUE(created.HasValue()) << created.Error();
    return created.HasValue() ? created.Value() : std::nullopt;
}

std::optional<Seen> ReadJoint(PaceRun& run, std::size_t slot)
{
    const Client::Kernel::JointState& joint = run.World().DrawTail().joints[slot];
    if (!joint.alive)
        return std::nullopt;
    return Seen{.position = joint.position, .light = joint.light, .tail = joint.count};
}

// 0x54061d: the piercing spark 5c6/2 with no owner bone left, which lives its last five steps toward its center.
std::optional<std::size_t> CreateSpark(PaceRun& run)
{
    const glm::vec3 from = run.Hero().position;
    return run.World().Particles().CreatePiercingSpark(from, 1.0f, {}, from + SparkReach);
}

std::optional<Seen> ReadParticle(PaceRun& run, std::size_t slot)
{
    const Client::Particles::Particle& particle = run.World().Particles().All()[slot];
    if (!particle.alive)
        return std::nullopt;
    return Seen{.position = particle.position, .light = particle.light};
}

TEST(SixtyFpsEffectsTest, AModelEffectLivesAndTravelsTheSame)
{
    const Life original = Follow(StepRate::Original, &CreatePiercing, &ReadEffect);
    const Life sixty = Follow(StepRate::Sixty, &CreatePiercing, &ReadEffect);
    ExpectTheSameLife(original, sixty);
}

// At 25 it jumps once every 40 ms; at 60 it goes on in every step between the jumps.
TEST(SixtyFpsEffectsTest, AModelEffectMovesInEveryStep)
{
    const Life sixty = Follow(StepRate::Sixty, &CreatePiercing, &ReadEffect);
    ASSERT_GT(sixty.moves.count, 1);
    EXPECT_EQ(sixty.moves.count, sixty.moves.span);
}

// The joint's own step, with its tail's new point, runs on the 40 ms marks: its tail spans the same time.
TEST(SixtyFpsEffectsTest, AJointLivesTravelsAndKeepsItsTailTheSame)
{
    const Life original = Follow(StepRate::Original, &CreateKillBeam, &ReadJoint);
    const Life sixty = Follow(StepRate::Sixty, &CreateKillBeam, &ReadJoint);
    ExpectTheSameLife(original, sixty);
    ASSERT_EQ(sixty.shared.size(), original.shared.size());
    for (std::size_t sample = 0; sample < original.shared.size(); ++sample)
        EXPECT_EQ(sixty.shared[sample].tail, original.shared[sample].tail) << sample;
}

TEST(SixtyFpsEffectsTest, AJointMovesInEveryStep)
{
    const Life sixty = Follow(StepRate::Sixty, &CreateKillBeam, &ReadJoint);
    ASSERT_GT(sixty.moves.count, 1);
    EXPECT_EQ(sixty.moves.count, sixty.moves.span);
}

TEST(SixtyFpsEffectsTest, AParticleLivesAndTravelsTheSame)
{
    const Life original = Follow(StepRate::Original, &CreateSpark, &ReadParticle);
    const Life sixty = Follow(StepRate::Sixty, &CreateSpark, &ReadParticle);
    ASSERT_TRUE(original.death.has_value());
    ASSERT_TRUE(sixty.death.has_value());
    EXPECT_LE(*sixty.death, *original.death + OriginalStep);
    EXPECT_GE(*sixty.death, *original.death - OriginalStep);
    EXPECT_LE(glm::distance(sixty.last, original.last), original.topStep);
}

// The drawn frames the map objects counted (0x6046be) in a second; the counter goes from 1 to 41 and starts again.
std::int32_t MapObjectFramesInASecond(StepRate rate)
{
    constexpr std::int32_t CounterValues = 41;
    const auto run = std::make_unique<PaceRun>(rate);
    run->Enter(Lorencia, FieldX, FieldY);
    if (::testing::Test::HasFatalFailure())
        return -1;
    const std::int32_t& counter = run->World().States().worldObjects.drawCounter;
    std::int32_t last = counter;
    std::int32_t frames = 0;
    run->beforeEachStep = [&counter, &last, &frames]()
    {
        frames += (counter - last + CounterValues) % CounterValues;
        last = counter;
    };
    run->RunFor(std::chrono::seconds{1});
    return frames + ((counter - last + CounterValues) % CounterValues);
}

// What 0x602ed0 emits, sounds and draws from rand() for the map objects goes on the original's drawn frames, 21 or 22 a
// second, at either pace; the draws between them show the last one's sprites.
TEST(SixtyFpsEffectsTest, TheMapObjectsKeepTheOriginalsFramesPerSecond)
{
    const std::int32_t original = MapObjectFramesInASecond(StepRate::Original);
    const std::int32_t sixty = MapObjectFramesInASecond(StepRate::Sixty);
    EXPECT_GE(original, 21);
    EXPECT_LE(original, 22);
    EXPECT_NEAR(sixty, original, 1);
}

// Its light fades and its position moves in every step at 60.
TEST(SixtyFpsEffectsTest, AParticleMovesAndFadesInEveryStep)
{
    const Life sixty = Follow(StepRate::Sixty, &CreateSpark, &ReadParticle);
    ASSERT_GT(sixty.moves.count, 1);
    EXPECT_EQ(sixty.moves.count, sixty.moves.span);
    ASSERT_GT(sixty.fades.count, 1);
    EXPECT_EQ(sixty.fades.count, sixty.fades.span);
}
} // namespace
