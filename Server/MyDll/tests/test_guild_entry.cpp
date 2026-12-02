#include "M1GuildAttachment.h"
#include "Protocol/GuildEntry.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

namespace
{
using namespace MyDll::Protocol;
using namespace MyDll::Boot;

const unsigned char Stock[] = {0xc2, 0, 9, 0x5b, 1, 0x12, 0xc1, 0x46, 0x95};
const UnalliedGuildEntry Attached = {
    4801, 0x4695, true, {'Q', 'A', 'G', 'u', 'i', 'l', 'd', 0}, {0x12, 0x34, 0x56, 0x78}};
const unsigned RecordedSlot = 4801;
const unsigned RecordedGuildNumber = 7;
const char RecordedMaster[] = "qshb76dd9";
const char RecordedGuild[] = "qgb76dd9";
const unsigned char RecordedStock[] = {0xc2, 0, 9, 0x5b, 1, 0x12, 0xc1, 0, 7};

void StageRecordedGuildNode(unsigned char (&node)[GuildNodeFixtureBytes])
{
    memset(node, 0, sizeof(node));
    node[0] = RecordedGuildNumber;
    memcpy(node + 0x004, RecordedGuild, sizeof(RecordedGuild));
    node[0x00d + 13] = 0x0a;
    node[0x02e] = 1;
    memcpy(node + 0x02f, RecordedMaster, sizeof(RecordedMaster));
    node[0x47b] = 0xc1;
    node[0x47c] = 0x12;
    node[0x543] = 1;
}

void NativeMasterAttachmentFormatsTheRecordedReloginPair()
{
    unsigned char node[GuildNodeFixtureBytes];
    StageRecordedGuildNode(node);
    UnalliedGuildEntry attached;
    assert(ReadFixtureMasterGuild(RecordedSlot, RecordedGuildNumber, RecordedMaster, RecordedGuild, node, attached));

    GuildEntryFrames out;
    assert(TranslateUnalliedGuildEntry(RecordedStock, sizeof(RecordedStock), attached, out));
    const unsigned char member[] = {0xc2, 0, 17, 0x65, 1, 7, 0, 0, 0, 0x80, 0, 0, 0x12, 0xc1, 0, 0, 0};
    unsigned char identity[GuildEntryIdentityBytes] = {0xc1, 60, 0x66, 0, 7};
    memcpy(identity + 17, RecordedGuild, GuildNameBytes);
    identity[25 + 13] = 0x0a;
    assert(memcmp(out.member, member, sizeof(member)) == 0);
    assert(memcmp(out.identity, identity, sizeof(identity)) == 0);
}

void AnUnaffiliatedObjectCannotBorrowTheFixtureNode()
{
    unsigned char node[GuildNodeFixtureBytes];
    StageRecordedGuildNode(node);
    UnalliedGuildEntry attached;
    assert(!ReadFixtureMasterGuild(RecordedSlot, 0, RecordedMaster, RecordedGuild, node, attached));
}

void TheMasterMustBeConnectedAtTheSameSlot()
{
    unsigned char node[GuildNodeFixtureBytes];
    StageRecordedGuildNode(node);
    UnalliedGuildEntry attached;
    assert(
        !ReadFixtureMasterGuild(RecordedSlot + 1, RecordedGuildNumber, RecordedMaster, RecordedGuild, node, attached));
}

void MoreThanOneMemberIsOutsideTheProfile()
{
    unsigned char node[GuildNodeFixtureBytes];
    StageRecordedGuildNode(node);
    node[0x02e] = 2;
    UnalliedGuildEntry attached;
    assert(!ReadFixtureMasterGuild(RecordedSlot, RecordedGuildNumber, RecordedMaster, RecordedGuild, node, attached));
}

void TheHistoricalLayoutCannotStandInForAnActiveMaster()
{
    unsigned char node[GuildNodeFixtureBytes];
    StageRecordedGuildNode(node);
    node[0x47b] = 0;
    node[0x47c] = 0;
    node[0x543] = 0;
    node[0x1b0] = 0xc1;
    node[0x1b1] = 0x12;
    node[0x1f6] = 1;
    UnalliedGuildEntry attached;
    assert(!ReadFixtureMasterGuild(RecordedSlot, RecordedGuildNumber, RecordedMaster, RecordedGuild, node, attached));
}

void AttachedMasterProducesTheOriginalPacketPair()
{
    const unsigned char member[] = {0xc2, 0, 17, 0x65, 1, 0x95, 0x46, 0, 0, 0x80, 0, 0, 0x12, 0xc1, 0, 0, 0};
    static const unsigned char identity[GuildEntryIdentityBytes] = {
        0xc1, 60, 0x66, 0,   0x95, 0x46, 0,   0,   0,   0, 0,    0,    0,    0,   0,
        0,    0,  'Q',  'A', 'G',  'u',  'i', 'l', 'd', 0, 0x12, 0x34, 0x56, 0x78};
    GuildEntryFrames out;
    memset(&out, 0xff, sizeof(out));
    assert(TranslateUnalliedGuildEntry(Stock, sizeof(Stock), Attached, out));
    assert(memcmp(out.member, member, sizeof(out.member)) == 0);
    assert(memcmp(out.identity, identity, sizeof(out.identity)) == 0);
}

void ARegularMemberHasNoMasterBit()
{
    UnalliedGuildEntry member = Attached;
    member.master = false;
    GuildEntryFrames out;
    memset(&out, 0xff, sizeof(out));
    assert(TranslateUnalliedGuildEntry(Stock, sizeof(Stock), member, out));
    assert(out.member[9] == 0);
}

void AFrameForAnotherSlotOrGuildDoesNotModifyOutput()
{
    UnalliedGuildEntry other = Attached;
    GuildEntryFrames sentinel;
    memset(&sentinel, 0xa5, sizeof(sentinel));
    GuildEntryFrames out = sentinel;
    ++other.memberIndex;
    assert(!TranslateUnalliedGuildEntry(Stock, sizeof(Stock), other, out));
    assert(memcmp(&out, &sentinel, sizeof(out)) == 0);
    other = Attached;
    ++other.guildNumber;
    assert(!TranslateUnalliedGuildEntry(Stock, sizeof(Stock), other, out));
    assert(memcmp(&out, &sentinel, sizeof(out)) == 0);
}

void AnIncompleteFrameOrAnUnattachedMemberIsNotAnEntry()
{
    GuildEntryFrames out = {{0}, {0}};
    UnalliedGuildEntry unattached = Attached;
    unattached.guildNumber = 0;
    assert(!TranslateUnalliedGuildEntry(Stock, sizeof(Stock), unattached, out));
    assert(!TranslateUnalliedGuildEntry(Stock, sizeof(Stock) - 1, Attached, out));
}
} // namespace

int main()
{
    NativeMasterAttachmentFormatsTheRecordedReloginPair();
    AnUnaffiliatedObjectCannotBorrowTheFixtureNode();
    TheMasterMustBeConnectedAtTheSameSlot();
    MoreThanOneMemberIsOutsideTheProfile();
    TheHistoricalLayoutCannotStandInForAnActiveMaster();
    AttachedMasterProducesTheOriginalPacketPair();
    ARegularMemberHasNoMasterBit();
    AFrameForAnotherSlotOrGuildDoesNotModifyOutput();
    AnIncompleteFrameOrAnUnattachedMemberIsNotAnEntry();
    puts("PASS M1 single-member guild entry (9 isolated cases, including the recorded original pair)");
    return 0;
}
