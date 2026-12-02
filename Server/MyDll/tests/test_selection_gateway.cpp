#include "CharacterEntryContinuation.h"
#include "CharacterLoadBinding.h"
#include "CharacterPostSetup.h"
#include "CharacterSetup.h"
#include "CharacterSlotLifecycle.h"
#include "CustomDbLoadDispatch.h"
#include "CustomDbLoadReceiver.h"
#include "HostBoot.h"
#include "Observer.h"
#include "Protocol/DataServerCharacter.h"
#include "Protocol/Selection.h"
#include "Protocol/Wire.h"
#include "Protocol/WorldEntry.h"
#include "SelectionGateway.h"
#include "WindowObservation.h"

#include <assert.h>
#include <process.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <winsock.h>

#ifdef NDEBUG
#error The selection gateway fixture requires assertions.
#endif

using namespace MyDll::Boot;

namespace
{
const int Slot = 0x12c0;
const unsigned Stride = 0xd0c;
const DWORD NativeSendResult = 0x1284;
const DWORD RxBlocked = 0x80004005UL;
const DWORD TxBlocked = 1;
const unsigned SkillsOffset = 0x338;
const unsigned CharacterBytes = 0x3b9;
const int NativeSetupResult = -37;

BootSession s_boot;
unsigned char s_objects[(Slot + 1) * Stride];
unsigned s_listCalls;
unsigned s_sendCalls;
unsigned s_receiveCalls;
DWORD s_lastLength;
DWORD s_lastProto;
DWORD s_lastPacket;
DWORD s_lastEncrypted;
DWORD s_lastSerial;
unsigned char s_sent[255];
unsigned char s_character[CharacterBytes + 1];
unsigned s_setupCalls;

void SetObject(DWORD connected, DWORD socket)
{
    const DWORD fields[] = {Slot, connected, 0, 0, socket};
    memcpy(s_objects + Slot * Stride, fields, sizeof(fields));
}

void __cdecl Receive(DWORD proto, DWORD packet, DWORD length, int index, DWORD encrypted, DWORD serial)
{
    assert(index == Slot);
    ++s_receiveCalls;
    s_lastProto = proto;
    s_lastPacket = packet;
    s_lastLength = length;
    s_lastEncrypted = encrypted;
    s_lastSerial = serial;
}

DWORD __cdecl Send(int index, char* packet, DWORD size)
{
    assert(index == Slot && size <= sizeof(s_sent));
    ++s_sendCalls;
    s_lastLength = size;
    memcpy(s_sent, packet, size);
    return NativeSendResult;
}

DWORD SendPacket(int index, unsigned char* packet, DWORD size)
{
    return s_boot.send(index, reinterpret_cast<char*>(packet), size);
}

void __cdecl ServeList(unsigned char* compact)
{
    ++s_listCalls;
    assert(compact[0] == 0xc2 && compact[2] == 78 && compact[6] == 1);
    assert(compact[40] == 0x83 && compact[44] == 0xff);
    unsigned char stock[31] = {0xc1, 31, 0xf3, 0, 1};
    stock[5 + 12] = 220;
    assert(SendPacket(Slot + 1, stock, sizeof(stock)) == TxBlocked);
    assert(SendPacket(Slot, stock, sizeof(stock)) == NativeSendResult);
}

DWORD ReceivePacket(DWORD proto, unsigned char* packet, DWORD length, DWORD encrypt, DWORD serial)
{
    return s_boot.receive(proto, reinterpret_cast<DWORD>(packet), length, Slot, encrypt, serial);
}

void LoginDelegatesWithoutRewritingArguments()
{
    unsigned char login[49] = {0xc1, 50, 0xf1, 1};
    assert(ReceivePacket(0x12f1, login, 48, 1, 0x43) == 0);
    assert(s_receiveCalls == 1 && s_lastProto == 0xf1 && s_lastLength == 48);
    assert(s_lastEncrypted == 1 && s_lastSerial == 0x43 && s_lastPacket == reinterpret_cast<DWORD>(login));
    assert(ReceivePacket(0x12f1, login, 48, 0, 0x43) == RxBlocked && s_receiveCalls == 1);
    assert(s_boot.receive(0xf1, reinterpret_cast<DWORD>(login), 48, Slot + 0x10000, 1, 0) == RxBlocked);
}

void ServerListCloseDelegatesTheUnchangedReplyToNativeSend()
{
    const unsigned char expected[] = {0xc3, 5, 0xf1, 2, 2};
    unsigned char reply[sizeof(expected)];
    memcpy(reply, expected, sizeof(reply));
    const unsigned calls = s_sendCalls;
    assert(SendPacket(Slot, reply, sizeof(reply)) == NativeSendResult);
    assert(s_sendCalls == calls + 1 && s_lastLength == sizeof(reply));
    assert(!memcmp(reply, expected, sizeof(expected)) && !memcmp(s_sent, expected, sizeof(expected)));
}

void ListContextOnlyLivesDuringNativeCall()
{
    unsigned char reply[102] = {0xc2, 0, 102, 1, 0xc0, 0x12, 1};
    memset(reply + 40, 0xff, 60);
    reply[40] = 0x83;
    unsigned char list[31] = {0xc1, 31, 0xf3, 0, 1};
    s_boot.characterList(1);
    s_boot.characterList(reinterpret_cast<DWORD>(reply));
    assert(s_listCalls == 0);
    SetObject(2, 5);
    assert(SendPacket(Slot, list, sizeof(list)) == TxBlocked);
    s_boot.characterList(reinterpret_cast<DWORD>(reply));
    assert(s_listCalls == 1 && s_lastLength == 41 && s_sent[4] == 3 && s_sent[6] == 1);
    assert(SendPacket(Slot, list, sizeof(list)) == TxBlocked);
    reply[2] = 101;
    s_boot.characterList(reinterpret_cast<DWORD>(reply));
    assert(s_listCalls == 1);
}

void CreationRequiresNativeSelectorAndCorrelatesSocket()
{
    unsigned char create[15] = {0xc1, 15, 0xf3, 1, 'X'};
    unsigned char reply[40] = {0xc1, 40, 0xf3, 1, 1, 'X'};
    unsigned char greeting[12] = {0xc1, 12, 0xf1, 0};
    create[14] = 0x40;
    const unsigned calls = s_receiveCalls;
    SetObject(1, 5);
    assert(ReceivePacket(0x12f3, create, sizeof(create), 0, MAXDWORD) == RxBlocked);
    SetObject(2, 5);
    assert(ReceivePacket(0x12f3, create, sizeof(create), 0, MAXDWORD) == 0);
    assert(s_lastPacket == reinterpret_cast<DWORD>(create) && s_receiveCalls == calls + 1);
    assert(ReceivePacket(0x12f3, create, sizeof(create), 0, MAXDWORD) == RxBlocked);
    SetObject(2, 6);
    assert(SendPacket(Slot, reply, sizeof(reply)) == TxBlocked);
    assert(SendPacket(Slot, greeting, sizeof(greeting)) == NativeSendResult);
    assert(ReceivePacket(0x12f3, create, sizeof(create), 0, MAXDWORD) == 0);
    reply[5] = 'Y';
    assert(SendPacket(Slot, reply, sizeof(reply)) == TxBlocked);
    reply[5] = 'X';
    assert(SendPacket(Slot, reply, sizeof(reply)) == NativeSendResult);
    assert(s_lastLength == 44 && s_sent[18] == 0x80 && s_sent[4] == 1);
    assert(SendPacket(Slot, reply, sizeof(reply)) == TxBlocked);
    assert(ReceivePacket(0x12f3, create, sizeof(create), 0, MAXDWORD) == 0);
    assert(SendPacket(Slot, greeting, sizeof(greeting)) == NativeSendResult);
    assert(SendPacket(Slot, reply, sizeof(reply)) == TxBlocked);
}

void ProfileObservationAndWireAreSeparate()
{
    char file[MAX_PATH];
    sprintf(file, "selection-fixture-%lu.tsv", GetCurrentProcessId());
    const ObserverOptions options = {true, true, true, true, true, 10};
    assert(OpenObserver(file, options));
    unsigned char join[14] = {0xc1, 14, 0xf3, 3};
    unsigned char result[5] = {0xc1, 5, 0xf1, 1, 1};
    assert(ReceivePacket(0xf3, join, sizeof(join), 0, MAXDWORD) == RxBlocked);
    assert(SendPacket(Slot, result, sizeof(result)) == NativeSendResult);
    assert(s_lastLength == sizeof(result) && !memcmp(s_sent, result, sizeof(result)));
    s_boot.wire(s_sent, sizeof(result));
    assert(s_sent[0] == 0x6b && s_sent[1] == 0xaf);
    CloseObserver();
    FILE* const log = fopen(file, "rb");
    assert(log);
    char text[1024];
    const size_t bytes = fread(text, 1, sizeof(text) - 1, log);
    fclose(log);
    assert(DeleteFileA(file));
    text[bytes] = '\0';
    assert(strstr(text, "\tRX\tBLOCKED_BY_PROFILE\tC1\tF3\t03\t14\tok\t0"));
    assert(strstr(text, "\tTX\tDELEGATED_TO_GS\tC1\tF1\t01\t5\tok\t0"));
}

void PublishesTheNativeWireBodyDirectly()
{
    assert(s_boot.wire == &MyDll::Protocol::XorWire);
}

int __cdecl CompleteCharacterSetup(unsigned char* character, unsigned index)
{
    assert(character == s_character && index == Slot);
    ++s_setupCalls;
    const unsigned char* skills = character + SkillsOffset;
    assert(skills[0] == 0x17 && skills[3] == 0x2d && skills[6] == 0 && skills[9] == 0xff);
    return NativeSetupResult;
}

unsigned char* CharacterWithDuplicateSkills()
{
    memset(s_character, 0xa5, sizeof(s_character));
    s_character[0x1d] = 0x0f;
    unsigned char* skills = s_character + SkillsOffset;
    for (unsigned i = 0; i < 20; ++i)
        skills[3 * i] = 0xff;
    skills[0] = skills[3] = 0x17;
    skills[6] = 0x3c;
    return skills;
}

void CharacterSetupPatchesOnlySkillIdsBeforeTheStockCall()
{
    CharacterWithDuplicateSkills();
    unsigned char expected[sizeof(s_character)];
    memcpy(expected, s_character, sizeof(expected));
    expected[SkillsOffset + 3] = 0x2d;
    expected[SkillsOffset + 6] = 0;
    assert(SetUpCharacter(s_character, CharacterBytes, Slot, &CompleteCharacterSetup) == NativeSetupResult);
    assert(s_setupCalls == 1 && !memcmp(s_character, expected, sizeof(expected)));
}

void CharacterSetupRejectsATruncatedRecordBeforeMutation()
{
    const unsigned char* skills = CharacterWithDuplicateSkills();
    const unsigned calls = s_setupCalls;
    assert(SetUpCharacter(s_character, CharacterBytes - 1, Slot, &CompleteCharacterSetup) == 0);
    assert(s_setupCalls == calls && skills[3] == 0x17 && skills[6] == 0x3c);
}

struct PostFixture
{
    CharacterCell cells[3];
    CharacterLoadRequest request;
    unsigned submits;
    unsigned moves;
    unsigned long submitGeneration;
    bool acceptsRequest;
};

bool QueueCharacterLoad(void* context, unsigned long generation, const CharacterLoadRequest& bytes)
{
    PostFixture& fixture = *static_cast<PostFixture*>(context);
    CharacterCell zero = {0};
    assert(fixture.moves == 0 && !memcmp(fixture.cells[1], zero, sizeof(zero)));
    memcpy(fixture.request, bytes, sizeof(bytes));
    fixture.submitGeneration = generation;
    ++fixture.submits;
    return fixture.acceptsRequest;
}

void MoveEventCharacter(void* context, unsigned index, unsigned gate)
{
    PostFixture& fixture = *static_cast<PostFixture*>(context);
    assert(index == Slot && gate == 22 && fixture.submits == 1);
    ++fixture.moves;
}

const CharacterOccupant ActiveCharacter = {Slot, 11, "FarawayElf", 0};
const unsigned long Transport = 8;
const unsigned char LoadedCharacter[] = {40,  0, 0xf1, 0xc0, 0x12, 'F',  'a',  'r',  'a',  'w',  'a',  'y', 'E', 'l',
                                         'f', 0, 0,    0xfe, 0xff, 0xff, 0xff, 'P',  'a',  'r',  't',  'n', 'e', 'r',
                                         0,   0, 0,    0,    0x78, 0x56, 0x34, 0x12, 0x44, 0x33, 0x22, 0x11};

PostSetupActions PostActions(PostFixture& fixture)
{
    memset(&fixture, 0, sizeof(fixture));
    memset(fixture.cells, 0xa5, sizeof(fixture.cells));
    fixture.acceptsRequest = true;
    const PostSetupActions actions = {&fixture, &QueueCharacterLoad, &MoveEventCharacter};
    return actions;
}

void PostSetupSkipsAFailedStockLoad()
{
    CharacterPostSetup post(Slot, Transport);
    PostFixture fixture;
    const PostSetupActions actions = PostActions(fixture);
    CharacterCell expected;
    memset(expected, 0xa5, sizeof(expected));
    assert(post.ContinueAfterStock(0, ActiveCharacter, fixture.cells[1], actions) == PostSetupSkipped);
    assert(fixture.submits == 0 && fixture.moves == 0 && !memcmp(fixture.cells[1], expected, sizeof(expected)));
    assert(post.ApplyReply(Transport, ActiveCharacter, LoadedCharacter, sizeof(LoadedCharacter), fixture.cells[1]) ==
           LoadReplyIgnored);
    assert(!memcmp(fixture.cells[1], expected, sizeof(expected)));
}

void PostSetupClearsOnlyTheCurrentCellBeforeQueuingF1()
{
    CharacterPostSetup post(Slot, Transport);
    PostFixture fixture;
    const PostSetupActions actions = PostActions(fixture);
    CharacterWithDuplicateSkills();
    const int result = SetUpCharacter(s_character, CharacterBytes, Slot, &CompleteCharacterSetup);
    assert(result == NativeSetupResult);
    assert(post.ContinueAfterStock(result, ActiveCharacter, fixture.cells[1], actions) == LoadSubmitted);
    const unsigned char expected[] = {16, 0, 0xf1, 0xc0, 0x12, 'F', 'a', 'r', 'a', 'w', 'a', 'y', 'E', 'l', 'f', 0};
    assert(fixture.submits == 1 && fixture.moves == 0 && !memcmp(fixture.request, expected, sizeof(expected)));
    CharacterCell sentinel;
    memset(sentinel, 0xa5, sizeof(sentinel));
    assert(!memcmp(fixture.cells[0], sentinel, sizeof(sentinel)) &&
           !memcmp(fixture.cells[2], sentinel, sizeof(sentinel)));
}

void PostSetupRedirectsOnlyEventMapsEvenIfF1WasNotQueued()
{
    for (unsigned map = 17; map <= 24; ++map)
    {
        CharacterPostSetup post(Slot, Transport);
        PostFixture fixture;
        const PostSetupActions actions = PostActions(fixture);
        fixture.acceptsRequest = false;
        CharacterOccupant current = ActiveCharacter;
        current.map = static_cast<unsigned char>(map);
        assert(post.ContinueAfterStock(1, current, fixture.cells[1], actions) == LoadNotSubmitted);
        assert(fixture.submits == 1 && fixture.moves == (map >= 18 && map <= 23 ? 1U : 0U));
        assert(post.ApplyReply(Transport, current, LoadedCharacter, sizeof(LoadedCharacter), fixture.cells[1]) ==
               LoadReplyIgnored);
        assert(post.ContinueAfterStock(1, current, fixture.cells[1], actions) == PostSetupSkipped);
    }
}

void PostSetupDoesNotActWithoutTheExpectedOccupantAndGate()
{
    CharacterPostSetup post(Slot, Transport);
    CharacterPostSetup withoutTransport(Slot, 0);
    PostFixture fixture;
    PostSetupActions actions = PostActions(fixture);
    CharacterCell& cell = fixture.cells[1];
    CharacterOccupant current = ActiveCharacter;
    current.token = 0;
    assert(post.ContinueAfterStock(1, current, cell, actions) == PostSetupSkipped);
    current = ActiveCharacter;
    ++current.index;
    assert(post.ContinueAfterStock(1, current, cell, actions) == PostSetupSkipped);
    assert(withoutTransport.ContinueAfterStock(1, ActiveCharacter, cell, actions) == PostSetupSkipped);
    current = ActiveCharacter;
    current.map = 18;
    actions.moveGate = NULL;
    assert(post.ContinueAfterStock(1, current, cell, actions) == PostSetupSkipped);
    assert(fixture.submits == 0 && fixture.moves == 0 && cell[0] == 0xa5);
}

void F1AppliesToThePendingOccupantOnce()
{
    CharacterPostSetup post(Slot, Transport);
    PostFixture fixture;
    const PostSetupActions actions = PostActions(fixture);
    CharacterCell& cell = fixture.cells[1];
    assert(post.ContinueAfterStock(1, ActiveCharacter, cell, actions) == LoadSubmitted);
    memset(cell, 0xa5, sizeof(cell));
    CharacterCell expected;
    memcpy(expected, cell, sizeof(expected));
    const unsigned char married[] = {3, 0, 0, 0, 'P', 'a', 'r', 't', 'n', 'e', 'r', 0, 0, 0};
    const unsigned char marriageValue[] = {0xfe, 0xff, 0xff, 0xff};
    const unsigned char points[] = {0x78, 0x56, 0x34, 0x12};
    const unsigned char level[] = {0x44, 0x33, 0x22, 0x11};
    const unsigned char loaded[] = {1, 0, 0, 0};
    memcpy(expected + 0x04, married, sizeof(married));
    memcpy(expected + 0x14, marriageValue, sizeof(marriageValue));
    memcpy(expected + 0x1c, points, sizeof(points));
    memcpy(expected + 0x2c, level, sizeof(level));
    memcpy(expected + 0x34, loaded, sizeof(loaded));
    assert(post.ApplyReply(Transport, ActiveCharacter, LoadedCharacter, sizeof(LoadedCharacter), cell) ==
           LoadReplyApplied);
    assert(!memcmp(cell, expected, sizeof(expected)));
    cell[0x34] = expected[0x34] = 6;
    assert(post.ApplyReply(Transport, ActiveCharacter, LoadedCharacter, sizeof(LoadedCharacter), cell) ==
           LoadReplyIgnored);
    assert(!memcmp(cell, expected, sizeof(expected)));
}

void F1DistinguishesZeroAndPositiveMarriageValues(unsigned char marriageValue, unsigned char expectedState)
{
    CharacterPostSetup post(Slot, Transport);
    PostFixture fixture;
    const PostSetupActions actions = PostActions(fixture);
    CharacterCell& cell = fixture.cells[1];
    assert(post.ContinueAfterStock(1, ActiveCharacter, cell, actions) == LoadSubmitted);
    unsigned char frame[sizeof(LoadedCharacter)];
    memcpy(frame, LoadedCharacter, sizeof(frame));
    memset(frame + 17, 0, 4);
    frame[17] = marriageValue;
    assert(post.ApplyReply(Transport, ActiveCharacter, frame, sizeof(frame), cell) == LoadReplyApplied);
    assert(cell[0x04] == expectedState && cell[0x14] == marriageValue);
}

void F1RejectsStaleAndUnmatchedRepliesWithoutConsumingTheRequest()
{
    CharacterPostSetup post(Slot, Transport);
    PostFixture fixture;
    const PostSetupActions actions = PostActions(fixture);
    CharacterCell& cell = fixture.cells[1];
    assert(post.ContinueAfterStock(1, ActiveCharacter, cell, actions) == LoadSubmitted);
    CharacterCell expected;
    memset(expected, 0xa5, sizeof(expected));
    memcpy(cell, expected, sizeof(cell));
    CharacterOccupant replacement = ActiveCharacter;
    ++replacement.token;
    assert(post.ApplyReply(Transport, replacement, LoadedCharacter, sizeof(LoadedCharacter), cell) == LoadReplyIgnored);
    assert(post.ApplyReply(Transport - 1, ActiveCharacter, LoadedCharacter, sizeof(LoadedCharacter), cell) ==
           LoadReplyIgnored);
    replacement = ActiveCharacter;
    replacement.name[0] = 'N';
    assert(post.ApplyReply(Transport, replacement, LoadedCharacter, sizeof(LoadedCharacter), cell) == LoadReplyIgnored);
    unsigned char wrongEcho[sizeof(LoadedCharacter)];
    memcpy(wrongEcho, LoadedCharacter, sizeof(wrongEcho));
    ++wrongEcho[3];
    assert(post.ApplyReply(Transport, ActiveCharacter, wrongEcho, sizeof(wrongEcho), cell) == LoadReplyIgnored);
    --wrongEcho[3];
    wrongEcho[5] = 'N';
    assert(post.ApplyReply(Transport, ActiveCharacter, wrongEcho, sizeof(wrongEcho), cell) == LoadReplyIgnored);
    assert(!memcmp(cell, expected, sizeof(expected)));
    assert(post.ApplyReply(Transport, ActiveCharacter, LoadedCharacter, sizeof(LoadedCharacter), cell) ==
           LoadReplyApplied);
}

void F1DoesNotRearmSameNameAfterSlotCancellation()
{
    CharacterPostSetup post(Slot, Transport);
    PostFixture fixture;
    const PostSetupActions actions = PostActions(fixture);
    CharacterCell& cell = fixture.cells[1];
    assert(post.ContinueAfterStock(1, ActiveCharacter, cell, actions) == LoadSubmitted);
    post.Cancel();
    CharacterOccupant replacement = ActiveCharacter;
    ++replacement.token;
    memset(cell, 0xa5, sizeof(cell));
    assert(post.ApplyReply(Transport, ActiveCharacter, LoadedCharacter, sizeof(LoadedCharacter), cell) ==
           LoadReplyIgnored);
    assert(post.ContinueAfterStock(1, replacement, cell, actions) == PostSetupSkipped);
    assert(post.ApplyReply(Transport, replacement, LoadedCharacter, sizeof(LoadedCharacter), cell) == LoadReplyIgnored);
    assert(fixture.submits == 1 && cell[0x34] == 0xa5);

    CharacterPostSetup reentry(Slot, Transport + 1);
    const PostSetupActions newActions = PostActions(fixture);
    assert(reentry.ContinueAfterStock(1, replacement, cell, newActions) == LoadSubmitted);
    assert(reentry.ApplyReply(Transport, replacement, LoadedCharacter, sizeof(LoadedCharacter), cell) ==
           LoadReplyIgnored);
    assert(reentry.ApplyReply(Transport + 1, replacement, LoadedCharacter, sizeof(LoadedCharacter), cell) ==
           LoadReplyApplied);
}

void F1RejectsMalformedFramesWithoutConsumingTheRequest()
{
    CharacterPostSetup post(Slot, Transport);
    PostFixture fixture;
    const PostSetupActions actions = PostActions(fixture);
    CharacterCell& cell = fixture.cells[1];
    assert(post.ContinueAfterStock(1, ActiveCharacter, cell, actions) == LoadSubmitted);
    CharacterCell expected;
    memset(expected, 0xa5, sizeof(expected));
    memcpy(cell, expected, sizeof(cell));
    assert(post.ApplyReply(Transport, ActiveCharacter, LoadedCharacter, sizeof(LoadedCharacter) - 1, cell) ==
           LoadReplyIgnored);
    unsigned char frame[sizeof(LoadedCharacter)];
    memcpy(frame, LoadedCharacter, sizeof(frame));
    assert(post.ApplyReply(Transport, ActiveCharacter, frame, 17, cell) == LoadReplyIgnored);
    frame[31] = 'X';
    assert(post.ApplyReply(Transport, ActiveCharacter, frame, sizeof(frame), cell) == LoadReplyIgnored);
    frame[0] = 17;
    frame[16] = 2;
    assert(post.ApplyReply(Transport, ActiveCharacter, frame, 17, cell) == LoadReplyIgnored);
    frame[0] = 18;
    frame[16] = 3;
    assert(post.ApplyReply(Transport, ActiveCharacter, frame, 18, cell) == LoadReplyIgnored);
    frame[0] = 17;
    frame[16] = 0;
    assert(post.ApplyReply(Transport, ActiveCharacter, frame, 17, cell) == LoadReplyIgnored);
    assert(!memcmp(cell, expected, sizeof(expected)));
    assert(post.ApplyReply(Transport, ActiveCharacter, LoadedCharacter, sizeof(LoadedCharacter), cell) ==
           LoadReplyApplied);
}

void F1OnlyClearsTheFlagOnACorrelatedError(unsigned char status)
{
    CharacterPostSetup post(Slot, Transport);
    PostFixture fixture;
    const PostSetupActions actions = PostActions(fixture);
    CharacterCell& cell = fixture.cells[1];
    assert(post.ContinueAfterStock(1, ActiveCharacter, cell, actions) == LoadSubmitted);
    memset(cell, 0xa5, sizeof(cell));
    CharacterCell expected;
    memcpy(expected, cell, sizeof(expected));
    unsigned char error[17];
    memcpy(error, LoadedCharacter, sizeof(error));
    error[0] = sizeof(error);
    error[16] = status;
    memset(expected + 0x34, 0, 4);
    assert(post.ApplyReply(Transport, ActiveCharacter, error, sizeof(error), cell) == LoadReplyFailed);
    assert(!memcmp(cell, expected, sizeof(expected)));
    assert(post.ApplyReply(Transport, ActiveCharacter, LoadedCharacter, sizeof(LoadedCharacter), cell) ==
           LoadReplyIgnored);
}

void F1NameRequiresATerminatorAndDoesNotCompareBytesAfterIt()
{
    CharacterPostSetup post(Slot, Transport);
    PostFixture fixture;
    const PostSetupActions actions = PostActions(fixture);
    CharacterCell& cell = fixture.cells[1];
    CharacterOccupant current = ActiveCharacter;
    current.name[10] = 'X';
    assert(post.ContinueAfterStock(1, current, cell, actions) == PostSetupSkipped);
    assert(fixture.submits == 0 && cell[0] == 0xa5);
    current.name[3] = '\0';
    assert(post.ContinueAfterStock(1, current, cell, actions) == LoadSubmitted);
    const unsigned char expected[16] = {16, 0, 0xf1, 0xc0, 0x12, 'F', 'a', 'r', 0, 0, 0, 0, 0, 0, 0, 0};
    assert(!memcmp(fixture.request, expected, sizeof(expected)));
    unsigned char frame[sizeof(LoadedCharacter)];
    memcpy(frame, LoadedCharacter, sizeof(frame));
    frame[8] = 0;
    frame[9] = 'X';
    current.name[4] = 'Y';
    assert(post.ApplyReply(Transport, current, frame, sizeof(frame), cell) == LoadReplyApplied);
}

LRESULT CALLBACK FixtureWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    return DefWindowProcA(window, message, wParam, lParam);
}

LRESULT CALLBACK FixtureSubclassProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    return FixtureWindowProc(window, message, wParam, lParam);
}

void WindowSampleDistinguishesTheInstanceFromItsRegisteredClass()
{
    const HINSTANCE instance = GetModuleHandleA(NULL);
    const char className[] = "MuRetSelectionWindowFixture";
    WNDCLASSA windowClass;
    memset(&windowClass, 0, sizeof(windowClass));
    windowClass.hInstance = instance;
    windowClass.lpfnWndProc = &FixtureWindowProc;
    windowClass.lpszClassName = className;
    assert(RegisterClassA(&windowClass));
    const WindowProcedureSample absent = ReadOwnWindowProcedure(NULL);
    assert(!absent.ownWindow && !absent.classProcedure && !absent.windowProcedure);

    const HWND first = CreateWindowExA(0, className, "", WS_OVERLAPPED, 0, 0, 1, 1, NULL, NULL, instance, NULL);
    assert(first);
    const DWORD original = reinterpret_cast<DWORD>(&FixtureWindowProc);
    const DWORD overridden = reinterpret_cast<DWORD>(&FixtureSubclassProc);
    const WindowProcedureSample before = ReadOwnWindowProcedure(first);
    assert(before.ownWindow && before.window == first && !before.unicode && before.classProcedure == original &&
           before.windowProcedure == original);
    assert(static_cast<DWORD>(SetWindowLongA(first, GWL_WNDPROC, static_cast<LONG>(overridden))) == original);
    const WindowProcedureSample after = ReadOwnWindowProcedure(first);
    assert(after.ownWindow && after.window == first && after.classProcedure == original &&
           after.windowProcedure == overridden);

    const HWND other = CreateWindowExA(0, className, "", WS_OVERLAPPED, 0, 0, 1, 1, NULL, NULL, instance, NULL);
    assert(other);
    const WindowProcedureSample second = ReadOwnWindowProcedure(other);
    assert(second.ownWindow && second.window == other && second.windowProcedure == original);
    assert(DestroyWindow(first));
    const WindowProcedureSample destroyed = ReadOwnWindowProcedure(first);
    assert(!destroyed.ownWindow && !destroyed.classProcedure && !destroyed.windowProcedure);
    assert(DestroyWindow(other) && UnregisterClassA(className, instance));
}

const unsigned StockNameOffset = 0x6a;

void SetWorldOccupant(DWORD state, DWORD socket)
{
    SetObject(state, socket);
    unsigned char* const row = s_objects + Slot * Stride;
    memcpy(row + StockNameOffset, ActiveCharacter.name, sizeof(ActiveCharacter.name));
    row[0xd9] = 18;
}

void F1BindingReadsTheStockRowAndStampsItsSubmission()
{
    PostFixture fixture;
    const PostSetupActions actions = PostActions(fixture);
    CharacterLoadBinding binding(s_objects, sizeof(s_objects), Slot, fixture.cells[1]);
    assert(binding.AdvanceTransport(Transport));
    SetWorldOccupant(3, 5);
    assert(!binding.AdmitAfterStock(0).serial);
    CharacterLoadBinding shortBinding(s_objects, sizeof(s_objects) - 1, Slot, fixture.cells[1]);
    assert(!shortBinding.AdmitAfterStock(1).serial);
    SetWorldOccupant(2, 5);
    assert(!binding.AdmitAfterStock(1).serial);
    SetWorldOccupant(3, MAXDWORD);
    assert(!binding.AdmitAfterStock(1).serial);
    SetWorldOccupant(3, 5);
    const CharacterLoadTicket ticket = binding.AdmitAfterStock(1);
    assert(ticket.index == Slot && ticket.serial && !binding.AdmitAfterStock(1).serial);
    CharacterLoadTicket wrongSlot = ticket;
    ++wrongSlot.index;
    assert(!binding.Retire(wrongSlot) && binding.BeginLoad(wrongSlot, actions) == PostSetupSkipped);
    assert(binding.BeginLoad(ticket, actions) == LoadSubmitted);
    assert(fixture.submitGeneration == Transport && fixture.moves == 1);
    assert(!memcmp(fixture.request + 5, ActiveCharacter.name, sizeof(ActiveCharacter.name)));

    unsigned char frame[sizeof(LoadedCharacter)];
    memcpy(frame, LoadedCharacter, sizeof(frame));
    CharacterLoadDelivery delivery;
    assert(CaptureCharacterLoad(Transport, frame, sizeof(frame), delivery));
    memset(frame, 0, sizeof(frame));
    assert(!CaptureCharacterLoad(Transport + 1, frame, sizeof(frame), delivery));
    assert(!binding.AdvanceTransport(Transport));
    SetWorldOccupant(3, 6);
    assert(binding.Deliver(delivery) == LoadReplyIgnored && fixture.cells[1][0x34] == 0);
    SetWorldOccupant(3, 5);
    assert(binding.Deliver(delivery) == LoadReplyApplied && fixture.cells[1][0x34] == 1);
}

void F1BindingRejectsOldConnectionAndCloseAfterSameNameReentry()
{
    PostFixture fixture;
    const PostSetupActions actions = PostActions(fixture);
    CharacterLoadBinding binding(s_objects, sizeof(s_objects), Slot, fixture.cells[1]);
    assert(binding.AdvanceTransport(Transport));
    SetWorldOccupant(3, 5);
    const CharacterLoadTicket first = binding.AdmitAfterStock(1);
    assert(first.serial && binding.BeginLoad(first, actions) == LoadSubmitted);
    CharacterLoadDelivery delayed;
    assert(CaptureCharacterLoad(Transport, LoadedCharacter, sizeof(LoadedCharacter), delayed));
    assert(binding.Retire(first));
    const CharacterLoadTicket replacement = binding.AdmitAfterStock(1);
    assert(replacement.serial && replacement.serial != first.serial);
    assert(binding.BeginLoad(replacement, actions) == PostSetupSkipped);
    assert(!binding.AdvanceTransport(Transport) && !binding.AdvanceTransport(Transport - 1));
    assert(binding.AdvanceTransport(Transport + 1));
    assert(!binding.Retire(first));
    const PostSetupActions newActions = PostActions(fixture);
    assert(binding.BeginLoad(first, newActions) == PostSetupSkipped);
    assert(binding.BeginLoad(replacement, newActions) == LoadSubmitted);
    assert(fixture.submitGeneration == Transport + 1 && fixture.submits == 1);
    assert(binding.Deliver(delayed) == LoadReplyIgnored && fixture.cells[1][0x34] == 0);
    CharacterLoadDelivery next;
    assert(CaptureCharacterLoad(Transport + 1, LoadedCharacter, sizeof(LoadedCharacter), next));
    assert(binding.Deliver(next) == LoadReplyApplied && fixture.cells[1][0x34] == 1);
}

void F1BindingDoesNotReplayPostSetupOnTransportRotation(bool completed)
{
    PostFixture fixture;
    const PostSetupActions actions = PostActions(fixture);
    CharacterLoadBinding binding(s_objects, sizeof(s_objects), Slot, fixture.cells[1]);
    assert(binding.AdvanceTransport(Transport));
    SetWorldOccupant(3, 5);
    const CharacterLoadTicket ticket = binding.AdmitAfterStock(1);
    assert(ticket.serial && binding.BeginLoad(ticket, actions) == LoadSubmitted);
    CharacterLoadDelivery old;
    assert(CaptureCharacterLoad(Transport, LoadedCharacter, sizeof(LoadedCharacter), old));
    if (completed)
        assert(binding.Deliver(old) == LoadReplyApplied);
    CharacterCell expected;
    memcpy(expected, fixture.cells[1], sizeof(expected));
    assert(binding.AdvanceTransport(Transport + 1));
    assert(binding.BeginLoad(ticket, actions) == PostSetupSkipped);
    assert(binding.Deliver(old) == LoadReplyIgnored);
    assert(fixture.submits == 1 && fixture.moves == 1 && !memcmp(fixture.cells[1], expected, sizeof(expected)));
}

void F4PreservesTheLoadedFieldsBeforeNativeRetirement()
{
    PostFixture fixture;
    const PostSetupActions actions = PostActions(fixture);
    CharacterLoadBinding binding(s_objects, sizeof(s_objects), Slot, fixture.cells[1]);
    SetWorldOccupant(CharacterSlotPlaying, 5);
    const CharacterLoadTicket ticket = binding.AdmitAfterStock(1);
    assert(binding.AdvanceTransport(Transport) && binding.BeginLoad(ticket, actions) == LoadSubmitted);
    CharacterLoadDelivery delivery;
    assert(CaptureCharacterLoad(Transport, LoadedCharacter, sizeof(LoadedCharacter), delivery));
    assert(binding.Deliver(delivery) == LoadReplyApplied && binding.CloseTransport(Transport));

    CharacterSaveRequest request;
    assert(binding.CaptureSave(ticket, 0xfedc, request));
    const CharacterSaveRequest expected = {39,  0,   0xf4, 0xc0, 0x12, 'F',  'a',  'r',  'a',  'w',  'a',  'y', 'E',
                                           'l', 'f', 0,    0xfe, 0xff, 0xff, 0xff, 0x78, 0x56, 0x34, 0x12, 'P', 'a',
                                           'r', 't', 'n',  'e',  'r',  0,    0,    0,    0,    0xdc, 0xfe, 0,   0};
    assert(!memcmp(request, expected, sizeof(expected)));
}

void F4NameIsZeroPaddedAfterTerminator()
{
    char name[MyDll::Protocol::CustomDb::CharacterNameBytes + 1];
    memcpy(name, ActiveCharacter.name, sizeof(name));
    name[3] = 0;
    const MyDll::Protocol::CustomDb::SaveFields fields = {0, "", 0, 0};
    CharacterSaveRequest request;
    assert(MyDll::Protocol::CustomDb::BuildSaveRequest(Slot, name, fields, request));
    const unsigned char expected[MyDll::Protocol::CustomDb::CharacterNameBytes] = {'F', 'a', 'r', 0, 0, 0, 0, 0, 0, 0};
    assert(!memcmp(request + 5, expected, sizeof(expected)));
}

void F4SkipsAPlayingOccupantWithoutACompleteLoad()
{
    PostFixture fixture;
    const PostSetupActions actions = PostActions(fixture);
    CharacterLoadBinding binding(s_objects, sizeof(s_objects), Slot, fixture.cells[1]);
    SetWorldOccupant(CharacterSlotPlaying, 5);
    const CharacterLoadTicket ticket = binding.AdmitAfterStock(1);
    assert(binding.AdvanceTransport(Transport) && binding.BeginLoad(ticket, actions) == LoadSubmitted);
    CharacterSaveRequest request = {0};
    assert(!binding.CaptureSave(ticket, 0xfedc, request) && !request[0]);
}

void F4KeepsTheCurrentTicketAfterStockClosesItsSocket()
{
    PostFixture fixture;
    const PostSetupActions actions = PostActions(fixture);
    CharacterLoadBinding binding(s_objects, sizeof(s_objects), Slot, fixture.cells[1]);
    SetWorldOccupant(CharacterSlotPlaying, 5);
    const CharacterLoadTicket ticket = binding.AdmitAfterStock(1);
    assert(binding.AdvanceTransport(Transport) && binding.BeginLoad(ticket, actions) == LoadSubmitted);
    CharacterLoadDelivery delivery;
    assert(CaptureCharacterLoad(Transport, LoadedCharacter, sizeof(LoadedCharacter), delivery));
    assert(binding.Deliver(delivery) == LoadReplyApplied);
    SetWorldOccupant(CharacterSlotPlaying, MAXDWORD);
    assert(!binding.OwnsCurrentOccupant(ticket));
    CharacterSaveRequest request;
    assert(binding.CaptureSave(ticket, 0, request) && request[0] == sizeof(request));
}

void F4RejectsAStillOpenReplacementSocket()
{
    PostFixture fixture;
    const PostSetupActions actions = PostActions(fixture);
    CharacterLoadBinding binding(s_objects, sizeof(s_objects), Slot, fixture.cells[1]);
    SetWorldOccupant(CharacterSlotPlaying, 5);
    const CharacterLoadTicket ticket = binding.AdmitAfterStock(1);
    assert(binding.AdvanceTransport(Transport) && binding.BeginLoad(ticket, actions) == LoadSubmitted);
    CharacterLoadDelivery delivery;
    assert(CaptureCharacterLoad(Transport, LoadedCharacter, sizeof(LoadedCharacter), delivery));
    assert(binding.Deliver(delivery) == LoadReplyApplied);
    SetWorldOccupant(CharacterSlotPlaying, 6);
    CharacterSaveRequest request = {0};
    assert(!binding.CaptureSave(ticket, 0, request) && !request[0]);
}

void F4RejectsTheRetiredTicketEvenWhenTheOldCellIsStillLoaded()
{
    PostFixture fixture;
    const PostSetupActions actions = PostActions(fixture);
    CharacterLoadBinding binding(s_objects, sizeof(s_objects), Slot, fixture.cells[1]);
    SetWorldOccupant(CharacterSlotPlaying, 5);
    const CharacterLoadTicket ticket = binding.AdmitAfterStock(1);
    assert(binding.AdvanceTransport(Transport) && binding.BeginLoad(ticket, actions) == LoadSubmitted);
    CharacterLoadDelivery delivery;
    assert(CaptureCharacterLoad(Transport, LoadedCharacter, sizeof(LoadedCharacter), delivery));
    assert(binding.Deliver(delivery) == LoadReplyApplied && binding.Retire(ticket));
    CharacterSaveRequest request = {0};
    assert(fixture.cells[1][0x34] == 1 && !binding.CaptureSave(ticket, 0xfedc, request) && !request[0]);
}

void ANewBindingCannotUseThePreviousOccupantsTicket()
{
    PostFixture first;
    const PostSetupActions firstActions = PostActions(first);
    SetWorldOccupant(CharacterSlotPlaying, 5);
    CharacterLoadBinding previous(s_objects, sizeof(s_objects), Slot, first.cells[1]);
    const CharacterLoadTicket oldTicket = previous.AdmitAfterStock(1);
    assert(previous.AdvanceTransport(Transport) && previous.BeginLoad(oldTicket, firstActions) == LoadSubmitted);
    assert(previous.Retire(oldTicket));
    SetWorldOccupant(CharacterSlotEmpty, MAXDWORD);
    CharacterSlotSnapshot vacancy;
    assert(previous.ReadStockSlot(vacancy) && vacancy.connected == CharacterSlotEmpty && vacancy.socket == MAXDWORD);

    PostFixture next;
    const PostSetupActions nextActions = PostActions(next);
    SetWorldOccupant(CharacterSlotPlaying, 5);
    const char newName[sizeof(ActiveCharacter.name)] = "NewKnight";
    memcpy(s_objects + Slot * Stride + StockNameOffset, newName, sizeof(newName));
    CharacterLoadBinding successor(s_objects, sizeof(s_objects), Slot, next.cells[1], oldTicket.serial);
    const CharacterLoadTicket newTicket = successor.AdmitAfterStock(1);
    assert(newTicket.serial == oldTicket.serial + 1 && successor.AdvanceTransport(Transport + 1));
    assert(successor.BeginLoad(oldTicket, nextActions) == PostSetupSkipped);
    assert(successor.BeginLoad(newTicket, nextActions) == LoadSubmitted);
    CharacterLoadDelivery delivery;
    assert(CaptureCharacterLoad(Transport, LoadedCharacter, sizeof(LoadedCharacter), delivery));
    assert(successor.Deliver(delivery) == LoadReplyIgnored && next.cells[1][0x34] == 0);
}

const unsigned long FixtureConnectionEpoch = 7;
const DWORD LifecycleSocket = 5;

int __cdecl StockLoadFailsAfterNameCopy(unsigned char*, unsigned index)
{
    assert(index == Slot);
    SetWorldOccupant(CharacterSlotSelecting, LifecycleSocket);
    return 0;
}

int __cdecl StockLoadSucceeds(unsigned char*, unsigned index)
{
    assert(index == Slot);
    SetWorldOccupant(CharacterSlotPlaying, LifecycleSocket);
    return 1;
}

struct StockRecord
{
    unsigned char* record;
    size_t bytes;
    StockCharacterSetup setup;
};

int LoadThroughStockRecord(void* context, unsigned index)
{
    const StockRecord& input = *static_cast<const StockRecord*>(context);
    return SetUpCharacter(input.record, input.bytes, index, input.setup);
}

struct SlotLifecycleFixture
{
    SlotLifecycleFixture() : binding(s_objects, sizeof(s_objects), Slot, post.cells[1]), host(binding), closeCalls(0)
    {
        PostActions(post);
        memset(s_character, 0, sizeof(s_character));
        SetObject(CharacterSlotConnected, LifecycleSocket);
        assert(host.AttachAfterStockAdd(FixtureConnectionEpoch));
        SetObject(CharacterSlotSelecting, LifecycleSocket);
    }

    CharacterLoadTicket Select(unsigned long epoch, StockCharacterSetup stockSetup)
    {
        StockRecord input = {s_character, CharacterBytes, stockSetup};
        return host.LoadFromStock(epoch, &LoadThroughStockRecord, &input);
    }

    PostFixture post;
    CharacterLoadBinding binding;
    CharacterSlotLifecycle host;
    unsigned closeCalls;

private:
    SlotLifecycleFixture(const SlotLifecycleFixture&);
    SlotLifecycleFixture& operator=(const SlotLifecycleFixture&);
};

int StockReturnToSelector(void* context, unsigned index)
{
    SlotLifecycleFixture& fixture = *static_cast<SlotLifecycleFixture*>(context);
    assert(index == Slot);
    ++fixture.closeCalls;
    CharacterLoadDelivery ready;
    assert(CaptureCharacterLoad(Transport, LoadedCharacter, sizeof(LoadedCharacter), ready));
    assert(fixture.binding.Deliver(ready) == LoadReplyIgnored);
    SetObject(CharacterSlotSelecting, LifecycleSocket);
    memset(s_objects + Slot * Stride + StockNameOffset, 0, sizeof(ActiveCharacter.name));
    return 1;
}

void StockFailureAfterNameCopyDoesNotCreateAnOccupant()
{
    SlotLifecycleFixture fixture;
    const CharacterLoadTicket failed = fixture.Select(FixtureConnectionEpoch, &StockLoadFailsAfterNameCopy);
    assert(!failed.serial);
    assert(!memcmp(s_objects + Slot * Stride + StockNameOffset, ActiveCharacter.name, sizeof(ActiveCharacter.name)));
    const CharacterLoadTicket selected = fixture.Select(FixtureConnectionEpoch, &StockLoadSucceeds);
    assert(selected.index == Slot && selected.serial == 1);
}

void LateStockCloseDoesNotEnterStockForTheSameNameSuccessor()
{
    SlotLifecycleFixture fixture;
    const CharacterLoadTicket first = fixture.Select(FixtureConnectionEpoch, &StockLoadSucceeds);
    const PostSetupActions actions = PostActions(fixture.post);
    assert(fixture.binding.AdvanceTransport(Transport));
    assert(first.serial && fixture.binding.BeginLoad(first, actions) == LoadSubmitted);
    CharacterCell before;
    memcpy(before, fixture.post.cells[1], sizeof(before));
    assert(fixture.host.ReturnToSelector(first, &StockReturnToSelector, &fixture));
    assert(fixture.closeCalls == 1 && !memcmp(before, fixture.post.cells[1], sizeof(before)));
    const CharacterLoadTicket next = fixture.Select(FixtureConnectionEpoch, &StockLoadSucceeds);
    assert(next.serial && next.serial != first.serial);
    unsigned char beforeClose[Stride];
    memcpy(beforeClose, s_objects + Slot * Stride, sizeof(beforeClose));
    assert(!fixture.host.ReturnToSelector(first, &StockReturnToSelector, &fixture));
    assert(fixture.closeCalls == 1 && !memcmp(beforeClose, s_objects + Slot * Stride, sizeof(beforeClose)));
    assert(!memcmp(before, fixture.post.cells[1], sizeof(before)));
    assert(fixture.binding.AdvanceTransport(Transport + 1));
    const PostSetupActions nextActions = PostActions(fixture.post);
    assert(fixture.binding.BeginLoad(next, nextActions) == LoadSubmitted);
}

void SocketInvalidationKeepsTheSlotReservedUntilDelete()
{
    SlotLifecycleFixture fixture;
    const unsigned long nextEpoch = FixtureConnectionEpoch + 1;
    const CharacterLoadTicket first = fixture.Select(FixtureConnectionEpoch, &StockLoadSucceeds);
    assert(first.serial && fixture.host.BeginDisconnect(FixtureConnectionEpoch));
    SetWorldOccupant(CharacterSlotPlaying, MAXDWORD);
    assert(!fixture.host.ConfirmDelete(FixtureConnectionEpoch));
    assert(!fixture.Select(FixtureConnectionEpoch, &StockLoadSucceeds).serial);
    SetObject(CharacterSlotConnected, LifecycleSocket);
    assert(!fixture.host.AttachAfterStockAdd(nextEpoch));
    SetObject(CharacterSlotEmpty, MAXDWORD);
    assert(!fixture.host.ConfirmDelete(nextEpoch));
    assert(fixture.host.ConfirmDelete(FixtureConnectionEpoch));
    SetObject(CharacterSlotConnected, LifecycleSocket);
    assert(!fixture.host.AttachAfterStockAdd(FixtureConnectionEpoch));
    assert(fixture.host.AttachAfterStockAdd(nextEpoch));
    SetObject(CharacterSlotSelecting, LifecycleSocket);
    const CharacterLoadTicket next = fixture.Select(nextEpoch, &StockLoadSucceeds);
    assert(next.serial && next.serial != first.serial);
    assert(!fixture.host.BeginDisconnect(FixtureConnectionEpoch));
    assert(!fixture.host.ConfirmDelete(FixtureConnectionEpoch));
}

namespace DS = MyDll::Protocol::DataServer;
const DS::ExpectedCharacterReply ExpectedDsCharacter = {Slot, "fixture", "Far"};
typedef unsigned char DsCharacterFrame[DS::CharacterReplyBytes];
DsCharacterFrame s_expectedStockFrame;

void MakeSyntheticDsCharacterReply(DsCharacterFrame& frame)
{
    const unsigned levelOffset = 0x1e;
    const unsigned skillBytes = 60;
    memset(frame, 0, sizeof(frame));
    frame[0] = DS::CharacterReplyMarker;
    frame[1] = DS::CharacterReplyBytes >> 8;
    frame[DS::CharacterReplyLowSizeOffset] = DS::CharacterReplyBytes & 0xff;
    frame[DS::CharacterReplyHeadOffset] = DS::CharacterReplyHead;
    frame[DS::CharacterReplyResultOffset] = 1;
    frame[DS::CharacterReplyIndexOffset] = Slot & 0xff;
    frame[DS::CharacterReplyIndexOffset + 1] = Slot >> 8;
    memcpy(frame + DS::CharacterReplyAccountOffset, ExpectedDsCharacter.account, sizeof(ExpectedDsCharacter.account));
    memcpy(frame + DS::CharacterReplyNameOffset, ExpectedDsCharacter.character, sizeof(ExpectedDsCharacter.character));
    frame[levelOffset] = 1;
    frame[DS::CharacterReplyMapOffset] = 18;
    frame[DS::CharacterReplyControlOffset] = 2;
    memset(frame + SkillsOffset, 0xff, skillBytes);
    const unsigned char skills[] = {0x11, 0x02, 0x03, 0x11, 0x04, 0x05, 0x3c, 0x06, 0x07, 0x3c, 0x08, 0x09};
    memcpy(frame + SkillsOffset, skills, sizeof(skills));
    frame[CharacterBytes - 1] = 0x5a;
    frame[sizeof(frame) - 1] = 0x6b;
}

CharacterLoadTicket LoadSyntheticDsReply(SlotLifecycleFixture& fixture, const unsigned char* frame, size_t bytes,
                                         StockCharacterSetup setup)
{
    const CharacterLoadTicket rejected = {0, 0};
    if (!DS::MatchesCharacterReply(frame, bytes, ExpectedDsCharacter))
        return rejected;
    DsCharacterFrame writable;
    memcpy(writable, frame, sizeof(writable));
    StockRecord input = {writable, sizeof(writable), setup};
    return fixture.host.LoadFromStock(FixtureConnectionEpoch, &LoadThroughStockRecord, &input);
}

int __cdecl StockChecksNormalizedDsFrame(unsigned char* record, unsigned index)
{
    ++s_setupCalls;
    assert(index == Slot && !memcmp(record, s_expectedStockFrame, sizeof(s_expectedStockFrame)));
    SetObject(CharacterSlotPlaying, LifecycleSocket);
    unsigned char* const row = s_objects + Slot * Stride;
    memcpy(row + StockNameOffset, record + DS::CharacterReplyNameOffset, DS::CharacterIdentityBytes);
    row[StockNameOffset + DS::CharacterIdentityBytes] = 0;
    row[0xd9] = record[DS::CharacterReplyMapOffset];
    return 1;
}

void ExpectNormalizedDsFrame(const DsCharacterFrame& frame)
{
    memcpy(s_expectedStockFrame, frame, sizeof(s_expectedStockFrame));
    const unsigned char normalized[] = {0x11, 0x02, 0x03, 0x2d, 0x04, 0x05, 0, 0x06, 0x07, 0xff, 0x08, 0x09};
    memcpy(s_expectedStockFrame + SkillsOffset, normalized, sizeof(normalized));
}

void DsCharacterReplyRunsNormalizedStockSetupBeforeAdmission()
{
    SlotLifecycleFixture fixture;
    DsCharacterFrame frame, before;
    MakeSyntheticDsCharacterReply(frame);
    memcpy(before, frame, sizeof(before));
    ExpectNormalizedDsFrame(frame);
    const unsigned calls = s_setupCalls;
    const CharacterLoadTicket ticket =
        LoadSyntheticDsReply(fixture, frame, sizeof(frame), &StockChecksNormalizedDsFrame);
    assert(ticket.index == Slot && ticket.serial == 1 && s_setupCalls == calls + 1);
    assert(!memcmp(frame, before, sizeof(before)));
    CharacterSlotSnapshot slot;
    assert(fixture.binding.ReadStockSlot(slot) && slot.connected == CharacterSlotPlaying &&
           slot.socket == LifecycleSocket);
}

int __cdecl StockCallCounter(unsigned char*, unsigned)
{
    ++s_setupCalls;
    return 0;
}

void DsCharacterReplyRejectsInvalidWireBeforeStockSetup()
{
    SlotLifecycleFixture fixture;
    DsCharacterFrame frame;
    MakeSyntheticDsCharacterReply(frame);
    const unsigned calls = s_setupCalls;
    assert(!LoadSyntheticDsReply(fixture, frame, CharacterBytes, &StockCallCounter).serial);
    const unsigned invalidFields[] = {DS::CharacterReplyLowSizeOffset, DS::CharacterReplyHeadOffset,
                                      DS::CharacterReplyResultOffset,  DS::CharacterReplyIndexOffset,
                                      DS::CharacterReplyAccountOffset, DS::CharacterReplyNameOffset,
                                      DS::CharacterReplyControlOffset};
    for (unsigned i = 0; i < sizeof(invalidFields) / sizeof(invalidFields[0]); ++i)
    {
        unsigned char& byte = frame[invalidFields[i]];
        byte ^= 1;
        assert(!LoadSyntheticDsReply(fixture, frame, sizeof(frame), &StockCallCounter).serial);
        byte ^= 1;
    }
    assert(s_setupCalls == calls);
    CharacterSlotSnapshot slot;
    assert(fixture.binding.ReadStockSlot(slot) && slot.connected == CharacterSlotSelecting);
}

struct EntryProbe
{
    const CharacterCell* cell;
    char trace[8];
    unsigned count;
    bool acceptsLoad;
    bool loseRowAfterGate;
};

void TraceEntry(void* context, unsigned index, char event)
{
    EntryProbe& probe = *static_cast<EntryProbe*>(context);
    assert(index == Slot && probe.count < sizeof(probe.trace) - 1);
    probe.trace[probe.count++] = event;
    probe.trace[probe.count] = '\0';
}

bool StageEntryLoad(void* context, unsigned long generation, const CharacterLoadRequest& request)
{
    const EntryProbe& probe = *static_cast<EntryProbe*>(context);
    static const CharacterCell cleared = {0};
    static const CharacterLoadRequest expected = {16, 0, 0xf1, 0xc0, 0x12, 'F', 'a', 'r'};
    assert(generation == Transport && !memcmp(*probe.cell, cleared, sizeof(cleared)));
    assert(!memcmp(request, expected, sizeof(expected)));
    TraceEntry(context, Slot, 'F');
    return probe.acceptsLoad;
}

void StageEntryGate(void* context, unsigned index, unsigned gate)
{
    assert(gate == 22);
    TraceEntry(context, index, 'G');
    if (static_cast<const EntryProbe*>(context)->loseRowAfterGate)
    {
        const DWORD changedIndex = Slot + 1;
        memcpy(s_objects + Slot * Stride, &changedIndex, sizeof(changedIndex));
    }
}

void StageEntryMapJoin(void* context, unsigned index)
{
    using namespace MyDll::Protocol;
    static const unsigned char stock[MapJoinBytes] = {ShortEncryptedFrame, MapJoinBytes, Character, MapJoin};
    unsigned char out[MapJoinBytes];
    unsigned long previousTail = 0;
    assert(TranslateMapJoin(stock, sizeof(stock), 0xbeef, out, previousTail));
    assert(out[MapJoinBytes - 2] == 0xef && out[MapJoinBytes - 1] == 0xbe);
    assert(SendRoute(out, sizeof(out)) == Closed);
    TraceEntry(context, index, 'J');
}

void StageEntryInventory(void* context, unsigned index)
{
    using namespace MyDll::Protocol;
    enum
    {
        StockBytes = InventoryHeaderBytes + StockInventoryRowBytes,
        TranslatedBytes = InventoryHeaderBytes + ClientInventoryRowBytes
    };
    static const unsigned char stock[StockBytes] = {WideEncryptedFrame, 0, StockBytes, Character, InventoryList, 1};
    const InventoryItem inventory[InventorySlots] = {{0, 0}};
    unsigned char out[MaxClientInventoryBytes];
    assert(TranslateInventory(stock, sizeof(stock), inventory, out) == TranslatedBytes);
    assert(out[1] == 0 && out[2] == TranslatedBytes && SendRoute(out, TranslatedBytes) == Closed);
    TraceEntry(context, index, 'I');
}

void StageEntrySkills(void* context, unsigned index)
{
    TraceEntry(context, index, 'S');
}

void StageEntryGuildRequest(void* context, unsigned index)
{
    TraceEntry(context, index, 'Q');
}

CharacterLoadTicket LoadEntryFixtureCharacter(SlotLifecycleFixture& fixture, bool stockSucceeds)
{
    DsCharacterFrame frame;
    MakeSyntheticDsCharacterReply(frame);
    ExpectNormalizedDsFrame(frame);
    assert(fixture.binding.AdvanceTransport(Transport));
    return LoadSyntheticDsReply(fixture, frame, sizeof(frame),
                                stockSucceeds ? &StockChecksNormalizedDsFrame : &StockLoadFailsAfterNameCopy);
}

bool StageEntryInFixture(SlotLifecycleFixture& fixture, const CharacterLoadTicket& ticket, EntryProbe& probe)
{
    const PostSetupActions post = {&probe, &StageEntryLoad, &StageEntryGate};
    const CharacterEntryStages stages = {&probe, &StageEntryMapJoin, &StageEntryInventory, &StageEntrySkills,
                                         &StageEntryGuildRequest};
    const unsigned sends = s_sendCalls;
    const bool staged = StageCharacterEntry(fixture.binding, ticket, post, stages);
    assert(s_sendCalls == sends);
    return staged;
}

void EntryStagesOutputsInNativeOrderWithoutWaitingForCustomDb(bool acceptsLoad)
{
    SlotLifecycleFixture fixture;
    const CharacterLoadTicket ticket = LoadEntryFixtureCharacter(fixture, true);
    EntryProbe probe = {&fixture.post.cells[1], "", 0, acceptsLoad, false};
    assert(ticket.serial && StageEntryInFixture(fixture, ticket, probe));
    assert(!strcmp(probe.trace, "FGJISQ"));
    static const CharacterCell cleared = {0};
    assert(!memcmp(fixture.post.cells[1], cleared, sizeof(cleared)));
    printf("Entry trace (%s F1): %s\n", acceptsLoad ? "queued" : "refused", probe.trace);
}

void EntryStagesNothingAfterStockFailure()
{
    SlotLifecycleFixture fixture;
    const CharacterLoadTicket ticket = LoadEntryFixtureCharacter(fixture, false);
    EntryProbe probe = {&fixture.post.cells[1], "", 0, true, false};
    CharacterCell before;
    memcpy(before, fixture.post.cells[1], sizeof(before));
    assert(!ticket.serial && !StageEntryInFixture(fixture, ticket, probe));
    assert(!probe.count && !memcmp(fixture.post.cells[1], before, sizeof(before)));
}

void EntryStagesNoOutputsIfIndexChangesAfterPostSetup()
{
    SlotLifecycleFixture fixture;
    const CharacterLoadTicket ticket = LoadEntryFixtureCharacter(fixture, true);
    EntryProbe probe = {&fixture.post.cells[1], "", 0, true, true};
    assert(ticket.serial && !StageEntryInFixture(fixture, ticket, probe));
    assert(!strcmp(probe.trace, "FG"));
}

struct LoadReplies
{
    CharacterLoadDelivery replies[2];
    unsigned count;
    unsigned limit;
};

bool QueueLoadReply(void* context, const CharacterLoadDelivery& delivery)
{
    LoadReplies& queue = *static_cast<LoadReplies*>(context);
    if (queue.count == queue.limit)
        return false;
    queue.replies[queue.count++] = delivery;
    return true;
}

void AppendLoadFailure(const unsigned char* source, unsigned char* target)
{
    const unsigned length = MyDll::Protocol::CustomDb::LoadFailureBytes;
    memcpy(target, source, length);
    target[0] = static_cast<unsigned char>(length);
    target[length - 1] = 3;
}

void F1ReceiverSeparatesFragmentedAndCoalescedReplies()
{
    LoadReplies queue;
    queue.count = 0;
    queue.limit = 2;
    CustomDbLoadReceiver receiver(Transport, &QueueLoadReply, &queue);
    assert(receiver.Feed(LoadedCharacter, 1) && queue.count == 0);
    assert(receiver.Feed(LoadedCharacter + 1, 2) && queue.count == 0);
    enum
    {
        ReceivedPrefix = 3,
        Remainder = sizeof(LoadedCharacter) - ReceivedPrefix
    };
    unsigned char combined[Remainder + MyDll::Protocol::CustomDb::LoadFailureBytes];
    memcpy(combined, LoadedCharacter + ReceivedPrefix, Remainder);
    AppendLoadFailure(LoadedCharacter, combined + Remainder);
    assert(receiver.Feed(combined, sizeof(combined)) && queue.count == 2);
    assert(queue.replies[0].originGeneration == Transport && queue.replies[1].originGeneration == Transport);
    assert(queue.replies[0].length == sizeof(LoadedCharacter) &&
           !memcmp(queue.replies[0].frame, LoadedCharacter, sizeof(LoadedCharacter)));
    assert(queue.replies[1].length == sizeof(combined) - Remainder &&
           !memcmp(queue.replies[1].frame, combined + Remainder, sizeof(combined) - Remainder));
    assert(receiver.Finish() && !receiver.Feed(LoadedCharacter, sizeof(LoadedCharacter)));
}

void F1ReceiverSealsOnTruncatedEofOrInvalidFrame()
{
    LoadReplies queue;
    queue.count = 0;
    queue.limit = 2;
    CustomDbLoadReceiver partial(Transport, &QueueLoadReply, &queue);
    assert(partial.Feed(LoadedCharacter, sizeof(LoadedCharacter) - 1));
    assert(!partial.Finish() && !partial.Feed(LoadedCharacter, sizeof(LoadedCharacter)));

    CustomDbLoadReceiver oversized(Transport + 1, &QueueLoadReply, &queue);
    const unsigned char wrongLength[] = {41, 0, 0xf1};
    assert(!oversized.Feed(wrongLength, sizeof(wrongLength)));
    assert(!oversized.Feed(LoadedCharacter, sizeof(LoadedCharacter)));

    CustomDbLoadReceiver wrongCommand(Transport + 2, &QueueLoadReply, &queue);
    const unsigned char wrongHead[] = {40, 0, 0xf2};
    assert(!wrongCommand.Feed(wrongHead, sizeof(wrongHead)));
    unsigned char wrongSlot[sizeof(LoadedCharacter)];
    memcpy(wrongSlot, LoadedCharacter, sizeof(wrongSlot));
    wrongSlot[3] = wrongSlot[4] = 0;
    CustomDbLoadReceiver badRow(Transport + 3, &QueueLoadReply, &queue);
    assert(!badRow.Feed(wrongSlot, sizeof(wrongSlot)));
    assert(queue.count == 0);
}

void F1ReceiverDoesNotReplayWhenItsQueueRefusesAFrame()
{
    LoadReplies queue;
    queue.count = 0;
    queue.limit = 1;
    CustomDbLoadReceiver receiver(Transport, &QueueLoadReply, &queue);
    unsigned char combined[2 * sizeof(LoadedCharacter)];
    memcpy(combined, LoadedCharacter, sizeof(LoadedCharacter));
    memcpy(combined + sizeof(LoadedCharacter), LoadedCharacter, sizeof(LoadedCharacter));
    assert(!receiver.Feed(combined, sizeof(combined)) && queue.count == 1);
    queue.limit = 2;
    assert(!receiver.Feed(LoadedCharacter, sizeof(LoadedCharacter)) && queue.count == 1);
}

class LocalF1Connection
{
public:
    LocalF1Connection()
    {
        const SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        assert(listener != INVALID_SOCKET);
        sockaddr_in address;
        memset(&address, 0, sizeof(address));
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        assert(bind(listener, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0);
        int addressBytes = sizeof(address);
        assert(getsockname(listener, reinterpret_cast<sockaddr*>(&address), &addressBytes) == 0);
        assert(listen(listener, 1) == 0);
        m_peer = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        assert(m_peer != INVALID_SOCKET);
        assert(connect(m_peer, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0);
        m_reader = accept(listener, NULL, NULL);
        assert(m_reader != INVALID_SOCKET && closesocket(listener) == 0);
        const DWORD timeoutMs = 2000;
        assert(setsockopt(m_reader, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeoutMs),
                          sizeof(timeoutMs)) == 0);
    }

    ~LocalF1Connection()
    {
        closesocket(m_reader);
        closesocket(m_peer);
    }

    void Transfer(const unsigned char* bytes, int count, CustomDbLoadReceiver& receiver) const
    {
        for (int sent = 0; sent < count;)
        {
            const int n = send(m_peer, reinterpret_cast<const char*>(bytes + sent), count - sent, 0);
            assert(n > 0);
            sent += n;
        }
        for (int read = 0; read < count;)
        {
            unsigned char chunk[8];
            const int remaining = count - read;
            const int wanted = remaining < static_cast<int>(sizeof(chunk)) ? remaining : sizeof(chunk);
            const int n = recv(m_reader, reinterpret_cast<char*>(chunk), wanted, 0);
            assert(n > 0 && receiver.Feed(chunk, n));
            read += n;
        }
    }

    bool FinishReader(CustomDbLoadReceiver& receiver) const
    {
        assert(shutdown(m_peer, SD_SEND) == 0);
        char byte;
        assert(recv(m_reader, &byte, 1, 0) == 0);
        return receiver.Finish();
    }

private:
    LocalF1Connection(const LocalF1Connection&);
    LocalF1Connection& operator=(const LocalF1Connection&);

    SOCKET m_peer;
    SOCKET m_reader;
};

void ReceiveNewF1(const LocalF1Connection& socket, CustomDbLoadReceiver& reader, LoadReplies& queue,
                  CharacterLoadBinding& binding)
{
    const unsigned next = queue.count;
    socket.Transfer(LoadedCharacter, sizeof(LoadedCharacter), reader);
    assert(queue.count == next + 1 && queue.replies[next].originGeneration == Transport + 1);
    assert(binding.Deliver(queue.replies[next]) == LoadReplyApplied);
}

void F1ReceiverKeepsItsSocketGenerationAfterReentry(bool newReplyFirst)
{
    PostFixture fixture;
    const PostSetupActions firstActions = PostActions(fixture);
    CharacterLoadBinding binding(s_objects, sizeof(s_objects), Slot, fixture.cells[1]);
    SetWorldOccupant(3, 5);
    assert(binding.AdvanceTransport(Transport));
    const CharacterLoadTicket first = binding.AdmitAfterStock(1);
    assert(first.serial && binding.BeginLoad(first, firstActions) == LoadSubmitted);

    LoadReplies queue;
    queue.count = 0;
    queue.limit = 2;
    const LocalF1Connection oldSocket;
    CustomDbLoadReceiver oldReader(Transport, &QueueLoadReply, &queue);
    const int cut = 7;
    oldSocket.Transfer(LoadedCharacter, cut, oldReader);
    assert(queue.count == 0);

    assert(binding.Retire(first) && binding.AdvanceTransport(Transport + 1));
    const CharacterLoadTicket replacement = binding.AdmitAfterStock(1);
    const PostSetupActions newActions = PostActions(fixture);
    assert(replacement.serial != first.serial && binding.BeginLoad(replacement, newActions) == LoadSubmitted);
    const LocalF1Connection newSocket;
    CustomDbLoadReceiver newReader(Transport + 1, &QueueLoadReply, &queue);

    if (newReplyFirst)
    {
        ReceiveNewF1(newSocket, newReader, queue, binding);
        assert(fixture.cells[1][0x34] == 1);
        fixture.cells[1][0x34] = 6;
    }
    CharacterCell beforeOldReply;
    memcpy(beforeOldReply, fixture.cells[1], sizeof(beforeOldReply));
    const unsigned delayed = queue.count;
    oldSocket.Transfer(LoadedCharacter + cut, sizeof(LoadedCharacter) - cut, oldReader);
    assert(queue.count == delayed + 1 && queue.replies[delayed].originGeneration == Transport);
    assert(binding.Deliver(queue.replies[delayed]) == LoadReplyIgnored);
    assert(!memcmp(fixture.cells[1], beforeOldReply, sizeof(beforeOldReply)));
    if (!newReplyFirst)
    {
        ReceiveNewF1(newSocket, newReader, queue, binding);
        assert(fixture.cells[1][0x34] == 1);
    }
}

LoadReplyResult DispatchFrontLoadReply(LoadReplies& queue, CharacterLoadBinding& binding)
{
    assert(queue.count > 0);
    const CharacterLoadDelivery front = queue.replies[0];
    for (unsigned i = 1; i < queue.count; ++i)
        queue.replies[i - 1] = queue.replies[i];
    --queue.count;
    return binding.Deliver(front);
}

void F1TransportCloseDropsQueuedRepliesBeforeAnyReconnect(bool partialEof)
{
    PostFixture fixture;
    const PostSetupActions actions = PostActions(fixture);
    CharacterCell& cell = fixture.cells[1];
    CharacterLoadBinding binding(s_objects, sizeof(s_objects), Slot, cell);
    SetWorldOccupant(3, 5);
    assert(binding.AdvanceTransport(Transport));
    const CharacterLoadTicket ticket = binding.AdmitAfterStock(1);
    assert(ticket.serial && binding.BeginLoad(ticket, actions) == LoadSubmitted);

    LoadReplies queue;
    queue.count = 0;
    queue.limit = 2;
    const LocalF1Connection socket;
    CustomDbLoadReceiver reader(Transport, &QueueLoadReply, &queue);
    socket.Transfer(LoadedCharacter, sizeof(LoadedCharacter), reader);
    unsigned char failed[MyDll::Protocol::CustomDb::LoadFailureBytes];
    AppendLoadFailure(LoadedCharacter, failed);
    socket.Transfer(failed, sizeof(failed), reader);
    if (partialEof)
        socket.Transfer(LoadedCharacter, 1, reader);
    assert(queue.count == 2 && socket.FinishReader(reader) == !partialEof);

    CharacterCell unchanged;
    memset(cell, 0xa5, sizeof(cell));
    memcpy(unchanged, cell, sizeof(unchanged));
    assert(binding.CloseTransport(reader.OriginGeneration()));
    assert(!binding.CloseTransport(reader.OriginGeneration()) && !binding.AdvanceTransport(Transport));
    assert(DispatchFrontLoadReply(queue, binding) == LoadReplyIgnored);
    assert(DispatchFrontLoadReply(queue, binding) == LoadReplyIgnored);
    assert(queue.count == 0 && !memcmp(cell, unchanged, sizeof(cell)));
    assert(binding.Retire(ticket));
}

void F1LateCloseCannotDropTheNextTransportsPendingReply()
{
    PostFixture fixture;
    const PostSetupActions firstActions = PostActions(fixture);
    CharacterLoadBinding binding(s_objects, sizeof(s_objects), Slot, fixture.cells[1]);
    SetWorldOccupant(3, 5);
    assert(binding.AdvanceTransport(Transport));
    const CharacterLoadTicket first = binding.AdmitAfterStock(1);
    assert(first.serial && binding.BeginLoad(first, firstActions) == LoadSubmitted);

    LoadReplies queue;
    queue.count = 0;
    queue.limit = 2;
    const LocalF1Connection oldSocket;
    CustomDbLoadReceiver oldReader(Transport, &QueueLoadReply, &queue);
    oldSocket.Transfer(LoadedCharacter, sizeof(LoadedCharacter), oldReader);
    assert(oldSocket.FinishReader(oldReader));
    assert(binding.Retire(first) && binding.AdvanceTransport(Transport + 1));
    const CharacterLoadTicket replacement = binding.AdmitAfterStock(1);
    const PostSetupActions newActions = PostActions(fixture);
    assert(replacement.serial != first.serial && binding.BeginLoad(replacement, newActions) == LoadSubmitted);

    const LocalF1Connection newSocket;
    CustomDbLoadReceiver newReader(Transport + 1, &QueueLoadReply, &queue);
    newSocket.Transfer(LoadedCharacter, sizeof(LoadedCharacter), newReader);
    assert(queue.count == 2 && !binding.CloseTransport(oldReader.OriginGeneration()));
    assert(DispatchFrontLoadReply(queue, binding) == LoadReplyIgnored && fixture.cells[1][0x34] == 0);
    assert(DispatchFrontLoadReply(queue, binding) == LoadReplyApplied && fixture.cells[1][0x34] == 1);
    assert(queue.count == 0);
}

class LoadDispatchTestLock
{
public:
    LoadDispatchTestLock()
    {
        InitializeCriticalSection(&section);
    }

    ~LoadDispatchTestLock()
    {
        DeleteCriticalSection(&section);
    }

    CRITICAL_SECTION section;

private:
    LoadDispatchTestLock(const LoadDispatchTestLock&);
    LoadDispatchTestLock& operator=(const LoadDispatchTestLock&);
};

struct LoadDispatchFixture
{
    LoadDispatchFixture()
        : binding(s_objects, sizeof(s_objects), Slot, post.cells[1]),
          dispatch(Transport, inbox, InboxCapacity, lock.section),
          reader(Transport, &CustomDbLoadDispatch::QueueReply, &dispatch)
    {
        const PostSetupActions actions = PostActions(post);
        SetWorldOccupant(3, 5);
        assert(binding.AdvanceTransport(Transport));
        const CharacterLoadTicket ticket = binding.AdmitAfterStock(1);
        assert(ticket.serial && binding.BeginLoad(ticket, actions) == LoadSubmitted);
    }

    enum
    {
        InboxCapacity = 2,
        CellCanary = 0xa5
    };
    PostFixture post;
    CharacterLoadBinding binding;
    CharacterLoadDelivery inbox[InboxCapacity];
    LoadDispatchTestLock lock;
    CustomDbLoadDispatch dispatch;
    CustomDbLoadReceiver reader;
    LocalF1Connection socket;

private:
    LoadDispatchFixture(const LoadDispatchFixture&);
    LoadDispatchFixture& operator=(const LoadDispatchFixture&);
};

void F1DispatchChoosesCloseWhenTheInboxIsAlreadyReady()
{
    LoadDispatchFixture fixture;
    fixture.socket.Transfer(LoadedCharacter, sizeof(LoadedCharacter), fixture.reader);
    unsigned char failed[MyDll::Protocol::CustomDb::LoadFailureBytes];
    AppendLoadFailure(LoadedCharacter, failed);
    fixture.socket.Transfer(failed, sizeof(failed), fixture.reader);
    assert(fixture.socket.FinishReader(fixture.reader));
    assert(fixture.dispatch.RecordClose(fixture.reader.OriginGeneration()));

    CharacterCell& cell = fixture.post.cells[1];
    CharacterCell unchanged;
    memset(cell, LoadDispatchFixture::CellCanary, sizeof(cell));
    memcpy(unchanged, cell, sizeof(unchanged));
    assert(fixture.dispatch.DispatchNext(fixture.binding) == LoadDispatchClosed);
    assert(!memcmp(cell, unchanged, sizeof(cell)));
    assert(fixture.dispatch.DispatchNext(fixture.binding) == LoadDispatchIgnored);
    assert(fixture.dispatch.DispatchNext(fixture.binding) == LoadDispatchIgnored);
    assert(fixture.dispatch.DispatchNext(fixture.binding) == LoadDispatchIdle);
    assert(!memcmp(cell, unchanged, sizeof(cell)));
}

void F1DispatchDeliversAReplyWhenNoCloseIsReady()
{
    LoadDispatchFixture fixture;
    fixture.socket.Transfer(LoadedCharacter, sizeof(LoadedCharacter), fixture.reader);
    assert(fixture.dispatch.DispatchNext(fixture.binding) == LoadDispatchApplied);
    assert(fixture.post.cells[1][0x34] == 1);
    assert(fixture.dispatch.DispatchNext(fixture.binding) == LoadDispatchIdle);
}

class LoadDispatchTestHandle
{
public:
    explicit LoadDispatchTestHandle(HANDLE handle) : m_handle(handle)
    {
        assert(m_handle);
    }

    ~LoadDispatchTestHandle()
    {
        CloseHandle(m_handle);
    }

    HANDLE Get() const
    {
        return m_handle;
    }

    void Wait() const
    {
        const DWORD timeoutMs = 5000;
        assert(WaitForSingleObject(m_handle, timeoutMs) == WAIT_OBJECT_0);
    }

private:
    LoadDispatchTestHandle(const LoadDispatchTestHandle&);
    LoadDispatchTestHandle& operator=(const LoadDispatchTestHandle&);

    HANDLE const m_handle;
};

struct LoadDispatchRace
{
    LoadDispatchRace()
        : inboxReady(CreateEventA(NULL, FALSE, FALSE, NULL)), startClose(CreateEventA(NULL, FALSE, FALSE, NULL)),
          startDispatch(CreateEventA(NULL, FALSE, FALSE, NULL)), enteringClose(CreateEventA(NULL, FALSE, FALSE, NULL)),
          enteringDispatch(CreateEventA(NULL, FALSE, FALSE, NULL)), closed(CreateEventA(NULL, TRUE, FALSE, NULL)),
          dispatched(CreateEventA(NULL, FALSE, FALSE, NULL))
    {
    }

    enum
    {
        Steps = 4
    };
    LoadDispatchFixture fixture;
    LoadDispatchTestHandle inboxReady;
    LoadDispatchTestHandle startClose;
    LoadDispatchTestHandle startDispatch;
    LoadDispatchTestHandle enteringClose;
    LoadDispatchTestHandle enteringDispatch;
    LoadDispatchTestHandle closed;
    LoadDispatchTestHandle dispatched;
    CustomDbLoadDispatchResult results[Steps];
    CharacterCell afterFirstStep;

private:
    LoadDispatchRace(const LoadDispatchRace&);
    LoadDispatchRace& operator=(const LoadDispatchRace&);
};

unsigned __stdcall ProduceLoadAndClose(void* context)
{
    LoadDispatchRace& race = *static_cast<LoadDispatchRace*>(context);
    LoadDispatchFixture& fixture = race.fixture;
    fixture.socket.Transfer(LoadedCharacter, sizeof(LoadedCharacter), fixture.reader);
    unsigned char failed[MyDll::Protocol::CustomDb::LoadFailureBytes];
    AppendLoadFailure(LoadedCharacter, failed);
    fixture.socket.Transfer(failed, sizeof(failed), fixture.reader);
    assert(fixture.socket.FinishReader(fixture.reader));
    assert(SetEvent(race.inboxReady.Get()));
    race.startClose.Wait();
    assert(SetEvent(race.enteringClose.Get()));
    assert(fixture.dispatch.RecordClose(fixture.reader.OriginGeneration()));
    assert(SetEvent(race.closed.Get()));
    return 0;
}

unsigned __stdcall DispatchLoadAgainstClose(void* context)
{
    LoadDispatchRace& race = *static_cast<LoadDispatchRace*>(context);
    LoadDispatchFixture& fixture = race.fixture;
    race.startDispatch.Wait();
    assert(SetEvent(race.enteringDispatch.Get()));
    race.results[0] = fixture.dispatch.DispatchNext(fixture.binding);
    memcpy(race.afterFirstStep, fixture.post.cells[1], sizeof(race.afterFirstStep));
    assert(SetEvent(race.dispatched.Get()));
    race.closed.Wait();
    for (unsigned i = 1; i < LoadDispatchRace::Steps; ++i)
        race.results[i] = fixture.dispatch.DispatchNext(fixture.binding);
    return 0;
}

void AssertContendersWaitForTheInboxLock(LoadDispatchRace& race, bool closeStartsFirst)
{
    const LoadDispatchTestHandle& firstStart = closeStartsFirst ? race.startClose : race.startDispatch;
    const LoadDispatchTestHandle& secondStart = closeStartsFirst ? race.startDispatch : race.startClose;
    const LoadDispatchTestHandle& firstEntry = closeStartsFirst ? race.enteringClose : race.enteringDispatch;
    const LoadDispatchTestHandle& secondEntry = closeStartsFirst ? race.enteringDispatch : race.enteringClose;
    EnterCriticalSection(&race.fixture.lock.section);
    assert(SetEvent(firstStart.Get()));
    firstEntry.Wait();
    assert(SetEvent(secondStart.Get()));
    secondEntry.Wait();
    const HANDLE completed[] = {race.closed.Get(), race.dispatched.Get()};
    const DWORD probeMs = 200;
    const DWORD status = WaitForMultipleObjects(sizeof(completed) / sizeof(completed[0]), completed, FALSE, probeMs);
    LeaveCriticalSection(&race.fixture.lock.section);
    assert(status == WAIT_TIMEOUT);
}

bool F1DispatchArbitratesWithAFullInboxAcrossThreads(bool closeStartsFirst)
{
    LoadDispatchRace race;
    CharacterCell& cell = race.fixture.post.cells[1];
    CharacterCell before;
    memset(cell, LoadDispatchFixture::CellCanary, sizeof(cell));
    memcpy(before, cell, sizeof(before));
    const LoadDispatchTestHandle producer(
        reinterpret_cast<HANDLE>(_beginthreadex(NULL, 0, &ProduceLoadAndClose, &race, 0, NULL)));
    const LoadDispatchTestHandle dispatcher(
        reinterpret_cast<HANDLE>(_beginthreadex(NULL, 0, &DispatchLoadAgainstClose, &race, 0, NULL)));
    race.inboxReady.Wait();
    AssertContendersWaitForTheInboxLock(race, closeStartsFirst);
    producer.Wait();
    dispatcher.Wait();

    const bool closedFirst = race.results[0] == LoadDispatchClosed;
    if (closedFirst)
    {
        assert(race.results[1] == LoadDispatchIgnored);
        assert(!memcmp(before, race.afterFirstStep, sizeof(before)));
    }
    else
    {
        assert(race.results[0] == LoadDispatchApplied && race.results[1] == LoadDispatchClosed);
        assert(race.afterFirstStep[0x34] == 1);
    }
    assert(race.results[2] == LoadDispatchIgnored && race.results[3] == LoadDispatchIdle);
    assert(!memcmp(race.afterFirstStep, cell, sizeof(cell)));
    return closedFirst;
}
} // namespace

int main()
{
    const SelectionHost host = {&Receive, &Send, &ServeList, s_objects};
    assert(BindSelection(s_boot, host, 220, 300));
    LoginDelegatesWithoutRewritingArguments();
    ServerListCloseDelegatesTheUnchangedReplyToNativeSend();
    ListContextOnlyLivesDuringNativeCall();
    CreationRequiresNativeSelectorAndCorrelatesSocket();
    PublishesTheNativeWireBodyDirectly();
    ProfileObservationAndWireAreSeparate();
    CharacterSetupPatchesOnlySkillIdsBeforeTheStockCall();
    CharacterSetupRejectsATruncatedRecordBeforeMutation();
    PostSetupSkipsAFailedStockLoad();
    PostSetupClearsOnlyTheCurrentCellBeforeQueuingF1();
    PostSetupRedirectsOnlyEventMapsEvenIfF1WasNotQueued();
    PostSetupDoesNotActWithoutTheExpectedOccupantAndGate();
    F1AppliesToThePendingOccupantOnce();
    F1DistinguishesZeroAndPositiveMarriageValues(0, 0);
    F1DistinguishesZeroAndPositiveMarriageValues(2, 4);
    F1RejectsStaleAndUnmatchedRepliesWithoutConsumingTheRequest();
    F1DoesNotRearmSameNameAfterSlotCancellation();
    F1RejectsMalformedFramesWithoutConsumingTheRequest();
    F1OnlyClearsTheFlagOnACorrelatedError(1);
    F1OnlyClearsTheFlagOnACorrelatedError(3);
    F1NameRequiresATerminatorAndDoesNotCompareBytesAfterIt();
    puts("PASS isolated character post-setup and CustomDB F1 (13 cases; world entry closed)");
    WindowSampleDistinguishesTheInstanceFromItsRegisteredClass();
    puts("PASS own-process WndProc (exact HWND, subclass, absent and destroyed)");
    F1BindingReadsTheStockRowAndStampsItsSubmission();
    F1BindingRejectsOldConnectionAndCloseAfterSameNameReentry();
    F1BindingDoesNotReplayPostSetupOnTransportRotation(false);
    F1BindingDoesNotReplayPostSetupOnTransportRotation(true);
    puts("PASS staged F1 binding (4 cases: stock row, reused slot and reconnect with pending/applied load)");
    F4PreservesTheLoadedFieldsBeforeNativeRetirement();
    F4NameIsZeroPaddedAfterTerminator();
    F4SkipsAPlayingOccupantWithoutACompleteLoad();
    F4KeepsTheCurrentTicketAfterStockClosesItsSocket();
    F4RejectsAStillOpenReplacementSocket();
    F4RejectsTheRetiredTicketEvenWhenTheOldCellIsStillLoaded();
    puts("PASS staged F4 capture (exact wire, unloaded, closing, replacement and retired ticket)");
    ANewBindingCannotUseThePreviousOccupantsTicket();
    puts("PASS distinct tickets across a modeled same-slot occupant transfer");
    StockFailureAfterNameCopyDoesNotCreateAnOccupant();
    LateStockCloseDoesNotEnterStockForTheSameNameSuccessor();
    SocketInvalidationKeepsTheSlotReservedUntilDelete();
    puts("PASS staged character lifetime (stock success, stale close, socket-only retirement)");
    DsCharacterReplyRunsNormalizedStockSetupBeforeAdmission();
    DsCharacterReplyRejectsInvalidWireBeforeStockSetup();
    puts("PASS staged DS C2/06 to occupant (synthetic frame, stock double, eight refusal cases)");
    EntryStagesOutputsInNativeOrderWithoutWaitingForCustomDb(true);
    EntryStagesOutputsInNativeOrderWithoutWaitingForCustomDb(false);
    EntryStagesNothingAfterStockFailure();
    EntryStagesNoOutputsIfIndexChangesAfterPostSetup();
    puts("PASS closed entry continuation (F1, gate, join, inventory, skills, guild; no publication)");
    F1ReceiverSeparatesFragmentedAndCoalescedReplies();
    F1ReceiverSealsOnTruncatedEofOrInvalidFrame();
    F1ReceiverDoesNotReplayWhenItsQueueRefusesAFrame();
    WSADATA sockets;
    assert(WSAStartup(MAKEWORD(2, 2), &sockets) == 0);
    F1ReceiverKeepsItsSocketGenerationAfterReentry(false);
    F1ReceiverKeepsItsSocketGenerationAfterReentry(true);
    puts("PASS staged F1 receiver (5 cases; both reply orders over TCP loopback)");
    F1TransportCloseDropsQueuedRepliesBeforeAnyReconnect(false);
    F1TransportCloseDropsQueuedRepliesBeforeAnyReconnect(true);
    F1LateCloseCannotDropTheNextTransportsPendingReply();
    puts("PASS staged F1 transport cutoff (3 cases: clean/truncated TCP EOF and late close)");
    F1DispatchDeliversAReplyWhenNoCloseIsReady();
    F1DispatchChoosesCloseWhenTheInboxIsAlreadyReady();
    puts("PASS staged F1 dispatch priority (close beats full inbox; open reply still applies)");
    const bool closeWonFirstRun = F1DispatchArbitratesWithAFullInboxAcrossThreads(true);
    const bool closeWonSecondRun = F1DispatchArbitratesWithAFullInboxAcrossThreads(false);
    printf("PASS staged F1 threaded arbitration (full inbox; first steps: %s, %s)\n",
           closeWonFirstRun ? "close" : "reply", closeWonSecondRun ? "close" : "reply");
    assert(WSACleanup() == 0);
    return 0;
}
