#include "M1Qualification.h"

#include "CharacterSetup.h"
#include "ExecutableDirectory.h"
#include "HostBoot.h"
#include "M1CustomDbRoundTrip.h"
#include "M1OwnerLock.h"
#ifdef MYDLL_M1_GUILD_QUALIFICATION
#include "M1GuildAttachment.h"
#endif
#ifdef MYDLL_M3_SHOP_QUALIFICATION
#include "NpcShopQualification.h"
#endif
#include "Protocol/DataServerCharacter.h"
#include "Protocol/Selection.h"
#include "Protocol/WorldEntry.h"
#include "RunIdentity.h"
#include "SelectionGateway.h"
#include "WindowObservation.h"

#ifdef MYDLL_M2_WALK_QUALIFICATION
#include "Protocol/WorldMovement.h"
#endif
#ifdef MYDLL_M2_PAIR_QUALIFICATION
#include "Protocol/PlayerViewport.h"
#endif

#include <new>
#include <stdio.h>
#include <string.h>

namespace MyDll
{
namespace Boot
{
namespace
{
namespace DS = Protocol::DataServer;

// 06-selection-native-integration § Native character lifetime boundaries
const DWORD SetCharacterReturn = 0x0045c340;
const DWORD StockWindowBody = 0x0048fd80;
const DWORD StockWindowThunk = 0x0040218a;
const DWORD StockSetup = 0x0045c370;
const DWORD StockJoinRequest = 0x00417970;
const DWORD StockJoinEncodeCall = 0x00417a10;
const DWORD StockPostRelay = 0x0045c349;
const DWORD StockCloseRelay = 0x004602a8;
const unsigned ObjectStride = 0xd0c;
const unsigned ObjectConnected = 0x04;
const unsigned ObjectSocket = 0x10;
const unsigned ObjectAccount = 0x5f;
const unsigned ObjectName = 0x6a;
const unsigned ObjectMap = 0xd9;
const unsigned ObjectLeadership = 0xcdc;
const unsigned RequestName = 4;
const unsigned RosterAccount = 0x0d;
const unsigned RosterCount = 6;
const unsigned RosterName = 1;
const UINT RequestDelayMs = 650;
const DWORD PendingBudgetMs = 4000;
const unsigned FirstSlot = 0x12c0;
const unsigned EndSlot = 0x15de;
const unsigned WorldSkillList = 0x11;
const unsigned CurrentLife = 0x26;
const unsigned CurrentMana = 0x27;
const unsigned CharacterPrelude = 0x0f;
const unsigned FixtureTagBytes = 6;
const unsigned ValidCellOffset = 0x34;
const unsigned LevelCellOffset = 0x2c;
#if defined(MYDLL_M1_ENTRY_QUALIFICATION) || defined(MYDLL_M2_PAIR_QUALIFICATION)
// 13-world-wire § Bounded candidate purchase
const unsigned ObjectInventory = 0xc24;
const unsigned ItemStride = 0x84;
const unsigned ItemTypeOffset = 6;
#endif
#ifdef MYDLL_M1_ENTRY_QUALIFICATION
const unsigned ItemTranslationOffset = 0x79;
#endif
#if defined(MYDLL_M2_PAIR_QUALIFICATION) || defined(MYDLL_M1_GUILD_QUALIFICATION)
const unsigned FixtureCount = 2;
const unsigned AdmissionLimit = 1;
#else
const unsigned FixtureCount = 1;
const unsigned AdmissionLimit = 2;
#endif
#ifdef MYDLL_M2_PAIR_QUALIFICATION
// 13-world-wire § Two-fixture qualification profile
const unsigned ObjectTargetX = 0xea;
const unsigned ObjectTargetY = 0xec;
const unsigned ObjectAuthority = 0x174;
const unsigned ObjectGuildNumber = 0x264;
const unsigned ObjectAttackRange = 0x2cc;
const unsigned ObjectViewRange = 0x2d0;
const unsigned AppearanceItemSlots = 9;
const unsigned EmptyItem = 0xffff;
const unsigned HighByteScale = 0x100;
#endif
#ifdef MYDLL_M1_GUILD_QUALIFICATION
// 06-selection-native-integration § Original guild relogin.
const unsigned DeviasMap = 2;
const unsigned ObjectGuildNumber = 0x264;
const unsigned ObjectGuildPointer = 0x268;
const unsigned ObjectGuildName = 0x26c;
char s_fixtureGuild[Protocol::GuildNameBytes + 1];
#endif
#if defined(MYDLL_M3_MARKET_QUALIFICATION)
const char QualificationDirectory[] = "\\MuRetM3Catalog\\F1QualifiedGameServer\\";
#elif defined(MYDLL_M3_SHOP_QUALIFICATION)
const char QualificationDirectory[] = "\\MuRetM3Shop\\F1QualifiedGameServer\\";
#elif defined(MYDLL_M1_RELAY_QUALIFICATION)
const char QualificationDirectory[] = "\\MuRetM1Timing\\F1QualifiedGameServer\\";
#elif defined(MYDLL_M1_ENTRY_QUALIFICATION)
const char QualificationDirectory[] = "\\MuRetM0M1\\F1QualifiedGameServer\\";
#else
const char QualificationDirectory[] = "\\F1QualifiedGameServer\\";
#endif
const char FixtureIni[] = "m1-f1-qualification.ini";

enum EntryStage
{
    AwaitJoin,
    AwaitInventory,
    AwaitSkills,
    EntryComplete
};

union BindingStorage
{
    void* alignment;
    unsigned char bytes[sizeof(CharacterLoadBinding)];
};

struct Fixture
{
    DS::ExpectedCharacterReply expected;
    bool armed;
    bool revoked;
    bool waiting;
    bool inStock;
    bool postPending;
    bool postInFlight;
    bool nativeRetired;
    bool readyToSend;
    EntryStage entryStage;
    unsigned admissions;
    unsigned long connectionEpoch;
    unsigned long transportGeneration;
    DWORD requestAt;
    DWORD socket;
    UINT timer;
    CharacterCell cell;
    CharacterLoadBinding* binding;
    CharacterLoadTicket ticket;
    BindingStorage bindingStorage;
#ifdef MYDLL_M1_GUILD_QUALIFICATION
    bool guildSent;
#endif
#ifdef MYDLL_M1_ASYNC_QUALIFICATION
    M1F1Job f1Job;
    UINT f1Timer;
#endif
#ifdef MYDLL_M1_SAVE_QUALIFICATION
    M1F4Job f4Job;
#endif
#ifdef MYDLL_M2_PAIR_QUALIFICATION
    bool peerViewportFormatted;
#endif
};

Fixture s_fixtures[FixtureCount];
bool s_entry;
unsigned long s_nextEpoch;
unsigned long s_nextTransportGeneration;
unsigned long s_greetings[EndSlot - FirstSlot];
CRITICAL_SECTION s_owner;

#ifdef MYDLL_M2_WALK_QUALIFICATION
const unsigned WalkReceiptLimit = 8;
unsigned s_walkRequestsRecorded;
unsigned s_walkUpdatesRecorded;
#endif

typedef void(__cdecl* NativeJoinRequest)(unsigned char*, int);

unsigned long ReadDword(const unsigned char* address)
{
    unsigned long value;
    memcpy(&value, address, sizeof(value));
    return value;
}

unsigned short ReadWord(const unsigned char* address)
{
    unsigned short value;
    memcpy(&value, address, sizeof(value));
    return value;
}

void Record(const char* stage, unsigned slot, unsigned long first = 0, unsigned long second = 0)
{
    RunIdentity run;
    if (!ReadRunIdentity(run))
        return;
    char path[64];
    FormatRunPath(path, "m1-f1", "log", run);
    FILE* file = fopen(path, "ab");
    if (!file)
        return;
    fprintf(file, "%s slot=%u first=%lu second=%lu\r\n", stage, slot, first, second);
    fclose(file);
}

bool CopyOwnBytes(void* dest, DWORD address, DWORD size)
{
    SIZE_T read = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address), dest, size, &read) &&
           read == size;
}

bool HasCode(DWORD address, const unsigned char* expected, DWORD size)
{
    unsigned char actual[16];
    return size <= sizeof(actual) && CopyOwnBytes(actual, address, size) && !memcmp(actual, expected, size);
}

#ifdef MYDLL_M1_GUILD_QUALIFICATION
bool PinnedGuildNodeLayout()
{
    const unsigned char used[] = {0x8a, 0x88, 0x43, 0x05, 0, 0};
    const unsigned char index[] = {0x66, 0x89, 0x94, 0x41, 0x7b, 0x04, 0, 0};
    const unsigned char warState[] = {0x8a, 0x88, 0x60, 0x06, 0, 0};
    return HasCode(0x0045130b, used, sizeof(used)) && HasCode(0x0045133e, index, sizeof(index)) &&
           HasCode(0x0042c9a7, warState, sizeof(warState));
}
#endif

bool PinnedCallSites()
{
#ifdef MYDLL_M1_GUILD_QUALIFICATION
    if (!PinnedGuildNodeLayout())
        return false;
#endif
    const unsigned char characterCall[] = {0xff, 0x15, 0x24, 0x2f, 0x31, 0x07, 0x90};
    const unsigned char windowRelay[] = {0xa1, 0x24, 0x2f, 0x31, 0x07, 0x85, 0xc0, 0x74, 0x02, 0xff, 0xe0};
    const unsigned char windowThunk[] = {0xe9, 0xf1, 0xdb, 0x08, 0x00};
    const unsigned char stockSetup[] = {0x55, 0x8b, 0xec, 0x81, 0xec, 0xbc, 0x00, 0x00, 0x00};
    const unsigned char stockJoin[] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x68, 0x53, 0x56, 0x57};
    const unsigned char joinEncodesName[] = {0xe8, 0xc7, 0x9b, 0xfe, 0xff};
    const unsigned char postCall[] = {0xa1, 0x14, 0x2f, 0x31, 0x07, 0x85, 0xc0, 0x74,
                                      0x07, 0x8b, 0x4c, 0x24, 0x08, 0x51, 0xff, 0xd0};
    const unsigned char closeCall[] = {0xa1, 0x18, 0x2f, 0x31, 0x07, 0x85, 0xc0, 0x74,
                                       0x07, 0x8b, 0x4c, 0x24, 0x04, 0x51, 0xff, 0xd0};
    return HasCode(SetCharacterReturn - 6, characterCall, sizeof(characterCall)) &&
           HasCode(0x0048fa40, windowRelay, sizeof(windowRelay)) &&
           HasCode(StockWindowThunk, windowThunk, sizeof(windowThunk)) &&
           HasCode(StockSetup, stockSetup, sizeof(stockSetup)) &&
           HasCode(StockJoinRequest, stockJoin, sizeof(stockJoin)) &&
           HasCode(StockJoinEncodeCall, joinEncodesName, sizeof(joinEncodesName)) &&
           HasCode(StockPostRelay, postCall, sizeof(postCall)) &&
           HasCode(StockCloseRelay, closeCall, sizeof(closeCall));
}

bool NormalWindowOwner()
{
    const WindowProcedureSample window = ReadGameServerWindowProcedure();
    return window.ownWindow && !window.unicode && window.classProcedure == StockWindowThunk &&
           window.windowProcedure == StockWindowThunk &&
           GetWindowThreadProcessId(window.window, NULL) == GetCurrentThreadId();
}

bool ReadFixtureTag(char (&tag)[FixtureTagBytes + 2])
{
    char path[MAX_PATH];
    DWORD directory = 0;
    const unsigned suffixBytes = sizeof(QualificationDirectory) - 1;
    if (!ExecutableDirectory(path, directory) || directory < suffixBytes ||
        sizeof(FixtureIni) > sizeof(path) - directory)
        return false;
    path[directory] = 0;
    if (lstrcmpiA(path + directory - suffixBytes, QualificationDirectory) != 0)
        return false;
    memcpy(path + directory, FixtureIni, sizeof(FixtureIni));
    if (GetPrivateProfileStringA("Fixture", "Tag", "", tag, sizeof(tag), path) != FixtureTagBytes)
        return false;
    const unsigned entry = GetPrivateProfileIntA("Fixture", "Entry", 0, path);
    if (entry > 1)
        return false;
    s_entry = entry == 1;
#ifdef MYDLL_M1_RELAY_QUALIFICATION
    if (!s_entry || !ConfigureM1F1Relay(path))
        return false;
#endif
#ifdef MYDLL_M1_GUILD_QUALIFICATION
    if (!s_entry || GetPrivateProfileIntA("Fixture", "Guild", 0, path) != 1)
        return false;
#endif
#ifdef MYDLL_M1_SAVE_QUALIFICATION
    if (!s_entry || GetPrivateProfileIntA("Fixture", "Save", 0, path) != 1)
        return false;
#endif
#ifdef MYDLL_M2_WALK_QUALIFICATION
    if (!s_entry || GetPrivateProfileIntA("Fixture", "Walk", 0, path) != 1)
        return false;
#endif
#ifdef MYDLL_M2_PAIR_QUALIFICATION
    if (GetPrivateProfileIntA("Fixture", "Pair", 0, path) != 1)
        return false;
#endif
#ifdef MYDLL_M3_SHOP_QUALIFICATION
    if (!s_entry || GetPrivateProfileIntA("Fixture", "Shop", 0, path) != 1)
        return false;
#endif
    for (unsigned i = 0; i < FixtureTagBytes; ++i)
        if (!strchr("0123456789abcdef", tag[i]))
            return false;
    return true;
}

const unsigned char* Row(unsigned slot)
{
    return GameServer102iObjects() + slot * ObjectStride;
}

Fixture* FixtureForSlot(unsigned slot)
{
    for (unsigned i = 0; i < FixtureCount; ++i)
    {
        if (s_fixtures[i].admissions && s_fixtures[i].expected.index == slot)
            return &s_fixtures[i];
    }
    return NULL;
}

unsigned FixtureMap(const Fixture& fixture)
{
#ifdef MYDLL_M1_GUILD_QUALIFICATION
    return &fixture == &s_fixtures[0] ? DeviasMap : 0;
#else
    (void)fixture;
    return 0;
#endif
}

bool MatchingRow(const Fixture& fixture, CharacterSlotState expected)
{
    const unsigned index = fixture.expected.index;
    const unsigned char* row = Row(index);
    if (fixture.revoked || ReadDword(row) != index || s_greetings[index - FirstSlot] != fixture.connectionEpoch ||
        ReadDword(row + ObjectConnected) != static_cast<unsigned long>(expected) ||
        ReadDword(row + ObjectSocket) != fixture.socket ||
        memcmp(row + ObjectAccount, fixture.expected.account, DS::CharacterIdentityBytes))
        return false;
    return expected != CharacterSlotPlaying ||
           (row[ObjectMap] == FixtureMap(fixture) &&
            !memcmp(row + ObjectName, fixture.expected.character, DS::CharacterIdentityBytes));
}

bool StillOwnsPlayingRow(const void* context)
{
    return NormalWindowOwner() && MatchingRow(*static_cast<const Fixture*>(context), CharacterSlotPlaying);
}

CharacterCell& CellForFixture(Fixture& fixture)
{
    return fixture.cell;
}

#ifdef MYDLL_M1_SAVE_QUALIFICATION
void RecordSaveResult(unsigned slot, unsigned long epoch, M1F4Result result)
{
    const M1OwnerLock hold(s_owner);
    Record("F4_RESULT", slot, epoch, result);
}

void QueueSaveBeforeRetire(Fixture& fixture, unsigned slot)
{
    const unsigned char* const row = Row(slot);
    CharacterSaveRequest request;
    if (!fixture.binding || s_greetings[slot - FirstSlot] != fixture.connectionEpoch ||
        memcmp(row + ObjectAccount, fixture.expected.account, DS::CharacterIdentityBytes))
    {
        Record("F4_OWNER_MISMATCH", slot, fixture.connectionEpoch);
        return;
    }
    if (!fixture.binding->CaptureSave(fixture.ticket, ReadWord(row + ObjectLeadership), request))
    {
        Record("F4_SKIPPED", slot, fixture.connectionEpoch);
        return;
    }
    Record("F4_CLOSE_SOCKET", slot, fixture.connectionEpoch, ReadDword(row + ObjectSocket));
    const bool queued = StartM1F4Job(fixture.f4Job, slot, fixture.connectionEpoch, request, &RecordSaveResult);
    Record(queued ? "F4_QUEUED" : "F4_NOT_QUEUED", slot, fixture.connectionEpoch, sizeof(request));
}
#endif

bool RosterContainsFixture(const unsigned char* roster, const Fixture& fixture)
{
    if (memcmp(roster + RosterAccount, fixture.expected.account, DS::CharacterIdentityBytes))
        return false;
    unsigned matches = 0;
    for (unsigned i = 0; i < roster[RosterCount]; ++i)
        if (!memcmp(roster + Protocol::DbListHeaderBytes + i * Protocol::DbRowBytes + RosterName,
                    fixture.expected.character, DS::CharacterIdentityBytes))
            ++matches;
    return matches == 1;
}

Fixture* FixtureForRoster(const unsigned char* roster)
{
    for (unsigned i = 0; i < FixtureCount; ++i)
        if (RosterContainsFixture(roster, s_fixtures[i]))
            return &s_fixtures[i];
    return NULL;
}

void CALLBACK RequestFixtureCharacter(HWND, UINT, UINT timer, DWORD)
{
    unsigned slot = 0;
    unsigned char arguments[Protocol::SelectCharacterBytes] = {0};
    {
        const M1OwnerLock hold(s_owner);
        Fixture& fixture = s_fixtures[0];
        if (timer != fixture.timer)
            return;
        KillTimer(NULL, fixture.timer);
        fixture.timer = 0;
        slot = fixture.expected.index;
        if (!fixture.waiting || !NormalWindowOwner() || !MatchingRow(fixture, CharacterSlotSelecting))
        {
            Record("REQUEST_REFUSED", slot);
            return;
        }
        fixture.waiting = false;
        fixture.requestAt = GetTickCount();
        fixture.armed = true;
        memcpy(arguments + RequestName, fixture.expected.character, DS::CharacterIdentityBytes);
        Record("NATIVE_REQUEST", slot, fixture.connectionEpoch);
    }
    reinterpret_cast<NativeJoinRequest>(StockJoinRequest)(arguments, slot);
}

bool ValidatedReply(DWORD address, const Fixture& fixture, unsigned char (&copy)[DS::CharacterReplyBytes])
{
    return GetTickCount() - fixture.requestAt <= PendingBudgetMs && NormalWindowOwner() &&
           MatchingRow(fixture, CharacterSlotSelecting) && CopyOwnBytes(copy, address, sizeof(copy)) &&
           DS::MatchesCharacterReply(copy, sizeof(copy), fixture.expected) &&
           copy[DS::CharacterReplyMapOffset] == FixtureMap(fixture);
}

Fixture* AdmitNativePost(unsigned index)
{
    const M1OwnerLock hold(s_owner);
    Fixture* fixture = FixtureForSlot(index);
    if (!fixture || !fixture->postPending || !StillOwnsPlayingRow(fixture) || fixture->binding ||
        s_nextTransportGeneration == MAXDWORD)
        return NULL;
    fixture->postPending = false;
    const unsigned long lastSerial = 0;
    fixture->binding = new (fixture->bindingStorage.bytes) CharacterLoadBinding(
        GameServer102iObjects(), (index + 1) * ObjectStride, index, CellForFixture(*fixture), lastSerial);
    fixture->ticket = fixture->binding->AdmitAfterStock(1);
    fixture->postInFlight = fixture->ticket.serial != 0;
    Record(fixture->postInFlight ? "F14_ADMITTED" : "F14_REFUSED", index, fixture->connectionEpoch,
           fixture->ticket.serial);
    if (!fixture->postInFlight)
        return NULL;
    fixture->transportGeneration = ++s_nextTransportGeneration;
    return fixture;
}

int __stdcall QualifyNativeCharacter(DWORD frame, DWORD index)
{
    unsigned char copy[DS::CharacterReplyBytes];
    Fixture* fixture = NULL;
    {
        const M1OwnerLock hold(s_owner);
        fixture = FixtureForSlot(index);
        if (!fixture || !fixture->armed)
            return 0;
        fixture->armed = false;
        if (!ValidatedReply(frame, *fixture, copy))
        {
            Record("DS_REFUSED", index);
            return 0;
        }
        fixture->inStock = true;
    }
    Record("DS_MATCHED", index, sizeof(copy));
    const int loaded = SetUpCharacter(copy, sizeof(copy), index, reinterpret_cast<StockCharacterSetup>(StockSetup));
    const M1OwnerLock hold(s_owner);
    fixture->inStock = false;
    fixture->postPending = loaded != 0 && StillOwnsPlayingRow(fixture);
    Record(fixture->postPending ? "STOCK_ADMITTED" : "STOCK_REFUSED", index, loaded, fixture->connectionEpoch);
    return loaded;
}

bool Prelude(const unsigned char* packet, unsigned bytes)
{
    const bool shortFrame = bytes >= 4 && packet[0] == Protocol::ShortFrame && packet[1] == bytes;
    return shortFrame && ((packet[2] == CurrentLife && bytes == 7) || (packet[2] == CurrentMana && bytes == 8) ||
                          (packet[2] == CharacterPrelude && bytes == 4));
}

#ifdef MYDLL_M1_ENTRY_QUALIFICATION
bool ReadEntryInventory(unsigned index, Protocol::InventoryItem (&inventory)[Protocol::InventorySlots])
{
    unsigned char snapshot[Protocol::InventorySlots * ItemStride];
    const DWORD address = ReadDword(Row(index) + ObjectInventory);
    if (!address || address > MAXDWORD - (sizeof(snapshot) - 1) || !CopyOwnBytes(snapshot, address, sizeof(snapshot)))
        return false;
    for (unsigned slot = 0; slot < Protocol::InventorySlots; ++slot)
    {
        const unsigned char* item = snapshot + slot * ItemStride;
        inventory[slot].type = ReadWord(item + ItemTypeOffset);
        inventory[slot].translationFlags = item[ItemTranslationOffset];
    }
    return true;
}

unsigned FormatBoundInventory(const Fixture& fixture, const unsigned char* packet, unsigned bytes,
                              unsigned char (&out)[Protocol::MaxClientInventoryBytes])
{
    const unsigned index = fixture.expected.index;
    Protocol::InventoryItem inventory[Protocol::InventorySlots];
    if (!ReadEntryInventory(index, inventory) || !MatchingRow(fixture, CharacterSlotPlaying) ||
        !Protocol::InventoryListMatchesStockItems(packet, bytes, inventory))
    {
        Record("ENTRY_BAG_REFUSED", index, bytes, fixture.connectionEpoch);
        return 0;
    }
    const unsigned size = Protocol::TranslateInventory(packet, bytes, inventory, out);
    if (size)
        Record("ENTRY_BAG_MATCHED", index, (bytes - Protocol::InventoryHeaderBytes) / Protocol::StockInventoryRowBytes,
               fixture.connectionEpoch);
    return size;
}
#endif

unsigned FormatWorldEntry(Fixture& fixture, const unsigned char* packet, unsigned bytes,
                          unsigned char (&out)[Protocol::MaxClientInventoryBytes])
{
    unsigned char join[Protocol::MapJoinBytes];
    unsigned long previousTail = 0;
    if (fixture.entryStage == AwaitJoin &&
        Protocol::TranslateMapJoin(packet, bytes, ReadWord(Row(fixture.expected.index) + ObjectLeadership), join,
                                   previousTail))
    {
        fixture.entryStage = AwaitInventory;
        memcpy(out, join, sizeof(join));
        return sizeof(join);
    }
    if (fixture.entryStage == AwaitInventory)
    {
#ifdef MYDLL_M3_SHOP_QUALIFICATION
        const unsigned size = FormatNpcShopFixtureInventory(fixture.expected.index, packet, bytes, out, &Record);
#elif defined(MYDLL_M1_ENTRY_QUALIFICATION)
        const unsigned size = FormatBoundInventory(fixture, packet, bytes, out);
#else
        if (bytes != Protocol::InventoryHeaderBytes || packet[5] != 0)
            return 0;
        const Protocol::InventoryItem empty[Protocol::InventorySlots] = {0};
        const unsigned size = Protocol::TranslateInventory(packet, bytes, empty, out);
#endif
        if (size)
            fixture.entryStage = AwaitSkills;
        return size;
    }
    if (fixture.entryStage == AwaitSkills && bytes == 8 && packet[0] == Protocol::ShortFrame && packet[1] == bytes &&
        packet[2] == Protocol::Character && packet[3] == WorldSkillList && packet[4] == 1)
    {
        fixture.entryStage = EntryComplete;
        memcpy(out, packet, bytes);
        return bytes;
    }
    return 0;
}

#ifdef MYDLL_M1_GUILD_QUALIFICATION
bool ReadBoundMasterGuild(const Fixture& fixture, Protocol::UnalliedGuildEntry& out)
{
    const unsigned index = fixture.expected.index;
    const unsigned char* const row = Row(index);
    const DWORD address = ReadDword(row + ObjectGuildPointer);
    unsigned char node[GuildNodeFixtureBytes];
    return !memcmp(row + ObjectGuildName, s_fixtureGuild, sizeof(s_fixtureGuild)) && address &&
           address <= MAXDWORD - (sizeof(node) - 1) && CopyOwnBytes(node, address, sizeof(node)) &&
           ReadFixtureMasterGuild(index, ReadDword(row + ObjectGuildNumber), fixture.expected.character, s_fixtureGuild,
                                  node, out);
}
#endif

#ifdef MYDLL_M2_WALK_QUALIFICATION
bool WalkOwnerReady(const Fixture& fixture)
{
    return fixture.readyToSend && fixture.entryStage == EntryComplete && MatchingRow(fixture, CharacterSlotPlaying);
}

#ifdef MYDLL_M2_PAIR_QUALIFICATION
const Fixture& OtherFixture(const Fixture& recipient)
{
    return &recipient == &s_fixtures[0] ? s_fixtures[1] : s_fixtures[0];
}

bool ReadNeutralActor(const Fixture& fixture, Protocol::NeutralViewportActor& actor)
{
    const unsigned char* const row = Row(fixture.expected.index);
    if (ReadDword(row + ObjectAuthority) || ReadDword(row + ObjectGuildNumber))
        return false;
    const DWORD inventory = ReadDword(row + ObjectInventory);
    unsigned char appearance[AppearanceItemSlots * ItemStride];
    if (!inventory || !CopyOwnBytes(appearance, inventory, sizeof(appearance)))
        return false;
    for (unsigned i = 0; i < AppearanceItemSlots; ++i)
        if (ReadWord(appearance + i * ItemStride + ItemTypeOffset) != EmptyItem)
            return false;
    actor.index = static_cast<unsigned short>(fixture.expected.index);
    actor.effectFirst = row[ObjectViewRange];
    actor.effectSecond = row[ObjectAttackRange];
    return true;
}

unsigned FormatPeerViewport(Fixture& recipient, const unsigned char* packet, unsigned bytes, unsigned char* out)
{
    if (bytes != Protocol::StockSinglePlayerViewportBytes || !WalkOwnerReady(recipient))
        return 0;
    const Fixture& peer = OtherFixture(recipient);
    if (!WalkOwnerReady(peer))
        return 0;
    Protocol::NeutralViewportActor actor;
    unsigned char translated[Protocol::ClientSinglePlayerViewportBytes];
    if (!ReadNeutralActor(peer, actor) ||
        !Protocol::TranslateFixtureViewport(packet, bytes, actor, peer.expected.character, translated))
        return 0;
    memcpy(out, translated, sizeof(translated));
    if (!recipient.peerViewportFormatted)
    {
        recipient.peerViewportFormatted = true;
        Record("PAIR_VIEW_TX", recipient.expected.index, actor.index, recipient.connectionEpoch);
    }
    return sizeof(translated);
}
#endif

unsigned FormatWalkUpdate(const Fixture& recipient, const unsigned char* packet, unsigned bytes, unsigned char* out)
{
    unsigned char translated[Protocol::WalkUpdateBytes];
    if (bytes != sizeof(translated) || !WalkOwnerReady(recipient) ||
        !Protocol::TranslateWalkUpdate(packet, bytes, translated))
        return 0;
    const unsigned actor = Protocol::WalkUpdateIndex(translated);
    const Protocol::WalkUpdateCell target = Protocol::WalkUpdateDestination(translated);
#ifdef MYDLL_M2_PAIR_QUALIFICATION
    const Fixture& peer = OtherFixture(recipient);
    if (!WalkOwnerReady(peer) || (actor != recipient.expected.index && actor != peer.expected.index))
        return 0;
    const unsigned char* const row = Row(actor);
    if (target.x != ReadWord(row + ObjectTargetX) || target.y != ReadWord(row + ObjectTargetY))
        return 0;
#else
    if (actor != recipient.expected.index)
        return 0;
#endif
    memcpy(out, translated, sizeof(translated));
    if (s_walkUpdatesRecorded < WalkReceiptLimit)
    {
        ++s_walkUpdatesRecorded;
#ifdef MYDLL_M2_PAIR_QUALIFICATION
        Record("PAIR_WALK_TX", recipient.expected.index, actor, target.x * HighByteScale + target.y);
#else
        Record("WALK_TX", recipient.expected.index, target.x, target.y);
#endif
    }
    return sizeof(translated);
}
#endif
} // namespace

int __declspec(naked) __stdcall M1QualificationSetCharacter(DWORD, DWORD)
{
    __asm {
        mov ecx, dword ptr [esp]
        cmp ecx, SetCharacterReturn
        jne stockWindow
        jmp QualifyNativeCharacter
    stockWindow:
        mov eax, StockWindowBody
        jmp eax
    }
}

bool ConfigureM1Qualification()
{
    char tag[FixtureTagBytes + 2];
    if (!ReadFixtureTag(tag) || !PinnedCallSites())
    {
        Record("QUALIFIER_REFUSED", 0);
        return false;
    }
    if (!InitializeCriticalSectionAndSpinCount(&s_owner, 0))
        return false;
    const char accountPrefixes[][4] = {"qmh", "qml"};
    const char characterPrefixes[][4] = {"qsh", "qsl"};
    const unsigned prefixBytes = sizeof(accountPrefixes[0]) - 1;
#ifdef MYDLL_M1_GUILD_QUALIFICATION
    const char guildPrefix[] = "qg";
    memcpy(s_fixtureGuild, guildPrefix, sizeof(guildPrefix) - 1);
    memcpy(s_fixtureGuild + sizeof(guildPrefix) - 1, tag, FixtureTagBytes);
#endif
    for (unsigned i = 0; i < FixtureCount; ++i)
    {
        DS::ExpectedCharacterReply& expected = s_fixtures[i].expected;
        memcpy(expected.account, accountPrefixes[i], prefixBytes);
        memcpy(expected.character, characterPrefixes[i], prefixBytes);
        memcpy(expected.account + prefixBytes, tag, FixtureTagBytes);
        memcpy(expected.character + prefixBytes, tag, FixtureTagBytes);
    }
    Record("QUALIFIER_READY", 0, s_entry ? 1 : 0, FixtureCount - 1);
    return true;
}

void ArmM1Qualification(const unsigned char* roster, unsigned slot)
{
    if (!IsPlayableCharacterIndex(slot) || !NormalWindowOwner())
        return;
    const M1OwnerLock hold(s_owner);
    Fixture* const fixture = FixtureForRoster(roster);
    const Fixture* const prior = FixtureForSlot(slot);
    const unsigned long epoch = s_greetings[slot - FirstSlot];
    if (!fixture || (prior && prior != fixture) || !epoch || epoch <= fixture->connectionEpoch ||
        fixture->admissions == AdmissionLimit || fixture->waiting || fixture->inStock || fixture->postPending ||
        fixture->postInFlight || (fixture->admissions && !fixture->nativeRetired))
        return;
#ifdef MYDLL_M1_SAVE_QUALIFICATION
    if (!M1F4JobIdle(fixture->f4Job))
    {
        Record("ROSTER_WAITING_FOR_F4", slot, epoch);
        return;
    }
#endif
    fixture->expected.index = slot;
    fixture->socket = ReadDword(Row(slot) + ObjectSocket);
    fixture->connectionEpoch = epoch;
    fixture->revoked = false;
    if (fixture->socket == MAXDWORD || !MatchingRow(*fixture, CharacterSlotSelecting))
    {
        Record("ROSTER_REFUSED", slot);
        return;
    }
    if (fixture->binding)
    {
        fixture->binding->~CharacterLoadBinding();
        fixture->binding = NULL;
    }
    fixture->nativeRetired = false;
    fixture->readyToSend = false;
    fixture->entryStage = AwaitJoin;
#ifdef MYDLL_M1_GUILD_QUALIFICATION
    fixture->guildSent = false;
#endif
    fixture->armed = false;
    ++fixture->admissions;
    fixture->waiting = true;
#ifdef MYDLL_M3_SHOP_QUALIFICATION
    BeginNpcShopEpoch();
#endif
    fixture->timer = s_entry ? 0 : SetTimer(NULL, 0, RequestDelayMs, &RequestFixtureCharacter);
    Record(s_entry || fixture->timer ? "ROSTER_ARMED" : "TIMER_FAILED", slot, epoch);
}

void NoteM1QualificationGreeting(unsigned slot)
{
    if (!IsPlayableCharacterIndex(slot))
        return;
    const M1OwnerLock hold(s_owner);
    if (s_nextEpoch != MAXDWORD)
        s_greetings[slot - FirstSlot] = ++s_nextEpoch;
    Fixture* const fixture = FixtureForSlot(slot);
    if (fixture)
        fixture->revoked = true;
}

void RevokeM1Qualification(unsigned slot)
{
    const M1OwnerLock hold(s_owner);
    Fixture* const fixture = FixtureForSlot(slot);
    if (!fixture)
        return;
    fixture->revoked = true;
    fixture->waiting = false;
    fixture->armed = false;
    fixture->readyToSend = false;
}

bool BeginM1QualificationSelection(unsigned head, const unsigned char* packet, unsigned bytes, unsigned slot,
                                   unsigned encrypted)
{
    if (!s_entry || head != Protocol::Character || !packet || encrypted || bytes != Protocol::SelectCharacterBytes ||
        packet[0] != Protocol::ShortFrame || packet[1] != bytes || packet[2] != head || packet[3] != Protocol::MapJoin)
        return false;
    const M1OwnerLock hold(s_owner);
    Fixture* const fixture = FixtureForSlot(slot);
    if (!fixture || !fixture->waiting || !MatchingRow(*fixture, CharacterSlotSelecting) ||
        memcmp(packet + RequestName, fixture->expected.character, DS::CharacterIdentityBytes))
        return false;
    fixture->waiting = false;
    fixture->requestAt = GetTickCount();
    fixture->armed = true;
    Record("FIXTURE_RX_ENTRY", slot, fixture->connectionEpoch);
    return true;
}

#ifdef MYDLL_M2_WALK_QUALIFICATION
bool AdmitM2FixtureWalk(unsigned head, const unsigned char* packet, unsigned length, unsigned slot, unsigned encrypted)
{
    if (head != Protocol::NativeWalkRequest || !Protocol::IsNativeWalkRequest(packet, length, encrypted))
        return false;
    const M1OwnerLock hold(s_owner);
    const Fixture* const fixture = FixtureForSlot(slot);
    if (!fixture || !WalkOwnerReady(*fixture))
        return false;
#ifdef MYDLL_M2_PAIR_QUALIFICATION
    const Fixture& peer = OtherFixture(*fixture);
    if (!WalkOwnerReady(peer) || !peer.peerViewportFormatted || !fixture->peerViewportFormatted)
        return false;
#endif
    if (s_walkRequestsRecorded < WalkReceiptLimit)
    {
        ++s_walkRequestsRecorded;
        Record("WALK_RX", slot, length, fixture->connectionEpoch);
    }
    return true;
}
#endif

#ifdef MYDLL_M3_SHOP_QUALIFICATION
bool AdmitM3FixtureShop(unsigned head, const unsigned char* packet, unsigned length, unsigned slot, unsigned encrypted)
{
    const M1OwnerLock hold(s_owner);
    const Fixture* const fixture = FixtureForSlot(slot);
    return fixture && fixture->readyToSend && fixture->entryStage == EntryComplete &&
           MatchingRow(*fixture, CharacterSlotPlaying) &&
           AdmitNpcShopFixtureRequest(head, packet, length, slot, encrypted, &Record);
}
#endif

unsigned FormatM1QualificationSend(unsigned slot, const unsigned char* packet, unsigned bytes,
                                   unsigned char (&out)[Protocol::MaxClientInventoryBytes])
{
    if (!packet)
        return 0;
    const M1OwnerLock hold(s_owner);
    Fixture* const fixture = FixtureForSlot(slot);
    if (!fixture || !MatchingRow(*fixture, CharacterSlotPlaying))
        return 0;
#ifdef MYDLL_M3_SHOP_QUALIFICATION
    if (fixture->readyToSend && fixture->entryStage == EntryComplete)
    {
        const unsigned shop = FormatNpcShopFixtureSend(slot, packet, bytes, out, &Record);
        if (shop)
            return shop;
    }
#endif
#ifdef MYDLL_M2_PAIR_QUALIFICATION
    const unsigned viewport = FormatPeerViewport(*fixture, packet, bytes, out);
    if (viewport)
        return viewport;
#endif
#ifdef MYDLL_M2_WALK_QUALIFICATION
    const unsigned walk = FormatWalkUpdate(*fixture, packet, bytes, out);
    if (walk)
        return walk;
#endif
    if (!NormalWindowOwner())
        return 0;
    if (s_entry && fixture->inStock && Prelude(packet, bytes))
    {
        memcpy(out, packet, bytes);
        return bytes;
    }
    const unsigned size = fixture->readyToSend ? FormatWorldEntry(*fixture, packet, bytes, out) : 0;
    if (size)
        Record(s_entry ? "ENTRY_SEND" : "ENTRY_HELD", slot, size, fixture->connectionEpoch);
    return s_entry ? size : 0;
}

#ifdef MYDLL_M1_GUILD_QUALIFICATION
bool FormatM1QualificationGuildSend(unsigned slot, const unsigned char* packet, unsigned bytes,
                                    Protocol::GuildEntryFrames& out)
{
    if (bytes != Protocol::GuildEntryStockBytes || !NormalWindowOwner())
        return false;
    const M1OwnerLock hold(s_owner);
    Fixture* const fixture = FixtureForSlot(slot);
    if (fixture != &s_fixtures[0] || fixture->guildSent || !fixture->readyToSend ||
        fixture->entryStage != EntryComplete || !MatchingRow(*fixture, CharacterSlotPlaying))
        return false;
    Protocol::UnalliedGuildEntry attached;
    if (!ReadBoundMasterGuild(*fixture, attached))
    {
        Record("GUILD_NODE_REFUSED", slot, ReadDword(Row(slot) + ObjectGuildNumber), fixture->connectionEpoch);
        return false;
    }
    if (!Protocol::TranslateUnalliedGuildEntry(packet, bytes, attached, out))
        return false;
    fixture->guildSent = true;
    Record("GUILD_PAIR", slot, attached.guildNumber, fixture->connectionEpoch);
    return true;
}
#endif

#ifdef MYDLL_M1_ASYNC_QUALIFICATION
const UINT F1CompletionIntervalMs = 20;

bool StartAsyncLoad(void* context, unsigned long generation, const CharacterLoadRequest& request)
{
    return StartM1F1Job(*static_cast<M1F1Job*>(context), generation, request);
}

M1F1Result ApplyAsyncLoad(Fixture& fixture, const CharacterLoadDelivery& delivery)
{
    if (!StillOwnsPlayingRow(&fixture) || !fixture.binding->OwnsCurrentOccupant(fixture.ticket))
        return M1F1OwnershipLost;
    return fixture.binding->Deliver(delivery) == LoadReplyApplied ? M1F1Applied : M1F1NotApplied;
}

void CALLBACK FinishAsyncLoad(HWND, UINT, UINT timer, DWORD)
{
    const M1OwnerLock hold(s_owner);
    for (unsigned i = 0; i < FixtureCount; ++i)
    {
        Fixture& fixture = s_fixtures[i];
        if (fixture.f1Timer != timer || !NormalWindowOwner())
            continue;
        CharacterLoadDelivery delivery;
        M1F1Result result;
        if (!TakeM1F1Job(fixture.f1Job, result, delivery))
            return;
        KillTimer(NULL, fixture.f1Timer);
        fixture.f1Timer = 0;
        fixture.postInFlight = false;
        if (result == M1F1ReplyReady)
            result = ApplyAsyncLoad(fixture, delivery);
        fixture.binding->CloseTransport(fixture.transportGeneration);
        const unsigned index = fixture.expected.index;
        Record("F1_RESULT", index, result, delivery.length);
        if (result == M1F1Applied)
            Record("F1_CELL", index, ReadDword(CellForFixture(fixture) + ValidCellOffset),
                   ReadDword(CellForFixture(fixture) + LevelCellOffset));
        return;
    }
}

void ScheduleAsyncLoad(Fixture& fixture)
{
    const M1OwnerLock hold(s_owner);
    const PostSetupActions actions = {&fixture.f1Job, &StartAsyncLoad, NULL};
    if (StillOwnsPlayingRow(&fixture))
        fixture.f1Timer = SetTimer(NULL, 0, F1CompletionIntervalMs, &FinishAsyncLoad);
    if (fixture.f1Timer && fixture.binding->AdvanceTransport(fixture.transportGeneration) &&
        fixture.binding->BeginLoad(fixture.ticket, actions) == LoadSubmitted)
    {
        fixture.readyToSend = true;
        Record("F1_QUEUED", fixture.expected.index, fixture.connectionEpoch, fixture.transportGeneration);
        return;
    }
    if (fixture.f1Timer)
        KillTimer(NULL, fixture.f1Timer);
    fixture.f1Timer = 0;
    fixture.postInFlight = false;
    fixture.binding->CloseTransport(fixture.transportGeneration);
    Record("F1_RESULT", fixture.expected.index, M1F1NotSubmitted);
}
#endif

void __stdcall M1QualificationPostCharacter(DWORD index)
{
    Fixture* const fixture = AdmitNativePost(index);
    if (!fixture)
        return;
#if defined(MYDLL_M1_ASYNC_QUALIFICATION)
    ScheduleAsyncLoad(*fixture);
#else
    unsigned bytes = 0;
    const M1F1Result result = QualifyM1F1(*fixture->binding, fixture->ticket, fixture->transportGeneration, s_owner,
                                          &StillOwnsPlayingRow, fixture, bytes);
    const M1OwnerLock hold(s_owner);
    fixture->postInFlight = false;
    fixture->readyToSend =
        result == M1F1Applied && StillOwnsPlayingRow(fixture) && fixture->binding->OwnsCurrentOccupant(fixture->ticket);
    Record("F1_RESULT", index, result, bytes);
#ifdef MYDLL_M2_PAIR_QUALIFICATION
    Record("PAIR_F1_OWNER", index, fixture->connectionEpoch, fixture->transportGeneration);
#endif
    if (fixture->readyToSend)
        Record("F1_CELL", index, ReadDword(CellForFixture(*fixture) + ValidCellOffset),
               ReadDword(CellForFixture(*fixture) + LevelCellOffset));
#endif
}

void __stdcall M1QualificationCloseCharacter(DWORD index)
{
    const M1OwnerLock hold(s_owner);
    Fixture* const fixture = FixtureForSlot(index);
    if (!fixture)
        return;
    fixture->revoked = true;
    fixture->waiting = false;
    fixture->armed = false;
    fixture->readyToSend = false;
    fixture->postPending = false;
#if defined(MYDLL_M1_SAVE_QUALIFICATION)
    if (!fixture->nativeRetired)
        QueueSaveBeforeRetire(*fixture, index);
#endif
    if (fixture->binding && fixture->binding->Retire(fixture->ticket))
    {
        fixture->nativeRetired = true;
        Record("F18_RETIRED", index, fixture->connectionEpoch, ReadDword(Row(index) + ObjectConnected));
    }
}
} // namespace Boot
} // namespace MyDll
