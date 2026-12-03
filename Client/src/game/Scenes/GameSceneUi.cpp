#include "Scenes/GameScene.h"
#include "Scenes/GameStages.h"

#include "Kernel/FaithfulPacer.h"
#include "Session/ServerSession.h"
#include "Core/Expected.h"
#include "Core/Log.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Input/MouseMessageState.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Protocol/Items/FloorItems.h"
#include "Protocol/Items/Inventory.h"
#include "Protocol/Player/OptionData.h"
#include "Protocol/Outgoing.h"
#include "Models/Animation.h"
#include "Math/HalfLifeMath.h"
#include "Models/Pose.h"
#include "Kernel/ActorState.h"
#include "Actors/ActorPickingBox.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Actors/Drawing/PosePublishing.h"
#include "Actors/Drawing/GameCharacters.h"
#include "Chat/GameChat.h"
#include "Tables/GameData.h"
#include "Hud/Dialogs/GameDialogDrawing.h"
#include "Messenger/GameFriends.h"
#include "Hud/GameHover.h"
#include "Hud/GameHud.h"
#include "Hud/GameInventoryHud.h"
#include "Actors/Drawing/GameItemSpecialDrawing.h"
#include "Chat/GameMessages.h"
#include "Kernel/MouseState.h"
#include "Kernel/GameProjection.h"
#include "Scenes/GameSceneFrameProjection.h"
#include "Social/GameSocialDrawing.h"
#include "Tooltips/GameTooltips.h"
#include "Hud/GameCommandsWindow.h"
#include "Hud/GameUi.h"
#include "Ui/GameKeys.h"
#include "Guild/GuildDrawing.h"
#include "Items/InventoryMoves.h"
#include "Items/Out/ItemRequests.h"
#include "Npc/Out/NpcRequests.h"
#include "Player/Out/PlayerRequests.h"
#include "Quests/Out/QuestRequests.h"
#include "Hud/MapBanner.h"
#include "Npc/NpcWindows.h"
#include "Messenger/LetterPortrait.h"
#include "Render/Frame/SceneCanvas.h"
#include "Scenes/SceneContext.h"
#include "Items/UiItemDrawing.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/GameContext.h"
#include "Kernel/WorldState.h"
#include "Hud/WorldTexts.h"
#include "Ui/ChatInput.h"
#include "Ui/GameCursor.h"
#include "Ui/GameUiState.h"
#include "Ui/OldEditInput.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindows.h"
#include "Ui/PanelRegistry.h"
#include "Ui/Widget.h"
#include "Audio/SoundId.h"
#include "Social/SocialRequests.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <cstddef>
#include <filesystem>
#include <format>
#include <functional>
#include <optional>
#include <ratio>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Scenes
{
namespace
{
class ProjectionTintRestore
{
public:
    ProjectionTintRestore(std::span<Kernel::ActorState> actors, bool active) : m_actors(actors), m_active(active)
    {
        if (!m_active)
            return;
        for (std::size_t slot = 0; slot < m_actors.size(); ++slot)
        {
            m_byteE8[slot] = m_actors[slot].byteE8;
            m_light[slot] = m_actors[slot].light;
        }
    }

    ~ProjectionTintRestore()
    {
        Restore();
    }

    void Restore()
    {
        if (!m_active)
            return;
        for (std::size_t slot = 0; slot < m_actors.size(); ++slot)
        {
            m_actors[slot].byteE8 = m_byteE8[slot];
            m_actors[slot].light = m_light[slot];
        }
        m_active = false;
    }

private:
    std::span<Kernel::ActorState> m_actors;
    std::array<std::uint8_t, Kernel::ActorPoolSize> m_byteE8{};
    std::array<glm::vec3, Kernel::ActorPoolSize> m_light{};
    bool m_active = false;
};

// The WndProc: WM_RBUTTONDOWN clears 0x7d36840 and sets 0x7d36880 (with 0x7d3685c at 0, as the press always sees it:
// the previous WM_RBUTTONUP cleared it) and 0x7d3685c; WM_RBUTTONUP clears both and, if 0x7d3685c was set, sets
// 0x7d36840. 0x7d36849 is the left double click and is published separately.
void LatchTheRightButton(Ui::GameUiState& ui, const Input::InputState& input)
{
    const bool down = input.IsDown(Input::MouseButton::Right);
    const bool pressed = input.WasPressed(Input::MouseButton::Right);
    if (pressed)
        ui.rightReleased = false;
    if (!down && (ui.rightDown || pressed))
        ui.rightReleased = true;
    ui.rightClick = down && (ui.rightClick || pressed);
    ui.rightDown = down && (ui.rightDown || pressed);
}

// What the game dialogs ask for: the F3 30 and the F1 02 through the session (without a server, a warning to the
// log), Data\Macro.txt and the log.
class SceneUiRequests final : public Ui::IGameUiRequests
{
public:
    SceneUiRequests(Session::ServerSession* session, Core::Log& log, const std::filesystem::path& dataRoot)
        : m_session(session), m_log(log), m_dataRoot(dataRoot)
    {
    }

    void SendOptionData(const Protocol::Player::OptionBody& body) override
    {
        if (m_session == nullptr)
        {
            m_log.Warning("no se manda el F3 30: no hay servidor");
            return;
        }
        if (auto sent = Player::Out::SendOptionData(m_session->WorldSender(), body); !sent.HasValue())
            m_log.Warning("no se manda el F3 30: {}", sent.Error());
    }

    void RequestLogout(std::uint8_t kind) override
    {
        if (m_session == nullptr)
        {
            m_log.Warning("no se pide la salida (F1 02 con {}): no hay servidor", kind);
            return;
        }
        m_session->RequestLogout(kind);
    }

    void SendGuildPacket(Protocol::Outgoing packet) override
    {
        if (m_session == nullptr)
        {
            m_log.Warning("no se manda el paquete del gremio: no hay servidor");
            return;
        }
        static_cast<void>(m_session->WorldSender().Send(std::move(packet)));
    }

    void SendGamePacket(Protocol::Outgoing outgoing) override
    {
        if (m_session == nullptr)
        {
            m_log.Warning("no sale el paquete del comercio, la party o el duelo: no hay servidor");
            return;
        }
        static_cast<void>(m_session->WorldSender().Send(std::move(outgoing)));
    }

    void SendWindowClose() override
    {
        if (m_session == nullptr)
        {
            m_log.Warning("no se cierra la ventana (C1 03 31): no hay servidor");
            return;
        }
        Npc::Out::SendWindowClose(m_session->WorldSender());
    }

    void SendSetQuest(std::uint8_t quest, std::uint8_t state) override
    {
        if (m_session == nullptr)
        {
            m_log.Warning("no se manda el A2 de la misión {}: no hay servidor", quest);
            return;
        }
        Quests::Out::SendSetQuest(m_session->WorldSender(), quest, state);
    }

    void SendFriendPacket(Protocol::Outgoing packet) override
    {
        if (m_session == nullptr)
        {
            m_log.Warning("no se manda el paquete de los amigos: no hay servidor");
            return;
        }
        static_cast<void>(m_session->WorldSender().Send(std::move(packet)));
    }

    // 0x61c170: fopen("wt") creates the file or empties it. What the macros save does not go to the log.
    Core::Expected<void, std::string> SaveMacros(std::string_view content) override
    {
        return Tables::WriteMacroFile(m_dataRoot, content);
    }

    void Log(std::string_view line) override
    {
        m_log.Info("{}", line);
    }

private:
    Session::ServerSession* m_session;
    Core::Log& m_log;
    const std::filesystem::path& m_dataRoot;
};

// WM_MOUSEWHEEL (0x4b4c19) writes the wheel of the last message; without messages, the previous one stays.
void LatchTheWheel(Ui::GameUiState& ui, const Input::InputState& input)
{
    if (const float notches = input.LastWheel(); notches != 0.0f)
        ui.wheel = static_cast<std::int32_t>(notches);
}
} // namespace

Core::Expected<void, std::string> StepTheDialogs(GameFrame& frame)
{
    const Input::InputState& input = *frame.input;
    // Enter does not let the scene in without both.
    if (frame.context.world == nullptr || frame.context.cloth == nullptr)
        return {};
    Kernel::WorldRuntime& runtime = frame.context.world->Runtime();
    // The mouse messages the WndProc handled before this turn of the WinMain loop.
    const Ui::Point mouse = Ui::MouseIn640x480(input, frame.screen);
    const Input::MouseMessageState& mouseMessages = input.MouseMessages();
    Kernel::LatchTheLeftRelease(runtime.mouse, mouseMessages.leftPress, mouseMessages.leftRelease,
                                mouseMessages.leftDown, mouse.x, mouse.y);
    Kernel::LatchTheLeftButton(runtime.mouse, mouseMessages.leftPress, mouseMessages.leftDown);
    if (const std::optional<bool> doubleClick = input.TakeDoubleClickMessage(); doubleClick.has_value())
        runtime.ui.doubleClick = *doubleClick;
    LatchTheRightButton(runtime.ui, input);
    LatchTheWheel(runtime.ui, input);
    // The text, editing and composition events, in the order InputState handled them.
    if (auto typed = Chat::TypeTheGameInput(ChatContext(frame), input.TextInputEvents()); !typed.HasValue())
        return typed;
    // 0x637c4a..0x637c5c: with 0x5762eb4 at 0 (nobody grabbed the mouse: the chat record or an old window) and scene 5,
    // 0x623e70 before the scene's logic (0x636290), with the world loaded or not.
    if (runtime.ui.capture != 0)
        return {};
    SceneUiRequests requests(frame.session, frame.context.log, frame.context.dataRoot);
    std::optional<std::uint8_t> chosenSlot;
    if (frame.session != nullptr)
    {
        if (const Protocol::FrontEnd::CharacterEntry* chosen = frame.session->ChosenCharacter(); chosen != nullptr)
            chosenSlot = chosen->slot;
    }
    const Items::InventoryServices inventory = InventoryContext(frame);
    return Hud::StepTheGameDialogs(Ui::GameUiContext{.world = *frame.context.world,
                                                     .random = frame.context.cloth->random,
                                                     .input = input,
                                                     .mouseX = mouse.x,
                                                     .mouseY = mouse.y,
                                                     .measure = frame.context.textMeasure,
                                                     .screen = frame.screen,
                                                     .texts = frame.texts,
                                                     .chosenSlot = chosenSlot,
                                                     .requests = &requests,
                                                     .inventory = &inventory,
                                                     .worldEntry = frame.context.worldEntry,
                                                     .sendNpcWindow = NpcWindowSenderOf(frame.session),
                                                     .terrain = &MapTerrain(frame)});
}

Core::Expected<void, std::string> StepTheUi(GameFrame& frame)
{
    const Input::InputState& input = *frame.input;
    const Ui::Point mouse = Ui::MouseIn640x480(input, frame.screen);
    SceneUiRequests requests(frame.session, frame.context.log, frame.context.dataRoot);
    const Chat::GameChatContext chat = ChatContext(frame);
    const Items::InventoryServices inventory = InventoryContext(frame);
    // timeGetTime() of the banner's seconds (0x46ada0): the scene clock in ms.
    const std::uint32_t systemTime = SystemTimeOf(frame);
    return Hud::StepTheGameUi(Ui::GameUiContext{.world = *frame.context.world,
                                                .random = frame.context.cloth->random,
                                                .input = input,
                                                .mouseX = mouse.x,
                                                .mouseY = mouse.y,
                                                .measure = frame.context.textMeasure,
                                                .screen = frame.screen,
                                                .chat = &chat,
                                                .texts = frame.texts,
                                                .requests = &requests,
                                                .systemTime = systemTime,
                                                .inventory = &inventory,
                                                .itemSetTables = frame.chatTables.itemSetTables,
                                                .skills = frame.skills,
                                                .worldEntry = frame.context.worldEntry,
                                                .sendNpcWindow = NpcWindowSenderOf(frame.session),
                                                .terrain = &MapTerrain(frame)});
}

Npc::NpcWindowSender NpcWindowSenderOf(Session::ServerSession* session)
{
    if (session == nullptr)
        return {};
    return [session](Protocol::Outgoing packet) { return session->WorldSender().Send(std::move(packet)); };
}

Chat::GameChatContext ChatContext(GameFrame& frame)
{
    Session::ServerSession* session = frame.session;
    return Chat::GameChatContext{
        .world = *frame.context.world,
        .random = frame.context.cloth->random,
        .texts = frame.texts,
        .items = frame.items,
        .setOptions = frame.chatTables.setOptions,
        .filter = frame.chatTables.filter,
        .filterName = frame.chatTables.filterName,
        .measure = frame.context.textMeasure,
        .screen = frame.screen,
        .send = session != nullptr
                    ? Chat::ChatSender([session](Protocol::Outgoing packet)
                                       { static_cast<void>(session->WorldSender().Send(std::move(packet))); })
                    : Chat::ChatSender{},
        .clipboard = frame.context.clipboard,
        .models = frame.models,
        .faunaModels = &LoadedFaunaModels(frame),
        .requestAGuildJoin = Hud::RequestAGuildJoin,
        .requestAGuildRelation = Hud::RequestAGuildRelation,
        .requestATrade = Social::RequestATradeFromTheChat,
        .requestAParty = Social::RequestAPartyFromTheChat,
        .requestADuel = Social::RequestADuelFromTheChat,
        .requestShopItems = Social::RequestTheShopItemsFromTheChat};
}

Items::InventoryServices InventoryContext(GameFrame& frame)
{
    Items::InventoryServices services = frame.context.worldEntry != nullptr
                                            ? Items::InventoryServicesOf(*frame.context.worldEntry)
                                            : Items::InventoryServices{};
    if (frame.context.worldEntry == nullptr)
    {
        services.items = frame.items;
        services.texts = frame.texts;
    }
    if (Session::ServerSession* session = frame.session; session != nullptr)
    {
        services.sendItemMove = [session](const Protocol::Items::ItemMove& move)
        { return Items::Out::SendItemMove(session->WorldSender(), move); };
        // The 23, the 22 and the 26.
        services.sendDrop = [session](const Protocol::Items::Drop& drop)
        { return Items::Out::SendDrop(session->WorldSender(), drop); };
        services.sendPickUp = [session](std::uint16_t index)
        { return Items::Out::SendPickUp(session->WorldSender(), index); };
        services.sendUseItem = [session](const Protocol::Items::UseItem& use)
        { return Items::Out::SendUseItem(session->WorldSender(), use); };
        // The trade's 3C, sent by picking up and dropping in its grid.
        services.sendGamePacket = [session](Protocol::Outgoing packet)
        { static_cast<void>(session->WorldSender().Send(std::move(packet))); };
    }
    services.pickTheGround = [&frame] { return GroundUnderTheMouse(frame); };
    return services;
}

Core::Expected<void, std::string> DrawTheInterface(GameFrame& frame, Render::Frame::SceneCanvas& canvas,
                                                   const Kernel::GameProjection* projection)
{
    Kernel::WorldRuntime& runtime = frame.context.world->Runtime();
    const Input::InputState noInput;
    const Input::InputState& input = frame.context.input != nullptr ? *frame.context.input : noInput;
    // 0x637641: 0x59ec80, the frame's picking. A MuRet intermediate draw runs it on the copies: the rand(), the own
    // record's depth and the chosen ones.
    std::array<std::int32_t, 5> projectedTargets = runtime.selectedTargets;
    ProjectionTintRestore tintRestore(frame.context.world->Actors(), frame.projectingFrame);
    auto picked = Hud::PickInTheFrame(Hud::FramePickingContext{
        .world = *frame.context.world,
        .random = FrameCloth(frame).random,
        .ownRecordDepth = frame.projectingFrame ? frame.projection->ownRecordDepth : runtime.ownRecordDepth,
        .targets = frame.projectingFrame ? projectedTargets : runtime.selectedTargets,
        .altDown = input.IsDown(Input::Key::Alt),
        .ray = frame.mouseRay,
        .mouse = Ui::MouseIn640x480(input, canvas.screen),
        .cameraPosition = frame.drawnCamera.position,
        .pickingBoxes = frame.projectingFrame ? std::span(frame.projection->actorPickingBoxes)
                                              : std::span<Actors::ActorPickingBox>{},
        .floorItems = FrameTail(frame).floorItems,
        .objects = FrameObjects(frame),
        .terrain = &MapTerrain(frame)});
    tintRestore.Restore();
    if (!picked.HasValue())
        return picked;
    // The image 0x65dc30 loaded into slot 0x66a on reaching the map (0x63bd00): the packet has no GPU, so the first
    // draw that follows uploads it, on the real banner and not on an intermediate draw's copy.
    if (auto uploaded = Hud::UploadTheMapBanner(runtime.hud.mapBanner, frame.context.dataRoot, frame.context.textures);
        !uploaded.HasValue())
        return uploaded;
    // 0x637646..0x6376e6: the 2D pass, in this order (06 § El dibujo del juego). A MuRet intermediate draw draws with
    // the copies: the rand(), the access counts, the HUD globals, the Crywolf smoke and the sound.
    Kernel::ActorState& hero = frame.context.world->Hero();
    Ui::GameHudContext hud{
        .world = *frame.context.world,
        .random = FrameCloth(frame).random,
        .ownRecordDepth = frame.projectingFrame ? frame.projection->ownRecordDepth : runtime.ownRecordDepth,
        .cellXDepth = frame.projectingFrame ? frame.projection->heroXDepth : hero.cellXAccesses,
        .cellYDepth = frame.projectingFrame ? frame.projection->heroYDepth : hero.cellYAccesses,
        .hud = frame.projectingFrame ? frame.projection->hud : runtime.hud,
        .crywolfSandOverlay =
            frame.projectingFrame ? frame.projection->crywolfSandOverlay : runtime.crywolf.sandOverlay,
        .crywolfInterface = frame.projectingFrame ? &frame.projection->crywolfInterface : &runtime.crywolf.ui,
        .sound = frame.projectingFrame ? frame.projection->sound : runtime.lastSoundId,
        .soundRequest = !frame.projectingFrame ? std::function<void(Audio::SoundId)>{[&runtime](Audio::SoundId sound)
                                                                                     { runtime.RequestSound(sound); }}
                                               : std::function<void(Audio::SoundId)>{},
        .oldWindows = frame.projectingFrame ? &frame.projection->oldWindows : &runtime.oldWindows,
        .projecting = frame.projectingFrame,
        .projection = projection,
        .sprites = canvas.sprites,
        .text = canvas.text,
        .texts = frame.texts,
        .items = frame.items,
        .skills = frame.skills,
        .setOptions = frame.chatTables.setOptions,
        .setTypes = frame.chatTables.itemSetTables != nullptr ? &frame.chatTables.itemSetTables->types : nullptr,
        .worldClock = static_cast<float>(std::chrono::duration<double, std::milli>(canvas.frameClock).count()),
        .tickCount = Kernel::TickCountMs(canvas.frameClock),
        .mouse = Ui::MouseIn640x480(input, canvas.screen),
        .leftDown = input.MouseMessages().leftDown,
        .arrowHeld = Ui::AnArrowIsDown(input),
        .controlDown = input.IsDown(Input::Key::Ctrl),
        .chosenServer = frame.session != nullptr ? frame.session->ChosenServer() : std::nullopt,
        .guildMarks = &frame.guildMarks};
    if (frame.session != nullptr)
    {
        if (const auto* chosen = frame.session->ChosenCharacter(); chosen != nullptr)
            hud.chosenSlot = chosen->slot;
    }
    // 0x5ac120: the 3D pass of the UI items, with the item models, the global pose buffer and the frame's 0x60b3d0
    // contexts (or their copies in an intermediate draw). Without the library, no draw.
    Actors::Drawing::ItemSpecialDrawContext itemSpecial;
    Actors::Drawing::ItemDrawContext itemContext;
    std::optional<Items::UiItemResources> uiItems;
    if (frame.models != nullptr)
    {
        auto pass = Items::MakeUiItemPass(canvas.screen);
        if (!pass.HasValue())
            return Core::Unexpected(pass.Error());
        FillTheItemContexts(frame, itemSpecial, itemContext, canvas.frameClock, frame.projectingFrame ? 0 : 1);
        uiItems.emplace(Items::UiItemResources{.batch = canvas.models,
                                               .models = *frame.models,
                                               .poseCarry = FramePoseCarry(frame),
                                               .itemContext = itemContext,
                                               .frameClock = canvas.frameClock,
                                               .flushSprites = canvas.flushSprites,
                                               .flushModels = canvas.flushModels,
                                               .pass = pass.Value()});
        hud.uiItems = &*uiItems;
    }
    // 0x42403d: the pet tooltip's A9 goes through the game session, like the pet button's.
    if (Session::ServerSession* session = frame.session; session != nullptr && !frame.projectingFrame)
        hud.send = [session](Protocol::Outgoing packet)
        { static_cast<void>(session->WorldSender().Send(std::move(packet))); };
    // 0x637646: 0x6219b0 starts the 2D (gluOrtho2D and identity MODELVIEW, with push): SceneCanvas's batch.
    // 0x63764b: 0x4383f0, the 3D texts.
    Hud::WorldTextDrawContext worldTexts{.queue = runtime.worldTexts,
                                         .projection = projection,
                                         .sprites = canvas.sprites,
                                         .text = canvas.text,
                                         .hud = hud.hud,
                                         .projecting = frame.projectingFrame};
    if (auto drawn = Hud::DrawTheWorldTexts(worldTexts); !drawn.HasValue())
        return drawn;
    // 0x637650: 0x5bbbc0, the hover and Alt.
    Hud::GameHoverContext hover{.world = *frame.context.world,
                                .tail = FrameTail(frame),
                                .random = FrameCloth(frame).random,
                                .targets = frame.projectingFrame ? projectedTargets : runtime.selectedTargets,
                                .hud = hud.hud,
                                .altLatch = frame.projectingFrame ? frame.projection->altLatch
                                                                  : runtime.ui.keyLatches[Ui::AltVirtualKey],
                                .altNames = frame.projectingFrame ? frame.projection->altNames : runtime.ui.altNames,
                                .altDown = input.IsDown(Input::Key::Alt),
                                .sprites = canvas.sprites,
                                .text = canvas.text,
                                .projecting = frame.projectingFrame,
                                .texts = frame.texts,
                                .names = &hud};
    if (auto drawn = Hud::DrawTheHover(hover); !drawn.HasValue())
        return drawn;
    // 0x637660: 0x5a7320(1), the HUD, with 0x7d36899 at 0.
    if (auto drawn = Hud::DrawTheHud(hud); !drawn.HasValue())
        return drawn;
    // 0x637668: 0x5a7eb0, the time and the F3 24 outcome, even with the HUD hidden.
    if (auto drawn = Guild::DrawTheEventTimeAndOutcome(hud); !drawn.HasValue())
        return drawn;
    // 0x637673: 0x490390, the old windows, and 0x637680: the window list, always. A MuRet intermediate draw draws them
    // on its copy.
    Ui::OldWindowManager& oldWindows = frame.projectingFrame ? frame.projection->oldWindows : runtime.oldWindows;
    const Ui::OldWindowDrawContext windowContext{.sprites = canvas.sprites,
                                                 .text = canvas.text,
                                                 .dcFont = hud.hud.dcFont,
                                                 .textColors = hud.hud.textColors,
                                                 .arrowHeld = hud.arrowHeld};
    // 0x659290(1) takes no rand(): it can be checked before the window that asks for it.
    Ui::PanelRegistry panels(*frame.context.world, FrameCloth(frame).random);
    // The friends window's texts, the list with the keyboard arrows (0x5762ec0), the EDIT with the Windows focus
    // (GetFocus() of 0x468320: the old windows' one, with ChatFocus::OldWindow) and where the chat record goes
    // (0x6c7a88).
    const Ui::OldWindowTexts friendTexts = Messenger::OldWindowTextsOf(frame.texts);
    const bool editFocused = runtime.chatInput.focus == Ui::ChatFocus::OldWindow;
    // 0x49a1d0 and 0x498800 → 0x497c10: the letters' portrait, with SceneContext::worldEntry's set, the models (the
    // character's and, for the helper, the world's) and the frame's things, or their copies in an intermediate draw.
    // Without the set or the models, the portrait in view stops.
    std::optional<std::string> portraitPoseFailure;
    std::optional<Messenger::LetterPortraitDraw> portraitDraw;
    if (frame.models != nullptr && frame.context.worldEntry != nullptr)
    {
        const bool originalFrame = !frame.projectingFrame;
        portraitDraw.emplace(Messenger::LetterPortraitDraw{
            .hud = hud,
            .batch = canvas.models,
            .flushSprites = canvas.flushSprites,
            .flushModels = canvas.flushModels,
            .characters =
                Actors::Drawing::GameCharacterPass{
                    .dynamicLighting = &FrameLighting(frame),
                    .clothWorld = &FrameCloth(frame),
                    .frameClock = canvas.frameClock,
                    .originalFrames = originalFrame ? 1 : 0,
                    .sprites = &FrameSpritesForDraw(frame),
                    .poseCarry = &FramePoseCarry(frame),
                    .joints = FrameTail(frame).joints,
                    .particles = &FrameParticles(frame),
                    .effects = &FrameEffects(frame),
                    .itemContext = &itemContext,
                    .pace = originalFrame ? Models::OriginalFramePace::OncePerDraw
                                          : OriginalFramePaceOf(frame.context.pacing),
                    .onPose =
                        [&](std::uint16_t model, std::span<const Math::BoneTransform> bones,
                            const Models::ObjectTransform& transform, bool translated)
                    {
                        const auto published = Actors::Drawing::PublishPoseRaw(FramePoseCarry(frame), *frame.models,
                                                                               model, bones, transform, translated);
                        if (!published.HasValue() && !portraitPoseFailure)
                            portraitPoseFailure = published.Error();
                    },
                    .publishProjectedPose = true,
                    .poseBones = [&](std::uint16_t)
                    { return std::span<const Math::BoneTransform>(FramePoseCarry(frame).bones); },
                    .worldModels = frame.worldModelsMap ? &frame.worldModels : nullptr,
                    .fixedHeight = CameraState(frame).fixedHeight,
                    .terrain = &MapTerrain(frame),
                    .faunaModels = &LoadedFaunaModels(frame),
                    .drawBuffers = &frame.characterBuffers,
                    .hooks = &frame.characterDrawHooks,
                    .effectSpawner = &frame.effectSpawner},
            .helperModels = &frame.worldModels,
            .onHelperPose = [&](const Actors::Drawing::DrawnObject& object)
            { return Actors::Drawing::PublishPose(FramePoseCarry(frame), frame.worldModels, object, true); },
            .posedMeshes = [&]() { return std::span<const Models::SkinnedMesh>(FramePoseCarry(frame).meshes); },
            // timeGetTime (0x6b8544), from the Fenrirs' decal 0x14e: the draw clock in ms.
            .systemTime = [systemTime = static_cast<std::uint32_t>(
                               std::chrono::duration_cast<std::chrono::milliseconds>(canvas.frameClock).count())]()
            { return systemTime; },
            .globalPose = [&]() { return std::span<const Math::BoneTransform>(FramePoseCarry(frame).bones); },
            .originalFrame = originalFrame});
    }
    std::function<Core::Expected<void, std::string>(Ui::OldPortraitPart&)> drawThePortrait;
    if (portraitDraw)
        drawThePortrait = [&](Ui::OldPortraitPart& part) -> Core::Expected<void, std::string>
        {
            auto drawn = Messenger::DrawTheLetterPortrait(part, *portraitDraw, *frame.context.worldEntry);
            if (drawn.HasValue() && portraitPoseFailure)
                return Core::Unexpected(*portraitPoseFailure);
            return drawn;
        };
    // An intermediate pass starts from the same state as its copy of the manager and publishes no network effects.
    Ui::GameUiState projectedUi = runtime.ui;
    Kernel::MouseState projectedMouse = runtime.mouse;
    Ui::ChatFocus projectedFocus = runtime.chatInput.focus;
    Ui::GameUiState& drawUi = frame.projectingFrame ? projectedUi : runtime.ui;
    Kernel::MouseState& drawMouse = frame.projectingFrame ? projectedMouse : runtime.mouse;
    Ui::ChatFocus& drawFocus = frame.projectingFrame ? projectedFocus : runtime.chatInput.focus;
    const Ui::OldWindowGlobals drawGlobals{
        .leftHeld = drawMouse.leftHeld,
        .leftClick = drawMouse.pendingClick,
        .releasedClick = drawMouse.releasedClick,
        .mouseOnUi = drawUi.mouseOnUi,
        .hovered = drawUi.hovered,
        .capture = drawUi.capture,
        .pressedButton = drawUi.pressedButton,
        .keyboardFocus = drawFocus,
        .sound = frame.projectingFrame ? frame.projection->sound : runtime.lastSoundId,
        .focusedList = drawUi.focusedList,
        .wheel = drawUi.wheel,
        .rightClick = drawUi.rightClick,
        .doubleClick = drawUi.doubleClick,
        .mouseUpdateTime = &drawMouse.updateTime,
        .mouseUpdateTimeMax = &drawMouse.updateTimeMax,
        .soundRequest = !frame.projectingFrame ? std::function<void(Audio::SoundId)>{[&runtime](Audio::SoundId sound)
                                                                                     { runtime.RequestSound(sound); }}
                                               : std::function<void(Audio::SoundId)>{}};
    const Ui::OldWindowMeasure drawMeasure{.measure = canvas.text, .dcFont = hud.hud.dcFont, .screen = canvas.screen};
    SceneUiRequests drawRequests(frame.session, frame.context.log, frame.context.dataRoot);
    Ui::OldWindowStepView drawStep{.mouseX = hud.mouse.x,
                                   .mouseY = hud.mouse.y,
                                   .keyEdge = [&drawUi, &input](std::uint8_t key)
                                   { return Ui::OldWindowKeyEdge(drawUi, input, key); },
                                   .chatOpen = drawUi.chatOpen,
                                   .texts = &friendTexts,
                                   .measure = &drawMeasure,
                                   .send =
                                       [&frame, &drawRequests](const Ui::FriendSend& send)
                                   {
                                       if (!frame.projectingFrame)
                                           drawRequests.SendFriendPacket(Messenger::FriendPacketOf(send));
                                   }};
    // The rest the step reads from the game, like the UI's (the portrait, the saved letter, the filter): a command that
    // arrives in the draw (0x45aa50) cannot find less than in the step.
    const Chat::GameChatContext drawChat = ChatContext(frame);
    std::optional<std::uint8_t> drawChosenSlot;
    if (frame.session != nullptr)
    {
        if (const Protocol::FrontEnd::CharacterEntry* chosen = frame.session->ChosenCharacter(); chosen != nullptr)
            drawChosenSlot = chosen->slot;
    }
    Hud::LendTheGameHooks(drawStep,
                          Ui::GameUiContext{.world = *frame.context.world,
                                            .random = frame.context.cloth->random,
                                            .input = input,
                                            .mouseX = hud.mouse.x,
                                            .mouseY = hud.mouse.y,
                                            .measure = frame.context.textMeasure,
                                            .screen = frame.screen,
                                            .chat = &drawChat,
                                            .texts = frame.texts,
                                            .chosenSlot = drawChosenSlot,
                                            .requests = &drawRequests,
                                            .worldEntry = frame.context.worldEntry,
                                            .terrain = &MapTerrain(frame)},
                          !frame.projectingFrame);
    drawStep.field78abaac = drawUi.field78abaac;
    const Ui::OldWindowDrawView windowView{.mouseX = hud.mouse.x,
                                           .mouseY = hud.mouse.y,
                                           .leftClick = runtime.mouse.pendingClick,
                                           .friendsOpen = panels.IsOpen(Ui::FriendsPanel),
                                           .texts = &friendTexts,
                                           .focusedList = runtime.ui.focusedList,
                                           .focusedEdit = editFocused ? oldWindows.focusedEdit : 0,
                                           .chatPlacement = runtime.ui.chatModes.placement,
                                           .portrait = drawThePortrait,
                                           .globals = &drawGlobals,
                                           .stepView = &drawStep};
    if (auto windows = Ui::DrawTheOldWindows(oldWindows, windowContext, windowView); !windows.HasValue())
        return windows;
    if (auto list = Ui::DrawTheWindowList(oldWindows, windowContext, windowView); !list.HasValue())
        return list;
    // 0x637683: 0x5f37f0, the duel request, with 0x78abad9, which the AC sets.
    if (auto duel = Social::DrawTheDuelRequest(hud); !duel.HasValue())
        return duel;
    // 0x637696: 0x62db60, the dialogs, in scene 5.
    if (auto dialogs = Hud::Dialogs::DrawTheGameDialogs(hud); !dialogs.HasValue())
        return dialogs;
    // 0x63769b: 0x5f7bc0, the tooltips.
    if (auto tooltips = Tooltips::DrawTheTooltips(hud); !tooltips.HasValue())
        return tooltips;
    // 0x6376a0..0x6376b6: the notices and, with the chat record in its window, the old area.
    Chat::DrawTheMessages(*frame.context.world, hud.hud, canvas.sprites, canvas.text, hud.mouse, true);
    // 0x6376bb: 0x5b0550, the overlays.
    if (auto overlays = Hud::DrawTheOverlays(hud); !overlays.HasValue())
        return overlays;
    // 0x6376c6: 0x40eca0, the set label, with +0x9305 (the chat opens it with its name).
    if (auto label = Tooltips::DrawTheSetLabel(hud); !label.HasValue())
        return label;
    // 0x6376cb: 0x65ee60 → 0x65fe00, the new UI.
    // 0x6376d7: 0x5ac2d0, the cursor, 0x6376dc: 0x633110, the dialog's 3D item, with this frame's world far
    // (0x6d5d44), and 0x6376e1: the cursor again, the same quad.
    if (auto cursor = Hud::DrawTheGameCursor(hud); !cursor.HasValue())
        return cursor;
    if (auto item = Hud::DrawTheDialogItem(hud, frame.drawnCamera.farPlane); !item.HasValue())
        return item;
    if (auto cursor = Hud::DrawTheGameCursor(hud); !cursor.HasValue())
        return cursor;
    // 0x6376e6: 0x621a90 and 0x620fc0 close the 2D: whoever presents the frame draws the batch.
    return {};
}
} // namespace Client::Scenes
