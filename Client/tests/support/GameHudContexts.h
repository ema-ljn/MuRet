#pragma once

#include "Audio/SoundId.h"
#include "Crt/CrtRandom.h"
#include "Kernel/ActorState.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/SpriteBatch.h"
#include "Ui/GameHudContext.h"

#include <optional>

namespace Client::Tests
{
// A GameHudContext over the world's own record, its hero's cells, its HUD and Crywolf's sand, as the game's draw
// builds it. Each test sets the rest.
inline Ui::GameHudContext HudContextOf(Kernel::WorldState& world, Crt::CrtRandom& random,
                                       std::optional<Audio::SoundId>& sound, Render::SpriteBatch& sprites,
                                       Render::Frame::ITextDrawer& text)
{
    Kernel::WorldRuntime& runtime = world.Runtime();
    Kernel::ActorState& hero = world.Hero();
    return Ui::GameHudContext{.world = world,
                              .random = random,
                              .ownRecordDepth = runtime.ownRecordDepth,
                              .cellXDepth = hero.cellXAccesses,
                              .cellYDepth = hero.cellYAccesses,
                              .hud = runtime.hud,
                              .crywolfSandOverlay = runtime.crywolf.sandOverlay,
                              .sound = sound,
                              .sprites = sprites,
                              .text = text};
}
} // namespace Client::Tests
