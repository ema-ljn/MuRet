#pragma once

#include "Camera/GameCamera.h"
#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Npc/NpcWindows.h"
#include "Pathfinding/PathCell.h"
#include "Protocol/Outgoing.h"
#include "Render/Pass3D.h"
#include "Scenes/GameFrame.h"
#include "Terrain/TerrainCulling.h"

#include <glm/ext/vector_float3.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>

namespace Client::Actors::Drawing
{
struct GameItemRenderState;
struct ItemDrawContext;
struct ItemSpecialDrawContext;
} // namespace Client::Actors::Drawing

namespace Client::Assets
{
class FaunaModels;
} // namespace Client::Assets

namespace Client::Chat
{
struct GameChatContext;
} // namespace Client::Chat

namespace Client::Effects
{
struct ArrowStepContext;
class ModelEffects;
} // namespace Client::Effects

namespace Client::Items
{
struct InventoryServices;
} // namespace Client::Items

namespace Client::Kernel
{
struct GameDrawTailState;
struct GameProjection;
class KalimaWater;
struct ObjectModelStepState;
struct PoseBuffer;
struct WorldObject;
} // namespace Client::Kernel

namespace Client::Models
{
struct ClothWorld;
} // namespace Client::Models

namespace Client::Particles
{
class FrameSprites;
class Particles;
} // namespace Client::Particles

namespace Client::Session
{
class ServerSession;
} // namespace Client::Session

namespace Client::Terrain
{
class DynamicWorldLight;
struct TerrainLighting;
struct WorldTerrain;
} // namespace Client::Terrain

// The game scene's stages and the parts they share, over its GameFrame: what GameScene's step (0x636290, the tables
// of GameStepStages.cpp) and draw (0x63723a) run. Internal to the scene.
namespace Client::Scenes
{
// 0x6362b2..0x63693a: only the scene's first step.
[[nodiscard]] Core::Expected<void, std::string> StepEntry(GameFrame& frame);
// 0x638640..0x638699 (Q-C70): with the GameServer connection closed, dialog 0x70 again on every step; the first
// time, the log line (0x7d3a148) and, if the server closed it (FD_CLOSE, 0x4b321a), text 3 as a system message.
[[nodiscard]] Core::Expected<void, std::string> FollowTheLostConnection(GameFrame& frame);
// The WndProc's mouse buttons and 0x623e70, the dialogs, before the scene's logic (GameSceneUi.cpp).
[[nodiscard]] Core::Expected<void, std::string> StepTheDialogs(GameFrame& frame);
// 0x636ded..0x63705b: the step's UI block.
[[nodiscard]] Core::Expected<void, std::string> StepTheUi(GameFrame& frame);
// What the chat input reads and where it sends through (Session::ServerSession::WorldSender).
[[nodiscard]] Chat::GameChatContext ChatContext(GameFrame& frame);
// What picking up, dropping and equipping ask for outside: those of SceneContext::worldEntry and sending the 24
// (Items::Out::SendItemMove).
[[nodiscard]] Items::InventoryServices InventoryContext(GameFrame& frame);
// 0x5fc260(1) and 0x5fac90 with the mouse ray (MoveHero and the C1 23): the terrain cell under the mouse or
// nothing.
[[nodiscard]] Core::Expected<std::optional<Pathfinding::PathCell>, std::string> GroundUnderTheMouse(GameFrame& frame);
// Sending the NPC windows through the session (Session::ServerSession::WorldSender); without it, empty.
[[nodiscard]] Npc::NpcWindowSender NpcWindowSenderOf(Session::ServerSession* session);
// 0x637078: 0x608880, the floor items that fall.
[[nodiscard]] Core::Expected<void, std::string> StepTheFloorItems(GameFrame& frame);
// 0x63710f: 0x508f00, the characters on the last draw's retained trapezoid; Ctrl for 0x558eb0 in the hero's skill
// (CL9 milestone 3).
[[nodiscard]] Core::Expected<void, std::string> StepTheCharacters(GameFrame& frame);
// 0x63711e: 0x52d220, the effects with a model.
[[nodiscard]] Core::Expected<void, std::string> StepTheModelEffects(GameFrame& frame);
// 0x637123: 0x53c670, the joints.
[[nodiscard]] Core::Expected<void, std::string> StepTheJoints(GameFrame& frame);
// 0x637128: 0x5446e0, the wind and the particles.
[[nodiscard]] Core::Expected<void, std::string> StepTheParticles(GameFrame& frame);
// 0x637138: 0x403590, the camera tour.
[[nodiscard]] Core::Expected<void, std::string> StepTheCameraTour(GameFrame& frame);
// What an arrow's step and hit (0x5208a0, 0x520170) read from the frame; `terrainHeight` is TerrainHeightOf's.
[[nodiscard]] Effects::ArrowStepContext ArrowContext(GameFrame& frame,
                                                     const std::function<double(float, float)>& terrainHeight);
// 0x63710a: 0x59adf0, MoveHero, with the step's mouse.
[[nodiscard]] Core::Expected<void, std::string> StepTheHero(GameFrame& frame);
[[nodiscard]] Core::Expected<void, std::string> StepTheFauna(GameFrame& frame);
[[nodiscard]] Core::Expected<void, std::string> StepTheLeaves(GameFrame& frame);
[[nodiscard]] const Terrain::WorldTerrain& StepTerrain(const GameFrame& frame);
// The current map's terrain (Terrain::TerrainState::current); StepTerrain adds the selection's in map 54.
[[nodiscard]] const Terrain::WorldTerrain& MapTerrain(const GameFrame& frame);
// The dynamic light (Terrain::TerrainState::dynamicLight), the one the login and the selection leave.
[[nodiscard]] Terrain::DynamicWorldLight& DynamicLight(const GameFrame& frame);
// The models a creation loads (Assets::AssetsState::fauna), which outlive the map.
[[nodiscard]] Assets::FaunaModels& LoadedFaunaModels(const GameFrame& frame);
// 0x63706a: 0x606560 with the seen objects (StepGameWorldObjects); the other maps stop if there is one.
[[nodiscard]] Core::Expected<void, std::string> StepTheObjects(GameFrame& frame);
// 0x63723a: a whole frame of the world, up to a missing dependency if one is reached.
[[nodiscard]] Core::Expected<void, std::string> DrawTheFrame(GameFrame& frame, Render::Frame::SceneCanvas& canvas);
// The object models of `map` (0x616ec0, WorldModels) and their textures, which the original reads in 0x61a560, on
// loading; MuRet, the first time the draw or the step asks for them.
[[nodiscard]] Core::Expected<void, std::string> LoadTheObjectModels(GameFrame& frame, std::int32_t map);
// The tiles and the grass of `map` on the GPU, which the original uploads in 0x61a560, on loading.
[[nodiscard]] Core::Expected<void, std::string> UploadTheTiles(GameFrame& frame, std::uint8_t map);
// 0x635ae0, once per original frame, and the intermediate draws' query.
[[nodiscard]] Render::Camera3D CameraOfTheFrame(GameFrame& frame, Render::Frame::SceneCanvas& canvas, int frames);
// 0x5fbb00 → 0x5fb570: the trapezoid around `target`, with its transition if a frame runs. With a frame both stay
// in WorldRuntime (TerrainPolygonFrame.h); in an intermediate draw, nothing.
[[nodiscard]] Core::Expected<Terrain::TerrainPolygon, std::string>
PolygonOfTheFrame(GameFrame& frame, const Render::Camera3D& camera, const glm::vec3& target, std::int32_t worldWidth,
                  int frames);
// 0x637410: terrain, objects, ground, birds and characters; then the frame's tail continues. `frames` are the
// clock's original frames: with 0, the objects take no rand().
[[nodiscard]] Core::Expected<void, std::string> DrawTheWorldPass(GameFrame& frame, Render::Frame::SceneCanvas& canvas,
                                                                 const Render::Pass3D& pass,
                                                                 const Terrain::TerrainPolygon& polygon, int frames);
[[nodiscard]] Core::Expected<void, std::string> DrawTheCharacters(GameFrame& frame, Render::Frame::SceneCanvas& canvas,
                                                                  const Terrain::TerrainPolygon& polygon, int frames);
[[nodiscard]] Core::Expected<void, std::string> DrawTheBirds(GameFrame& frame, Render::Frame::SceneCanvas& canvas,
                                                             const Terrain::TerrainPolygon& polygon, int frames);
[[nodiscard]] Core::Expected<void, std::string> DrawTheTail(GameFrame& frame, Render::Frame::SceneCanvas& canvas,
                                                            const Render::Pass3D& pass,
                                                            const Terrain::TerrainPolygon& polygon, int frames);
// 0x637641..0x6376eb: the frame's picking and the 2D pass: the HUD, the overlays and the cursor. `projection` is
// the world pass's 0x6203c0, which the bubbles read (0x5a9050); nullptr if it could not be built.
[[nodiscard]] Core::Expected<void, std::string> DrawTheInterface(GameFrame& frame, Render::Frame::SceneCanvas& canvas,
                                                                 const Kernel::GameProjection* projection);
// The frame's 0x60b3d0 globals, shared by what hangs from the characters (0x509340) and the floor items (0x608a00):
// `item` points at `special`.
void FillTheItemContexts(GameFrame& frame, Actors::Drawing::ItemSpecialDrawContext& special,
                         Actors::Drawing::ItemDrawContext& item, Core::Duration frameClock, int frames);
[[nodiscard]] Kernel::PoseBuffer& FramePoseCarry(GameFrame& frame);
[[nodiscard]] Particles::FrameSprites& FrameSpritesForDraw(GameFrame& frame);
void PrepareDrawProjection(GameFrame& frame, int frames);
void ObserveMapLoad(GameFrame& frame);
[[nodiscard]] Kernel::GameDrawTailState& FrameTail(GameFrame& frame);
[[nodiscard]] Terrain::TerrainLighting& FrameLighting(GameFrame& frame);
[[nodiscard]] Models::ClothWorld& FrameCloth(GameFrame& frame);
[[nodiscard]] Kernel::ObjectModelStepState& FrameModelState(GameFrame& frame);
[[nodiscard]] Actors::Drawing::GameItemRenderState& FrameItemRender(GameFrame& frame);
[[nodiscard]] Effects::ModelEffects& FrameEffects(GameFrame& frame);
[[nodiscard]] Particles::Particles& FrameParticles(GameFrame& frame);
[[nodiscard]] std::span<Kernel::WorldObject> FrameObjects(GameFrame& frame);
[[nodiscard]] Kernel::KalimaWater* FrameKalima(GameFrame& frame);
[[nodiscard]] std::uint8_t ReadFrameHeroCell(GameFrame& frame, bool x);
[[nodiscard]] Core::Expected<void, std::string> DrawKalimaWater(GameFrame& frame, Render::Frame::SceneCanvas& canvas);
Camera::GameCamera& CameraState(GameFrame& frame);
// timeGetTime() with the scene clock, in ms; without a clock, 0.
[[nodiscard]] std::uint32_t SystemTimeOf(const GameFrame& frame);
// The world clock (0x5767b88) with the scene clock, in ms; without a clock, 0.
[[nodiscard]] float WorldClockOf(const GameFrame& frame);
// "mapa N", for the errors that name the map.
[[nodiscard]] std::string MapText(std::int32_t map);
// Sending through the session's GameServer (Session::ServerSession::WorldSender); without a session, empty.
[[nodiscard]] std::function<void(Protocol::Outgoing)> WorldSendOf(Session::ServerSession* session);
// 0x5f93c0, the terrain height of the step's terrain with the camera's fixed height; empty without heights or
// attributes.
[[nodiscard]] std::function<double(float, float)> TerrainHeightOf(GameFrame& frame);
Camera::GameCameraInput& CameraInputState(GameFrame& frame);

} // namespace Client::Scenes
