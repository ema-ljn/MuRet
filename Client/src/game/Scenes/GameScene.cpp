#include "Scenes/GameScene.h"
#include "Scenes/GameStages.h"
#include "Scenes/GameStepStages.h"
#include "Scenes/FrameScript.h"
#include "Maps/MapId.h"
#include "Crt/CrtRandom.h"
#include "Math/X87.h"
#include "Models/IModelLibrary.h"
#include "Hud/MapBanner.h"
#include "CastleSiege/SiegeBattleUi.h"
#include "Movement/GameMovementState.h"
#include "Sound/MonsterSounds.h"
#include "Assets/MonsterModelTable.h"
#include "Audio/Playback.h"
#include "Effects/ArrowEffects.h"
#include "Effects/SiegeStoneEffects.h"
#include "Effects/SiegeGateEffects.h"
#include "Scenes/GameSceneFrameProjection.h"
#include "Actors/ActorPickingBox.h"
#include "Tables/GateTable.h"
#include "Tables/SkillTable.h"
#include "Tables/TextTable.h"
#include "Math/HalfLifeMath.h"
#include "Models/Pose.h"
#include "Terrain/DynamicWorldLight.h"
#include "Kernel/CameraTour.h"
#include "Events/EventsState.h"
#include "Events/In/EventPackets.h"
#include "Events/ObjectCollapse.h"
#include "Actors/Drawing/PosePublishing.h"
#include "Kernel/PoseBuffer.h"
#include "Items/InventoryMoves.h"
#include "FrontEnd/SelectionState.h"
#include "Effects/GameParticles.h"
#include "Kernel/DrawTailState.h"
#include "Joints/FaunaJointCreation.h"
#include "Fauna/FaunaEffects.h"
#include "Chat/GameChat.h"
#include "Items/GameFloorItems.h"
#include "Actors/Drawing/GameItemRenderState.h"
#include "Actors/Drawing/GameItemSpecialDrawing.h"
#include "Chat/GameMessages.h"
#include "Kernel/GameProjection.h"
#include "Hud/GameUi.h"
#include "Social/PersonalShopTitles.h"
#include "MapScripts/Icarus/IcarusObjectStep.h"
#include "MapScripts/Kalima/KalimaObjectStep.h"
#include "Effects/GameModelEffects.h"
#include "WorldObjects/WorldObjectsState.h"

#include "Session/ModuleStates.h"
#include "Session/ServerSession.h"
#include "FrontEnd/SessionState.h"
#include "Core/Expected.h"
#include "Core/PixelPoint.h"
#include "Core/PixelSize.h"
#include "Tables/ItemTable.h"
#include "Data/Terrain/TerrainAttributes.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Input/InputState.h"
#include "Models/Cloth.h"
#include "Models/LogicalAccess.h"
#include "Models/ModelTextureSlots.h"
#include "Render/ModelBatch.h"
#include "Render/ModelFog.h"
#include "Render/Pass3D.h"
#include "Actors/ActorName.h"
#include "Kernel/ActorState.h"
#include "Events/Crywolf/CameraTour.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Actors/CharacterStep.h"
#include "Chat/ChatBubbles.h"
#include "Pets/DarkSpirit.h"
#include "Actors/Drawing/GameCharacters.h"
#include "Pets/HelperTable.h"
#include "Effects/HighModelEffects.h"
#include "Assets/ModelTextureTable.h"
#include "Render/Frame/SceneCanvas.h"
#include "Scenes/SceneContext.h"
#include "Skills/SkillDelays.h"
#include "Kernel/SceneId.h"
#include "Hud/Slides.h"
#include "Camera/TerrainPolygonFrame.h"
#include "Assets/TerrainTiles.h"
#include "Kernel/TradeState.h"
#include "Kernel/WorldRuntime.h"
#include "Npc/NpcWindowState.h"
#include "Npc/NpcWindows.h"
#include "Weather/WeatherState.h"
#include "Assets/WorldModels.h"
#include "WorldObjects/WorldObjectsDrawing.h"
#include "Effects/GroundEffectDrawing.h"
#include "Kernel/WorldState.h"
#include "Ui/ChatInput.h"
#include "Ui/ChatLog.h"
#include "Ui/Dialogs.h"
#include "Ui/GameText.h"
#include "Ui/MessageArea.h"
#include "Ui/FriendModel.h"
#include "Ui/GameCursor.h"
#include "Ui/GameUiState.h"
#include "Ui/LetterModel.h"
#include "Ui/OldWindows.h"
#include "Ui/PanelRegistry.h"
#include "Ui/Widget.h"
#include "Camera/GameCamera.h"
#include "Terrain/GroundMarks.h"
#include "Kernel/KalimaWater.h"
#include "Terrain/SphereFrustum.h"
#include "Terrain/TerrainCells.h"
#include "Terrain/TerrainCulling.h"
#include "MapScripts/CastleSiege/CastleSiegeObjectStep.h"
#include "Events/ChaosCastle/ChaosCastle.h"
#include "MapScripts/Crywolf/CrywolfWater.h"
#include "Events/EventMapObjectStep.h"
#include "Terrain/TerrainHeight.h"
#include "MapScripts/Tarkan/TarkanObjectStep.h"
#include "Terrain/TerrainPickingSegment.h"
#include "Kernel/WorldObject.h"
#include "Kernel/ObjectPass.h"
#include "Terrain/WorldTerrain.h"
#include "Audio/SoundId.h"
#include "Kernel/JointRequest.h"
#include "Chat/ChatRuntime.h"
#include "Actors/FullSetScan.h"
#include "Kernel/GuildDirectory.h"

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <functional>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <ratio>
#include <span>
#include <string>
#include <vector>

namespace Client::Scenes
{
namespace
{
// 0x636838: the game camera's yaw on the first step, 0xc2340000.
constexpr float EntryYaw = -45.0f;
// 0x4b321c: the FD_CLOSE's message (0x76bd560, text 3).
constexpr std::size_t DisconnectedText = 3;
// 0x635b3d and 0x63726f: on map 6 the camera and the trapezoid point compare the hero's name.
constexpr std::int32_t NamedCameraMap = 6;
// 0x6372e0..0x6372f1: the point of the "webzen" branch (0x45c80000 and 0x4670a000) with the hero's z.
constexpr float SpectatorTargetX = 6400.0f;
constexpr float SpectatorTargetY = 15400.0f;
// 0x5fc33e: map 7 has no grass pass (its water goes with 0x5fa4b0, Terrain::DrawTerrainCell).
constexpr std::int32_t AnimatedWaterMap = 7;
// 0x6374bb
constexpr std::int32_t WithoutTerrainMap = 10;
// 0x5f8928..0x5f8947: 0x6c9d58, the grass pass, stays at 0 on maps 18 to 23 and on 30.
constexpr std::int32_t FirstWithoutGrassMap = 18;
constexpr std::int32_t LastWithoutGrassMap = 23;
// 0x63741d: on map 30 the draw sets or removes the fog (0x42b0a0).
constexpr std::int32_t CastleMap = Maps::CastleSiegeMap;
// 0x42b0a0 with the color 0x63746b..0x63747a builds on the stack, (0, 0, 0): glFogf(GL_FOG_MODE, GL_LINEAR), from
// 2000 (0x44fa0000) to 2700 (0x4528c000).
constexpr Render::ModelFog CastleSiegeFog{.color = glm::vec3(0.0f), .start = 2000.0f, .end = 2700.0f};
// 0x425070: 33 shares with 54 the object cases of 0x4250f0.
using Maps::AidaMap;
// 0x43ff10: Land of Trials, with its cases at 0x43ffc0, 0x4401e0 and 0x4403b0.
using Maps::LandOfTrialsMap;
// 0x4303c0: Crywolf, with its cases at 0x4303e0, 0x430510 and 0x4306a0 and its water's bubbles (0x5fa695).
using Maps::CrywolfMap;
// The reference maps, the only ones with the object cases in the game (0x6046a0 and 0x604ab0).
using Maps::LorenciaMap;
using Maps::LostTowerMap;
// The Arena (World7): its cases in 0x604ab0 (0x6054fd) and 0x602ed0 (0x6039cb).
using Maps::ArenaMap;
// 0x620486..0x6204b0: the 640 × 480 mouse goes back to the screen with · W / 640 and · H / 480, in integers.
constexpr std::int64_t Width640 = 640;
constexpr std::int64_t Height480 = 480;
// 0x6ba070: what 0x637355 multiplies the world width by for 0x5fbb00's first argument.
constexpr float WorldWidthFactor = 0.0015625f;

using Math::F32;

// 0x63741d..0x637466 and 0x6375ea..0x63763a: map 30 (0x6c9dd0) and the published hero (0x743a170) in
// MapScripts::CastleSiege::InTheCastleSiegeFog's rectangle. Each read rereads both.
bool HeroInTheCastleSiegeFog(const Kernel::WorldState& world)
{
    return world.Runtime().map == CastleMap && MapScripts::CastleSiege::InTheCastleSiegeFog(world.Hero().position);
}

// 0x5f8928..0x5f8947: 0x6c9d58, which 0x5f87b0 turns on outside maps 18 to 23 and 30.
bool HasTheGrassPass(std::int32_t map)
{
    return !(map >= FirstWithoutGrassMap && map <= LastWithoutGrassMap) && map != CastleMap;
}

// 0x635c54..0x635d7f: the hero's server cell through the protection table, Y (+0x420) and then X (+0x41c), each in
// an access that closes (0x412890), and the attribute of 0x5f8290(X, Y).
std::uint8_t HeroCellAttribute(Kernel::ActorState& hero, const Data::Terrain::TerrainAttributes& attributes,
                               Crt::CrtRandom& random)
{
    const Actors::LogicalCell cell = Actors::ReadLogicalCell(hero, random);
    // 0x635f14..0x635fe3: the word of 0x7d0d348, whose low byte the camera looks at.
    return static_cast<std::uint8_t>(attributes.cells[Data::Terrain::CellIndex(cell.x, cell.y)]);
}
} // namespace

GameScene::GameScene(const SceneContext& context, Session::ServerSession* session, const Models::IModelLibrary* models,
                     const Tables::ItemTable* items, const Models::ModelTextureSlots* gameSlots,
                     const Tables::GateTable* gates, const Tables::SkillTable* skills, const Tables::TextTable* texts,
                     GameChatTables chat)
    : m_frame(std::make_unique<GameFrame>(context, session, models, items, gameSlots, gates, skills, texts, chat))
{
}

GameScene::~GameScene() = default;

Core::Expected<void, std::string> GameScene::Enter()
{
    if (m_frame->context.world == nullptr || m_frame->context.cloth == nullptr)
    {
        return Core::Unexpected(std::string("el juego no entra sin el WorldState y el rand() de la CRT: el contador "
                                            "de la espera vive ahí y sus cierres gastan rand()"));
    }
    if (m_frame->context.states == nullptr)
    {
        return Core::Unexpected(std::string("the game does not enter without the modules' states"));
    }
    m_frame->firstStep = true;
    m_frame->holdFrame = true;
    // Outside scene 5, 0x4eb620 does not lower the waits. Its first frame in 5 takes the ms since the previous scene's
    // last (0x4eb746 writes 0x5767b7c in all); MuRet starts with 0 (07, Q-C1238).
    m_frame->frameStarts = true;
    m_frame->lastFrameStart.reset();
    m_frame->groundEffects.Reset();
    auto& textureTable = LoadedFaunaModels(*m_frame).TextureTable();
    textureTable.Bind(m_frame->context.textures);
    if (m_frame->gameSlots != nullptr)
    {
        textureTable.Seed(*m_frame->gameSlots, m_frame->models);
    }
    m_frame->tiles.BindTextureTable(textureTable);
    // The original uploads them in the load (0x61ccb0) and in the login (0x61c7c0) and does not release them; MuRet,
    // with each scene.
    if (auto loaded = m_frame->windowTextures.Load(m_frame->context.dataRoot); !loaded.HasValue())
        return loaded;
    return m_frame->sandTextures.Load(m_frame->context.dataRoot);
}

std::optional<Core::PixelPoint> TakeTheCursorRequests(Kernel::WorldRuntime& runtime, std::int32_t mouseX,
                                                      std::int32_t mouseY, Core::PixelSize screen)
{
    std::optional<Core::PixelPoint> warp;
    const bool talked = std::exchange(runtime.npcWindows.cursorWarpRequested, false);
    const bool traded = std::exchange(runtime.trade.cursorMoveRequested, std::uint8_t{0}) != 0;
    if (talked || traded)
        warp = Npc::NpcTalkCursorWarp(mouseX, mouseY, screen.width, screen.height);
    if (const std::optional<Core::PixelPoint> left = std::exchange(runtime.movement.cursorWarpRequest, std::nullopt))
        warp = left;
    return warp;
}

// The game's step as GameStepStages lists it (GameStepStages.cpp). A step cut leaves the scene in Failure without the
// cloth; after a cut, of the step or the draw, nothing.
void GameScene::Step(const Input::InputState& input)
{
    m_frame->projectingFrame = false;
    if (m_frame->failure)
    {
        return;
    }
    // The steps the draw's camera counts (#307), which no stage reads.
    m_frame->cameraFrames.Step();
    m_frame->input = &input;
    if (auto stepped = RunTheStages(GameStepStages(), *m_frame); !stepped.HasValue())
        m_frame->failure = stepped.Error();
    m_frame->input = nullptr;
}

Core::Expected<void, std::string> FollowTheLostConnection(GameFrame& frame)
{
    if (frame.session == nullptr || frame.context.world == nullptr ||
        frame.session->State() != FrontEnd::SessionState::Failed)
        return {};
    Kernel::WorldRuntime& runtime = frame.context.world->Runtime();
    if (!frame.connectionLost)
    {
        frame.connectionLost = true;
        frame.context.log.Info("la conexión con el GameServer está cerrada: se abre la ventana {:#04x}",
                               Ui::DisconnectDialog);
        if (frame.session->Failure() == FrontEnd::SessionFailure::GameServerLost)
        {
            const std::optional<std::string_view> text = Ui::TextAt(frame.texts, DisconnectedText);
            if (!text)
                return Core::Unexpected(std::format("0x4b3226: falta el texto {} de Text.bmd", DisconnectedText));
            if (frame.context.textMeasure == nullptr)
                return Core::Unexpected(std::string("0x4b3226: falta el medidor de los textos (0x555190)"));
            if (auto added = Chat::AddGameMessage(runtime, *frame.context.textMeasure, frame.screen, {}, *text,
                                                  Ui::SystemMessage);
                !added.HasValue())
                return added;
        }
    }
    Ui::PushDialog(runtime.dialogs, Ui::DisconnectDialog);
    return {};
}

Core::Expected<void, std::string> StepEntry(GameFrame& frame)
{
    // 0x636838: only the first step of scene 5 writes the yaw, without resetting the other globals.
    if (frame.firstStep)
    {
        if (frame.context.camera != nullptr)
            frame.context.camera->yaw = EntryYaw;
        frame.firstStep = false;
        // 0x636843..0x6368f4: the text fields (0x553570(1)), the chat field closed (0x6c8e68), 0x77f3b69 at 0, the two
        // Tab fields (0x6c8e6c; 0x6c8e70, 0x6c8e78 and 0x6c8e7c belong to the input without EDIT), 120 empty entries,
        // the login's EDIT empty and hidden (0x469420 and 0x469450(3), which MuRet does not have in the game), the chat
        // input (0x469320), the focus to the game window, the record empty (the vtable + 0x2c, 0x478d10) and the filter
        // too (0x45db50).
        if (frame.context.world != nullptr)
        {
            Kernel::WorldRuntime& runtime = frame.context.world->Runtime();
            Ui::ChatInputState& input = runtime.chatInput;
            Ui::ResetTheTextBuffers(input, true);
            runtime.ui.chatOpen = false;
            input.otherInput = false;
            input.fieldCount = Ui::ChatFieldCount;
            if (auto emptied = Chat::AddTheEmptyMessages(runtime, frame.context.textMeasure); !emptied.HasValue())
                return emptied;
            Ui::ResetTheChatInput(input, &runtime.ui.focusedList);
            input.focus = Ui::ChatFocus::Game;
            Ui::ClearTheLog(runtime.chat.log, runtime.ui.chatModes);
            Ui::ClearTheChatFilter(runtime.chat.log);
            // 0x6368f9..0x636915: the old windows (0x48ea50), the friends (0x49bac0) and the letters (0x49f260: the
            // list and, with 0x4a0560, the copies of 0x4a03c0).
            Ui::ResetTheOldWindows(runtime.oldWindows, runtime.ui.pressedButton);
            Ui::ClearTheFriends(runtime.oldWindows.friendModel);
            Ui::ClearTheLetters(runtime.oldWindows.letterModel);
            // 0x636920: 0x46b010, the queues of the Slide.bmd banner, its timer 0x3eb and 0x46b0e0 (the own record and
            // a Slide.bmd text, with their rand() calls).
            const std::uint32_t now = SystemTimeOf(frame);
            if (frame.context.cloth != nullptr)
                Hud::StartTheSlides(*frame.context.world, frame.context.cloth->random, now);
            // 0x636925..0x63692b: 0x65dc00, the map name banner off and without a map.
            Hud::ResetTheMapBanner(runtime.hud.mapBanner, now);
            // 0x636935: the guild table (0x447ae0). F1 00 (0x4c1e54) and the character list (0x4c1f14) also empty it,
            // but before there is a world: entering the game leaves the same.
            Kernel::ResetTheGuildTable(runtime.guildDirectory);
        }
    }
    if (frame.sent || frame.session == nullptr)
    {
        return {};
    }
    frame.sent = true;
    frame.session->EnterWorld();
    return {};
}

void GameScene::PrepareFrame()
{
    m_frame->holdFrame = true;
    if (m_frame->context.world == nullptr || m_frame->context.cloth == nullptr || m_frame->context.states == nullptr)
    {
        return;
    }
    ObserveMapLoad(*m_frame);
    Kernel::WorldRuntime& runtime = m_frame->context.world->Runtime();
    // 0x6371a6: without the world loaded it returns 0 without reading the counter.
    if (!runtime.drawingEnabled)
    {
        return;
    }
    std::int32_t counter = 0;
    {
        // 0x6371b7..0x637229: it reads it with an access that closes (0x40b800) even if it then does not draw.
        const Models::LogicalAccess access(runtime.movement.warpDepth, m_frame->context.cloth->random,
                                           Models::SmallLogicalCloseRandoms);
        counter = runtime.movement.warpCounter;
    }
    // 0x63722e: cmp esi, 0x1e and jle, signed.
    m_frame->holdFrame = counter > Kernel::WaitDrawThreshold;
}

void GameScene::Render(Render::Frame::SceneCanvas& canvas, float /*alpha*/)
{
    if (m_frame->failure || m_frame->holdFrame || m_frame->context.world == nullptr ||
        m_frame->context.cloth == nullptr || m_frame->context.states == nullptr)
    {
        return;
    }
    const auto drawn = DrawTheFrame(*m_frame, canvas);
    if (!drawn.HasValue())
    {
        m_frame->failure = drawn.Error();
    }
}

Core::Expected<void, std::string> DrawTheFrame(GameFrame& frame, Render::Frame::SceneCanvas& canvas)
{
    Kernel::WorldRuntime& runtime = frame.context.world->Runtime();
    const Terrain::WorldTerrain& terrain = MapTerrain(frame);
    const int frames = frame.cameraFrames.FramesAtDraw(OriginalFramePaceOf(frame.context.pacing));
    if (frames > 0)
        frame.frameStarts = true;
    frame.framePoseCarry = &frame.context.world->PoseCarry();
    frame.frameSprites = &frame.sprites;
    PrepareDrawProjection(frame, frames);
    if (frames == 0)
    {
        frame.projectedPoseCarry = frame.context.world->PoseCarry();
        frame.framePoseCarry = &frame.projectedPoseCarry;
        frame.projectedSprites.Clear();
        frame.frameSprites = &frame.projectedSprites;
    }
    if (frames == 0)
    {
        // The original publishes at 0x639482, in the orchestrator, before the scene dispatch. An intermediate frame
        // only queries its clock's value on the projected copy.
        const float worldClock =
            static_cast<float>(std::chrono::duration<double, std::milli>(canvas.frameClock).count());
        Actors::Drawing::UpdateGameItemGlowPulse(FrameItemRender(frame), worldClock);
    }
    if (!terrain.mapping || !terrain.heights || !terrain.attributes || !terrain.lighting)
    {
        return Core::Unexpected("0x6371a0: el " + MapText(runtime.map) + " no está cargado (0x61a560)");
    }
    if (auto uploaded = UploadTheTiles(frame, static_cast<std::uint8_t>(runtime.map)); !uploaded.HasValue())
    {
        return uploaded;
    }
    // 0x63723a: 0x7d368a0, 0x620db0's fog, at 0: Begin turns it off on each pass (ModelBatch::Begin). 0x637241:
    // 0x635ae0.
    const Render::Camera3D camera = CameraOfTheFrame(frame, canvas, frames);
    frame.drawnCamera = camera;
    frame.screen = canvas.screen;
    // 0x63726f..0x637337: on map 6 with "webzen" in the name (0x576960; the "webzen2" search changes nothing, Q-C152),
    // the fixed point (6400, 15400) with the hero's z; otherwise, 0x44dc60's and, with the camera tour running
    // (0x637324, 0x4033d0), its position (0x4034b0), like this frame's camera.
    const Camera::GameCameraInput& cameraInput = CameraInputState(frame);
    const glm::vec3 target = runtime.map == NamedCameraMap && cameraInput.webzen
                                 ? glm::vec3(SpectatorTargetX, SpectatorTargetY, cameraInput.hero.z)
                                 : Camera::FollowedPointOf(cameraInput);
    // 0x63733e: 0x5bb8d0, the world width, with the frame's rand() calls (the trade and shop queries with the inventory
    // open): 640 without windows, 450 with one and 260 with two.
    const std::int32_t worldWidth = Ui::PanelRegistry(*frame.context.world, FrameCloth(frame).random).WorldWidth();
    // 0x63734d: the 0x620db0(0, 0, w, 48) pass does not draw; its modelview is the world pass's.
    const glm::mat4 view = Render::MakePass3D(canvas.screen, GameWorldViewport, camera).view;
    // 0x637352..0x637366: 0x5fbb00(w · 0.0015625f, &p), the five planes, the block range and the trapezoid; with w at
    // 640, 1. The trapezoid and its level stay in WorldRuntime's globals, which 0x5fba90 reads on the next step.
    const float widthFactor = F32(static_cast<double>(worldWidth) * static_cast<double>(WorldWidthFactor));
    frame.frustum = Terrain::SphereFrustumOf(view, camera, widthFactor);
    frame.terrainRange = Terrain::TerrainRangeOf(view, camera, widthFactor);
    if (frames > 0)
        DynamicLight(frame).PublishRange(frame.terrainRange);
    const auto polygon = PolygonOfTheFrame(frame, camera, target, worldWidth, frames);
    if (!polygon.HasValue())
    {
        return Core::Unexpected(polygon.Error());
    }
    // 0x63738a: 0x5bb8d0 again, with its rand() calls, for the world pass width.
    const std::int32_t passWidth = Ui::PanelRegistry(*frame.context.world, FrameCloth(frame).random).WorldWidth();
    // 0x637391..0x637404: the map's glClearColor, which nobody uses (Q-C143). 0x637410: the world pass,
    // 0x620db0(0, 0, w, 432), with its viewport's aspect.
    const Render::Pass3D pass =
        Render::MakePass3D(canvas.screen, Render::ViewportRect{0, 0, passWidth, GameWorldViewport.height}, camera);
    canvas.models.Begin(pass);
    auto drawn = DrawTheWorldPass(frame, canvas, pass, polygon.Value(), frames);
    canvas.flushModels();
    if (!drawn.HasValue())
        return drawn;
    // 0x6203c0 of the world pass: the projection the HUD bubbles read (0x5a9050 → 0x6205b0). Without it, it stops only
    // if there is a live bubble.
    const auto projection = Kernel::MakeGameProjection(pass, camera.fieldOfView);
    return DrawTheInterface(frame, canvas, projection.HasValue() ? &projection.Value() : nullptr);
}

void ObserveMapLoad(GameFrame& frame)
{
    const auto revision = frame.context.world->Map().loadRevision;
    if (frame.loadedRevision == revision)
        return;
    // The same map number can also have another load, even after a failure. These owners are MuRet caches: not writes
    // or counters of the original.
    frame.groundEffects.Reset();
    frame.tiles.Release();
    frame.worldModels.Release();
    frame.worldModelsMap.reset();
    frame.context.world->Runtime().worldObjects.modelState.unlitMeshes.clear();
    frame.projection.reset();
    frame.projectingFrame = false;
    frame.framePoseCarry = nullptr;
    frame.frameSprites = nullptr;
    frame.spriteReplay.Clear();
    frame.spriteReplayValid = false;
    frame.loadedRevision = revision;
}

Core::Expected<void, std::string> UploadTheTiles(GameFrame& frame, std::uint8_t map)
{
    if (frame.tiles.LoadedMap() == map)
    {
        return {};
    }
    std::vector<std::string> skipped;
    if (auto loaded = frame.tiles.Load(frame.context.dataRoot, map, skipped, Assets::GrassTextures::Upload);
        !loaded.HasValue())
    {
        return Core::Unexpected("0x61a560: los tiles del terreno: " + loaded.Error());
    }
    for (const std::string& tile : skipped)
    {
        frame.context.log.Warning("el juego va sin una textura del terreno, que el original saltea: {}", tile);
    }
    return {};
}

Core::Expected<void, std::string> LoadTheObjectModels(GameFrame& frame, std::int32_t map)
{
    if (frame.worldModelsMap == map)
    {
        return {};
    }
    frame.worldModels.Release();
    frame.worldModelsMap.reset();
    // The load recreates durable BMDs, even if a projected draw asked for it.
    frame.context.world->Runtime().worldObjects.modelState.unlitMeshes.clear();
    if (frame.projectingFrame)
        FrameModelState(frame).unlitMeshes.clear();
    if (auto loaded = frame.worldModels.Load(frame.context.dataRoot, static_cast<std::uint8_t>(map),
                                             frame.context.textures, frame.context.log, frame.gameSlots, frame.models,
                                             &LoadedFaunaModels(frame).TextureTable());
        !loaded.HasValue())
    {
        return Core::Unexpected("0x616ec0: los modelos de los objetos del " + MapText(map) + ": " + loaded.Error());
    }
    // 0x42aa6b: the 30's spearman (0x612d90(0x4d)) reserves its .wav before publishing the table (0x6151fc, 0x61520f
    // and 0x615232), if it loaded with meshes.
    constexpr std::int32_t SpearmanMonster = 0x4d;
    if (const auto* spearman = frame.worldModels.Find(Models::ModelId{Assets::SpearmanModel});
        spearman != nullptr && !spearman->meshes.empty())
    {
        if (Audio::IPlayback* audio = frame.context.world->Runtime().audio)
            for (const Assets::MonsterModelOp& op : Assets::MonsterModelCaseOf(SpearmanMonster).ops)
                if (op.kind == Assets::MonsterModelOpKind::Sound)
                    audio->RegisterSound(static_cast<std::int32_t>(op.value), op.path);
        Sound::WriteMonsterSounds(SpearmanMonster, frame.context.world->Runtime().modelSounds);
    }
    frame.worldModelsMap = map;
    MapScripts::Tarkan::SeedTarkanModelState(static_cast<std::uint8_t>(map),
                                             frame.context.world->Runtime().worldObjects.modelState);
    if (frame.projectingFrame)
        MapScripts::Tarkan::SeedTarkanModelState(static_cast<std::uint8_t>(map), FrameModelState(frame));
    LoadedFaunaModels(frame).Bind(&frame.worldModels);
    return {};
}

Render::Camera3D CameraOfTheFrame(GameFrame& frame, Render::Frame::SceneCanvas& canvas, int frames)
{
    Kernel::WorldState& world = *frame.context.world;
    const Kernel::WorldRuntime& runtime = world.Runtime();
    Kernel::ActorState& hero = world.Hero();
    Camera::GameCameraInput& input = CameraInputState(frame);
    // What 0x635ae0 reads from the globals: the published hero (0x743a170), the world (0x6c9dd0) and the world clock
    // (0x5767b88, in ms, for map 5).
    input.hero = hero.position;
    input.map = static_cast<std::uint8_t>(runtime.map);
    input.scene = Terrain::CullingScene::Game;
    // 0x635b3d: the hero's name, with 0x576960 (Q-C152).
    input.webzen = Actors::ActorNameContains(hero, "webzen");
    input.worldTime =
        static_cast<float>(std::chrono::duration_cast<std::chrono::milliseconds>(canvas.frameClock).count());
    // 0x635ead and 0x637324: 0x4033d0 on [0x6e5904] and, if true, 0x4034b0. Nothing between the camera and the world
    // center touches the tour: both read it the same.
    const Kernel::CameraTour& tour = runtime.cameraTour;
    input.tour = Events::Crywolf::CameraTourRunning(tour)
                     ? std::optional(Camera::GameCameraTour{tour.position, tour.level})
                     : std::nullopt;
    if (frames == 0)
    {
        // An intermediate MuRet draw: it queries the last original frame's camera, without spending rand().
        return Camera::GameCameraOf(CameraState(frame), input);
    }
    // Each original frame ends at the cut below: of those the clock counts, the first runs and the cut does not let the
    // others run.
    // 0x635b3d..0x635b9e: the map 6 branch with "webzen" reads neither the hero's cell (nor its rand() calls) nor the
    // tour.
    if (!(input.map == NamedCameraMap && input.webzen))
    {
        input.cellAttribute = HeroCellAttribute(hero, *MapTerrain(frame).attributes, frame.context.cloth->random);
        // 0x635ec0: with the tour running, the hero's z at 300; it stays so for the rest of the frame (the hero's draw)
        // until a step writes it again.
        if (input.tour)
            input.hero.z = hero.position.z = Camera::CameraTourHeroHeight;
    }
    return Camera::StepGameCamera(CameraState(frame), input);
}

Core::Expected<Terrain::TerrainPolygon, std::string> PolygonOfTheFrame(GameFrame& frame, const Render::Camera3D& camera,
                                                                       const glm::vec3& target, std::int32_t worldWidth,
                                                                       int frames)
{
    const Kernel::WorldRuntime& runtime = frame.context.world->Runtime();
    Terrain::TerrainPolygonInput input;
    input.scene = static_cast<std::int32_t>(Terrain::CullingScene::Game);
    input.map = runtime.map;
    input.translation = target;
    // The map 30 selector, like TerrainPolygonOf.
    input.objectPosition = glm::vec2(target.x, target.y);
    input.cameraYaw = camera.angles.z;
    input.worldWidth = worldWidth;
    // 0x5fb570: the two searches for the map 6 name, the measures' and the turn's.
    input.webzenProfile = input.webzenYaw = CameraInputState(frame).webzen;
    if (frames == 0)
    {
        return Camera::TerrainPolygonBetweenFrames(frame.context.states->camera, input);
    }
    // The requested level (0x7d3a0ec), the D (0x7d36ba4) and the goal (0x6d5ee0) the frame's camera left.
    return Camera::StepTheTerrainPolygon(frame.context.states->camera, input, CameraState(frame));
}

Core::Expected<void, std::string> DrawTheWorldPass(GameFrame& frame, Render::Frame::SceneCanvas& canvas,
                                                   const Render::Pass3D& pass, const Terrain::TerrainPolygon& polygon,
                                                   int frames)
{
    const std::int32_t map = frame.context.world->Runtime().map;
    // 0x63741d..0x637490: on 30, with the hero in MapScripts::CastleSiege::InTheCastleSiegeFog's rectangle (Q-C334),
    // 0x42b0a0 turns on the black fog (GL_LINEAR from 2000 to 2700) for the rest of the pass, also the eye pass of the
    // sprites and the particles; outside, glDisable(GL_FOG), which leaves 0x620db0's (Begin).
    canvas.models.SetFog(HeroInTheCastleSiegeFog(*frame.context.world) ? std::optional(CastleSiegeFog) : std::nullopt);
    // 0x6374aa: 0x620480(x, y, &0x7d366c0, 1) with the mouse at 640 × 480 (0x7d3682c and 0x7d36828), which goes back to
    // the screen pixels in integers (0x620486..0x6204b0).
    const Input::InputState noInput;
    const Ui::Point mouse =
        Ui::MouseIn640x480(frame.context.input != nullptr ? *frame.context.input : noInput, canvas.screen);
    const auto pixelX = (static_cast<std::int64_t>(mouse.x) * canvas.screen.width) / Width640;
    const auto pixelY = (static_cast<std::int64_t>(mouse.y) * canvas.screen.height) / Height480;
    const auto [origin, end] = pass.RayThrough(static_cast<float>(pixelX), static_cast<float>(pixelY));
    frame.mouseRay = Terrain::TerrainPickingSegment{.origin = origin, .end = end};
    // 0x6374b2..0x6374c2: 0x437850() looks at the Kalima world (0x723c48), which MuRet does not create (MapLoad stops
    // on those maps): it is false. Map 10 does not draw the terrain.
    if (FrameKalima(frame) == nullptr && map != WithoutTerrainMap)
    {
        const Terrain::WorldTerrain& terrain = MapTerrain(frame);
        Terrain::TerrainView view;
        view.mapping = terrain.mapping.get();
        view.heights = terrain.heights.get();
        view.attributes = terrain.attributes.get();
        view.lighting = &FrameLighting(frame);
        view.tiles = frame.tiles.Sizes();
        view.map = static_cast<std::uint8_t>(map);
        view.fixedHeight = CameraState(frame).fixedHeight;
        // 0x5fa973: on map 7 the water goes with 0x5fa4b0 and the caustic of DAT_07d2d360's frame.
        view.waterFrame = FrameCloth(frame).waterTextureFrame;
        // 0x5fc26b..0x5fc2c0: the water shift with the frame's clock; 0x5fc2de: 0x5fc190(0) with 0x7d0d31c at 0, the
        // range's cells that pass the trapezoid.
        frame.water.offset = Terrain::WaterOffsetAt(canvas.frameClock, view.map);
        // 0x5fa83f: 0x5fa830 calls 0x405e00(x, y) with each cell it draws, and on maps 18 to 23 takes rand() (and, with
        // rand() % 8 at 0, the area at 0, 3 or 6 and the cell in one of its rectangles, the stone and the shake,
        // Q-C229). The others do not call it in MuRet: it takes nothing.
        if (Maps::IsChaosCastle(map))
        {
            const float frameClock =
                static_cast<float>(std::chrono::duration_cast<std::chrono::milliseconds>(canvas.frameClock).count());
            const Events::ChaosCastle::ChaosCastleCellContext cellContext{
                .area = frame.context.world->Runtime().events.chaosCastleArea,
                .heroZ = frame.context.world->Hero().position.z,
                .random = &FrameCloth(frame).random,
                .particles = &FrameParticles(frame),
                .worldClock = std::cref(frameClock),
                .cameraShake = frame.projectingFrame ? &frame.projection->cameraShake : &CameraInputState(frame).shake};
            if (auto drawn =
                    Terrain::DrawTerrain(canvas.models, view, frame.terrainRange, polygon, frame.water,
                                         [&cellContext](std::uint8_t x, std::uint8_t y)
                                         { return Events::ChaosCastle::StepChaosCastleCell(x, y, cellContext); });
                !drawn.HasValue())
            {
                return Core::Unexpected(drawn.Error() + ", en el " + MapText(map));
            }
        }
        else if (map == CrywolfMap)
        {
            // 0x5fa695: on 34, the water UVs take rand() and release the 0x698/0 bubbles
            // (MapScripts/Crywolf/CrywolfWater.h).
            const float frameClock =
                static_cast<float>(std::chrono::duration_cast<std::chrono::milliseconds>(canvas.frameClock).count());
            const Kernel::ActorState& hero = frame.context.world->Hero();
            const MapScripts::Crywolf::CrywolfWaterContext waterContext{.heroZ = hero.position.z,
                                                                        .heroAngles = hero.angles,
                                                                        .random = &FrameCloth(frame).random,
                                                                        .particles = &FrameParticles(frame),
                                                                        .worldClock = std::cref(frameClock)};
            if (auto drawn = Terrain::DrawTerrain(canvas.models, view, frame.terrainRange, polygon, frame.water,
                                                  [&view, &waterContext](std::uint8_t x, std::uint8_t y) {
                                                      return MapScripts::Crywolf::StepCrywolfWaterCell(view, x, y,
                                                                                                       waterContext);
                                                  });
                !drawn.HasValue())
            {
                return Core::Unexpected(drawn.Error() + ", en el " + MapText(map));
            }
        }
        else
        {
            Terrain::DrawTerrain(canvas.models, view, frame.terrainRange, polygon, frame.water);
        }
        // 0x5fc32b..0x5fc353: with 0x620a00(1)'s blending, 0x6c9d58 and outside map 7, the grass pass (0x5fc190 with
        // 0x7d0d31c at 2) on the same cells. It takes no rand(): 0x405e00 only does on maps 18 to 23, which do not have
        // this pass.
        if (HasTheGrassPass(map) && map != AnimatedWaterMap)
        {
            const Terrain::TerrainGrass grass{.heights = frame.tiles.GrassHeights(),
                                              .offsets = frame.context.world->Map().grassOffsets};
            if (auto grown = Terrain::DrawGrass(canvas.models, view, frame.terrainRange, polygon, frame.water, grass);
                !grown.HasValue())
            {
                return Core::Unexpected(grown.Error() + ", en el pase del pasto del " + MapText(map));
            }
        }
        // 0x5fc35b..0x5fc360: without depth test (0x620870) and with culling (0x6208d0), which 0x549130's blending
        // turns off.
        Render::ModelDrawState marksState = canvas.models.State();
        marksState.depthTest = false;
        marksState.cullEnabled = true;
        canvas.models.SetState(marksState);
        // 0x5fc365: 0x549130, WorldRuntime's ground marks, which the map load does not empty (Q-C228). The slot's byte
        // +0x28, from the shared texture table (0x7d3a198, seeded in Enter with what GameModels uploaded):
        // Effect\blood01.tga at 0x5e3 (0x61d7aa, EffectTextureSet). A slot that was not uploaded (another type, or the
        // missing file) stops (08 P-C49).
        const Assets::ModelTextureTable& textureTable = LoadedFaunaModels(frame).TextureTable();
        const auto components = [&textureTable](std::int32_t slot) -> std::optional<std::uint8_t>
        {
            const auto metadata = textureTable.Metadata(static_cast<std::uint32_t>(slot));
            return metadata ? std::optional(metadata->components) : std::nullopt;
        };
        if (auto marked = Terrain::DrawGroundMarks(canvas.models, frame.context.states->terrain.groundMarks,
                                                   *terrain.heights, components);
            !marked.HasValue())
        {
            return Core::Unexpected(marked.Error() + ", en el " + MapText(map));
        }
        // 0x5fc36a: the depth test back (0x620850).
        Render::ModelDrawState afterMarks = canvas.models.State();
        afterMarks.depthTest = true;
        canvas.models.SetState(afterMarks);
    }
    // 0x6374ce: 0x6046a0, the .obj objects per sector. MuRet has the cases of maps 0 to 4, 6 to 23, 30, 31, 33, 34 and
    // Kalima.
    const bool knownObjects = (map >= LorenciaMap && map <= LostTowerMap) ||
                              (map >= ArenaMap && map <= Maps::LastChaosCastleMap) || map == CastleMap ||
                              map == LandOfTrialsMap || map == AidaMap || map == CrywolfMap || Maps::IsKalimaMap(map);
    if (!knownObjects &&
        std::ranges::any_of(FrameObjects(frame), [](const Kernel::WorldObject& object) { return object.alive; }))
    {
        return Core::Unexpected("0x6374ce: los objetos del " + MapText(map) +
                                " (0x6046a0 → 0x602e90, 0x602ed0) no están portados: MuRet tiene los del 0 al 4, "
                                "los del 6 al 23, los del 30, los del 31, los del 33, los del 34 y los de Kalima");
    }
    if (auto loaded = LoadTheObjectModels(frame, map); !loaded.HasValue())
    {
        return loaded;
    }
    Kernel::WorldState& world = *frame.context.world;
    const Kernel::ActorState& hero = world.Hero();
    // The terrain light at a point (0x5f99e0) reads the dynamic buffer 0x7b4ccc4: the step adds the lights of the
    // fires, the lamps and the fauna to the dynamic buffer. The world clock (0x5767b88), the frame's, like the
    // camera's.
    if (knownObjects)
    {
        if (auto objects = WorldObjects::DrawGameWorldObjects(canvas.models, frame.worldModels, FrameObjects(frame),
                                                              polygon, &FrameLighting(frame), canvas.frameClock,
                                                              Kernel::GameObjectPass{.map =
                                                                                         static_cast<std::uint8_t>(map),
                                                                                     .originalFrame = frames > 0,
                                                                                     .random =
                                                                                         &FrameCloth(frame).random,
                                                                                     .heroClass = hero.characterClass,
                                                                                     .ownLevel =
                                                                                         world.OwnCharacter().level,
                                                                                     .ownRecordDepth =
                                                                                         frame.projectingFrame
                                                                                             ? &frame.projection
                                                                                                    ->ownRecordDepth
                                                                                             : &world.Runtime()
                                                                                                    .ownRecordDepth,
                                                                                     .worldClock = static_cast<float>(std::chrono::duration_cast<std::chrono::milliseconds>(canvas
                                                                                                                                                                                .frameClock)
                                                                                                                          .count()),
                                                                                     .particles =
                                                                                         &FrameParticles(frame),
                                                                                     .onPose =
                                                                                         [&](const Actors::
                                                                                                 Drawing::DrawnObject& drawn) {
                                                                                             return Actors::Drawing::
                                                                                                 PublishPose(
                                                                                                     FramePoseCarry(
                                                                                                         frame),
                                                                                                     frame.worldModels,
                                                                                                     drawn, true);
                                                                                         },
                                                                                     .sprites = &FrameSpritesForDraw(
                                                                                         frame),
                                                                                     .retainedPose =
                                                                                         &FramePoseCarry(frame),
                                                                                     .createJoint = [&](const Kernel::JointRequest&
                                                                                                            request) -> Core::
                                                                                                                         Expected<void, std::string>
                                                                                     {
                                                                                         const auto created =
                                                                                             Joints::CreateFaunaJoint(
                                                                                                 FrameTail(frame)
                                                                                                     .joints,
                                                                                                 request,
                                                                                                 FrameCloth(frame)
                                                                                                     .random);
                                                                                         if (!created.HasValue())
                                                                                             return Core::Unexpected(
                                                                                                 created.Error());
                                                                                         return {};
                                                                                     },
                                                                                     .modelState =
                                                                                         &FrameModelState(frame),
                                                                                     .publishProjectedPose = true,
                                                                                     .waterTextureFrame =
                                                                                         FrameCloth(frame).waterTextureFrame,
                                                                                     .hero = &hero,
                                                                                     .kalima = FrameKalima(frame),
                                                                                     .requestSound =
                                                                                         [&](Audio::SoundId sound)
                                                                                     {
                                                                                         if (frames > 0 &&
                                                                                             !frame.projectingFrame)
                                                                                         {
                                                                                             world.Fauna().Sound(
                                                                                                 sound.Value(),
                                                                                                 nullptr);
                                                                                             world.Runtime()
                                                                                                 .RequestSound(sound);
                                                                                         }
                                                                                     },
                                                                                     .effects = &FrameEffects(frame),
                                                                                     .effectSpawner =
                                                                                         &frame.effectSpawner,
                                                                                     // Q-C304: Aida's 0x46 reads
                                                                                     // timeGetTime (0x6b8544); MuRet
                                                                                     // lends it the draw clock.
                                                                                     .systemTime =
                                                                                         [systemTime = static_cast<
                                                                                              std::uint32_t>(std::chrono::duration_cast<
                                                                                                                 std::chrono::milliseconds>(canvas
                                                                                                                                                .frameClock)
                                                                                                                 .count())]()
                                                                                     { return systemTime; },
                                                                                     .scene = static_cast<std::int32_t>(
                                                                                         Kernel::SceneId::Game),
                                                                                     .terrainHeight =
                                                                                         [&](float x, float y)
                                                                                     {
                                                                                         const Terrain::WorldTerrain&
                                                                                             terrain =
                                                                                                 MapTerrain(frame);
                                                                                         return static_cast<float>(
                                                                                             Terrain::TerrainHeightAt(
                                                                                                 *terrain.heights,
                                                                                                 *terrain.attributes, x,
                                                                                                 y,
                                                                                                 CameraState(frame)
                                                                                                     .fixedHeight));
                                                                                     },
                                                                                     .chaosCastleArea =
                                                                                         world.Runtime()
                                                                                             .events.chaosCastleArea,
                                                                                     .siegeActive =
                                                                                         world.Runtime()
                                                                                             .castleFlags.siegeActive,
                                                                                     .objectDrawCounter =
                                                                                         &world.Runtime()
                                                                                              .worldObjects.drawCounter,
                                                                                     .crywolf =
                                                                                         &world.Runtime().crywolf,
                                                                                     .crywolfWeather =
                                                                                         &world.Runtime()
                                                                                              .weather.crywolf,
                                                                                     .crywolfObjects =
                                                                                         &world.Runtime()
                                                                                              .crywolfObjects});
            !objects.HasValue())
        {
            return Core::Unexpected(objects.Error() + ", en el " + MapText(map));
        }
    }
    // 0x6374d3: 0x52dc20, the ground effects, on 0x518cf0's table (WorldMap's).
    if (auto ground = frame.groundEffects.Draw(
            canvas.models, FrameEffects(frame).Effects(),
            Effects::GroundEffectResources{
                .heights = *MapTerrain(frame).heights,
                .random = FrameCloth(frame).random,
                .worldClock = static_cast<float>(
                    std::chrono::duration_cast<std::chrono::milliseconds>(canvas.frameClock).count()),
                .map = static_cast<std::uint8_t>(map),
                .kalima = FrameKalima(frame),
                .ownerPosition = Effects::ActorPositionOf(world)},
            frames > 0);
        !ground.HasValue())
    {
        return Core::Unexpected(ground.Error() + ", en el " + MapText(map));
    }
    // 0x6374d8: 0x446b60, the birds (0x7d2dca8, 40 slots). 0x446120 creates and moves them from the step (0x6370ea),
    // which MuRet does not run (the StepWorld boundary), and 0x6070a0 on the map load and 0x4455c0 turn them off. MuRet
    // does not have the table: without live birds, 0x446b60 neither draws nor takes rand(), and only adds and subtracts
    // 90 to the +0x24 of each slot that is not a 0x10f (Q-C277), which nobody sees (08 P-C55).
    if (auto birds = DrawTheBirds(frame, canvas, polygon, frames); !birds.HasValue())
        return birds;
    // 0x6374dd: 0x510d00, the characters, and at the end 0x42da60 with the TerrainWall.
    if (auto characters = DrawTheCharacters(frame, canvas, polygon, frames); !characters.HasValue())
    {
        return Core::Unexpected(characters.Error() + ", en el " + MapText(map));
    }
    // 0x6374e2..0x6374ed: 0x5fc260(1) only with 0x77f3b18, the editor mode, which nobody turns on. 0x6374f5: with
    // 0x7d36899 at 0 (nobody writes it), 0x608a00, the floor items.
    if (auto tail = DrawTheTail(frame, canvas, pass, polygon, frames); !tail.HasValue())
        return tail;
    // 0x6375ea..0x63763c: after the effects and before the 2D (0x6219b0), with the hero still in the rectangle,
    // 0x42b0f0 turns the fog off. If it left during the draw, it stays on until the following 0x620db0 (Q-C390).
    if (HeroInTheCastleSiegeFog(*frame.context.world))
        canvas.models.SetFog(std::nullopt);
    return {};
}

Core::Expected<void, std::string> DrawTheCharacters(GameFrame& frame, Render::Frame::SceneCanvas& canvas,
                                                    const Terrain::TerrainPolygon& polygon, int frames)
{
    Kernel::WorldState& world = *frame.context.world;
    if (frame.models == nullptr)
    {
        return Actors::Drawing::DrawGameCharacters(
            world.Actors(), world.Runtime().hero, MapTerrain(frame).attributes->cells, &world.Runtime(),
            frame.projectingFrame ? std::span(frame.projection->actorPickingBoxes)
                                  : std::span<Actors::ActorPickingBox>{});
    }
    std::optional<std::string> poseFailure;
    Actors::Drawing::ItemSpecialDrawContext special;
    Actors::Drawing::ItemDrawContext itemContext;
    FillTheItemContexts(frame, special, itemContext, canvas.frameClock, frames);
    const auto drawn = Actors::Drawing::DrawGameCharacters(
        canvas.models, *frame.models, world,
        Actors::Drawing::GameCharacterPass{
            .dynamicLighting = &FrameLighting(frame),
            .clothWorld = &FrameCloth(frame),
            .frameClock = canvas.frameClock,
            .originalFrames = frames,
            // 0x510d00 outlines the chosen ones the previous draw's picking left (0x59ec80 runs after the characters):
            // 0x6c8e30 and 0x6c8e2c.
            .hovered = world.Runtime().selectedTargets[2],
            .targeted = world.Runtime().selectedTargets[1],
            .cloths = world.ActorCloths(),
            .sprites = &FrameSpritesForDraw(frame),
            .poseCarry = &FramePoseCarry(frame),
            .joints = FrameTail(frame).joints,
            .particles = &FrameParticles(frame),
            .effects = &FrameEffects(frame),
            .itemContext = &itemContext,
            .pace = OriginalFramePaceOf(frame.context.pacing),
            .onPose =
                [&](std::uint16_t model, std::span<const Math::BoneTransform> bones,
                    const Models::ObjectTransform& transform, bool translated)
            {
                const auto published = Actors::Drawing::PublishPoseRaw(FramePoseCarry(frame), *frame.models, model,
                                                                       bones, transform, translated);
                if (!published.HasValue() && !poseFailure)
                    poseFailure = published.Error();
            },
            .publishProjectedPose = true,
            .pickingBoxes = frame.projectingFrame ? std::span(frame.projection->actorPickingBoxes)
                                                  : std::span<Actors::ActorPickingBox>{},
            .poseBones = [&](std::uint16_t)
            { return std::span<const Math::BoneTransform>(FramePoseCarry(frame).bones); },
            .worldModels = frame.worldModelsMap ? &frame.worldModels : nullptr,
            .polygon = &polygon,
            .fixedHeight = CameraState(frame).fixedHeight,
            .terrain = &MapTerrain(frame),
            .guildMarks = &frame.guildMarks,
            .kalima = FrameKalima(frame),
            .cameraShake = frame.projectingFrame ? &frame.projection->cameraShake : &CameraInputState(frame).shake,
            .faunaModels = &LoadedFaunaModels(frame),
            .drawBuffers = &frame.characterBuffers,
            .hooks = &frame.characterDrawHooks,
            .effectSpawner = &frame.effectSpawner});
    if (poseFailure)
        return Core::Unexpected(*poseFailure);
    return drawn;
}

Kernel::PoseBuffer& FramePoseCarry(GameFrame& frame)
{
    return frame.framePoseCarry ? *frame.framePoseCarry : frame.context.world->PoseCarry();
}

Particles::FrameSprites& FrameSpritesForDraw(GameFrame& frame)
{
    return frame.frameSprites ? *frame.frameSprites : frame.sprites;
}

void GameScene::Leave()
{
    if (m_frame->context.states != nullptr)
        LoadedFaunaModels(*m_frame).Bind(nullptr);
    m_frame->tiles.Release();
    m_frame->worldModels.Release();
    m_frame->worldModelsMap.reset();
    m_frame->windowTextures.Release();
    m_frame->sandTextures.Release();
}

// Q-C70: without a connection, the game goes on under dialog 0x70 (FollowTheLostConnection).
std::optional<Kernel::SceneId> GameScene::Next() const
{
    return std::nullopt;
}

// 0x62828e: the OK of dialogs 0x70, 0x6f, 0x1a and 0x1c sends WM_DESTROY to the window.
bool GameScene::WantsToQuit() const
{
    return m_frame->context.world != nullptr && m_frame->context.world->Runtime().ui.destroyRequested;
}

std::optional<Core::PixelPoint> GameScene::TakeCursorWarp()
{
    return std::exchange(m_frame->cursorWarp, std::nullopt);
}

// While the chat field is open, one of its EDITs has the focus and receives the WM_CHAR.
bool GameScene::WantsTextInput() const
{
    if (m_frame->context.world == nullptr)
        return false;
    // The open chat, the EDIT of an old window with the focus (CL9 milestone 9) or one of the dialogs' two: that of
    // [0x5763504] (milestone 11 and CL9 milestone 8) or that of [0x5763508] (CL9 milestone 8). The one with the Windows
    // focus receives the WM_CHAR.
    const Kernel::WorldRuntime& runtime = m_frame->context.world->Runtime();
    const Ui::ChatFocus focus = runtime.chatInput.focus;
    return runtime.ui.chatOpen || focus == Ui::ChatFocus::OldWindow || focus == Ui::ChatFocus::Dialog ||
           focus == Ui::ChatFocus::NumberField;
}

bool GameScene::HoldsTheLastFrame() const
{
    return m_frame->holdFrame;
}

std::optional<std::string> GameScene::Failure() const
{
    return m_frame->failure;
}

const std::optional<Terrain::TerrainPickingSegment>& GameScene::MouseRay() const
{
    return m_frame->mouseRay;
}

Camera::GameCamera& CameraState(GameFrame& frame)
{
    return frame.context.camera != nullptr ? *frame.context.camera : frame.localCamera;
}

Camera::GameCameraInput& CameraInputState(GameFrame& frame)
{
    return frame.context.cameraInput != nullptr ? *frame.context.cameraInput : frame.localCameraInput;
}
} // namespace Client::Scenes
