#include "Kernel/CharacterAppearance.h"
#include "Models/IModelLibrary.h"
#include "Actors/CharacterAnimation.h"

#include "Data/Models/Model.h"
#include "Models/Skeleton.h"
#include "Models/ModelId.h"
#include "Render/TextureSlot.h"
#include "Actors/PlayerActionSpeeds.h"
#include "Kernel/ActorState.h"
#include "Kernel/LoopTiming.h"
#include "Kernel/StepTime.h"
#include "support/PlayerActors.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace
{
class WalkingModels : public Client::Models::IModelLibrary
{
public:
    const Client::Data::Models::Model* Find(Client::Models::ModelId) const override
    {
        return nullptr;
    }
    const Client::Models::Skeleton* SkeletonOf(Client::Models::ModelId) const override
    {
        return &skeleton;
    }
    std::span<const Client::Render::TextureSlot> MeshTextures(Client::Models::ModelId) const override
    {
        return {};
    }
    Client::Models::Skeleton skeleton = Client::Tests::PlayerActionsSkeleton();
};
} // namespace

TEST(CharacterMotionAnimationTest, BetweenStepsUsesDurableSharedSpeedWithoutChangingTheResource)
{
    WalkingModels models;
    models.skeleton.actions[13] = {.repeats = true, .speed = 0.6f, .keyCount = 20};
    Client::Actors::CharacterAnimation animation;
    animation.body.action = 13;
    animation.body.frame = 1.0f;
    Client::Actors::PlayerActionSpeeds speeds;
    speeds.SetWalking(true);
    const auto slowed = Client::Actors::BodyBetweenSteps(animation, models, 0.5f, &speeds);
    EXPECT_FLOAT_EQ(slowed.frame, 1.0825f);
    EXPECT_FLOAT_EQ(animation.body.frame, 1.0f);
    EXPECT_FLOAT_EQ(models.skeleton.actions[13].speed, 0.6f);
    speeds.SetWalking(false);
    const auto running = Client::Actors::BodyBetweenSteps(animation, models, 0.5f, &speeds);
    EXPECT_FLOAT_EQ(running.frame, 1.165f);
}

// ADR 0030: at 60 the body's keys advance on the reference steps, and the draw poses it ahead by the step's phase.
TEST(CharacterMotionAnimationTest, AtSixtyTheBodyIsDrawnAheadByThePhase)
{
    Client::Models::Skeleton skeleton = Client::Tests::PlayerActionsSkeleton();
    skeleton.actions[13] = {.repeats = true, .speed = 0.6f, .keyCount = 20};
    Client::Kernel::ActorState actor;
    actor.animation.action = 13;
    actor.animation.frame = 1.0f;
    actor.bodyKeysPerStep = 0.6f;
    actor.bodyKeysAction = 13;
    Client::Kernel::StepTime sixty(Client::Kernel::StepRate::Sixty);
    sixty.Advance();
    sixty.Advance();
    EXPECT_FLOAT_EQ(Client::Actors::DrawnBody(actor, skeleton, sixty).frame, 1.5f);
    EXPECT_FLOAT_EQ(actor.animation.frame, 1.0f);
    for (int step = 2; step < 12; ++step)
        sixty.Advance();
    EXPECT_FLOAT_EQ(Client::Actors::DrawnBody(actor, skeleton, sixty).frame, 1.0f);
}

TEST(CharacterMotionAnimationTest, AtTheOriginalPaceTheBodyIsDrawnAsItIs)
{
    Client::Models::Skeleton skeleton = Client::Tests::PlayerActionsSkeleton();
    skeleton.actions[13] = {.repeats = true, .speed = 0.6f, .keyCount = 20};
    Client::Kernel::ActorState actor;
    actor.animation.action = 13;
    actor.animation.frame = 0.0f;
    actor.bodyKeysPerStep = 0.6f;
    actor.bodyKeysAction = 13;
    Client::Kernel::StepTime original(Client::Kernel::StepRate::Original);
    original.Advance();
    EXPECT_EQ(Client::Actors::DrawnBody(actor, skeleton, original).frame, 0.0f);
    // Without keys (a frozen body, or one of a single key), nothing is drawn ahead.
    Client::Kernel::StepTime sixty(Client::Kernel::StepRate::Sixty);
    sixty.Advance();
    actor.bodyKeysPerStep = 0.0f;
    EXPECT_EQ(Client::Actors::DrawnBody(actor, skeleton, sixty).frame, 0.0f);
}

// 0x50ba30
TEST(CharacterMotionAnimationTest, TheWingsRunFasterInThirtyAndThirtyOne)
{
    std::array<float, 256> expected;
    expected.fill(0.25f);
    expected[30] = 1.0f;
    expected[31] = 1.0f;

    for (std::size_t action = 0; action < expected.size(); ++action)
    {
        EXPECT_EQ(Client::Actors::WingKeysPerOriginalFrame(static_cast<std::uint8_t>(action)), expected[action])
            << action;
    }
}

TEST(CharacterMotionAnimationTest, AttachmentsAdvanceWingsAtTheRateOfTheBodyAction)
{
    WalkingModels models;
    models.skeleton.actions[0] = {.repeats = true, .speed = 0.8f, .keyCount = 20};
    Client::Kernel::CharacterAppearance appearance;
    appearance.wings = std::uint16_t{0x1a12};
    Client::Actors::CharacterAnimation animation;
    animation.body.action = 30;

    Client::Actors::StepCharacterAttachments(animation, appearance, models);
    Client::Actors::StepCharacterAttachments(animation, appearance, models);

    EXPECT_FLOAT_EQ(animation.wings.state.frame, 1.0f);
}
