#include "Items/ItemNames.h"
#include "Items/EventTicketTexts.h"

#include "Core/Expected.h"
#include "Tables/ItemTable.h"
#include "Tables/TextTable.h"
#include "Monsters/NpcNames.h"
#include "support/ItemFiles.h"
#include "support/SceneDataFiles.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

// 0x5b1c70, an item's name, with the transformation ring (0x1a0a): the monsters of 0x7681eb8 (NpcName.txt).
namespace
{
using Client::Monsters::NpcName;
using Client::Monsters::NpcNameTable;

constexpr std::uint16_t TransformationRing = 0x1a0a;
constexpr std::uint16_t EventTicket = 0x1c0c;
// The Item.bmd byte that 0x5b1d54 reads from the record.
constexpr std::size_t PrizeOffset = 0x2d;

NpcName Record(std::uint16_t type, std::string_view name)
{
    NpcName record{};
    record.type = type;
    std::ranges::copy(name, record.name.begin());
    return record;
}

class ItemNamesTest : public ::testing::Test
{
protected:
    ItemNamesTest()
    {
        // 7 twice: 0x5b21a6 does not cut at the first one.
        table[3] = Record(7, "Gigante A");
        table[4] = Record(2, "Dragon");
        table[10] = Record(7, "Gigante B");
    }

    Client::Core::Expected<std::string, std::string> Name(std::int32_t level)
    {
        return Client::Items::ItemNameOf(nullptr, &texts, &table, TransformationRing, level, {});
    }

    NpcNameTable table = NpcNameTable(Client::Monsters::NpcNameCount);
    Client::Tables::TextTable texts = Client::Tests::MakeTextTable({{103, "Anillo"}});
};

// 0x5b21a6..0x5b21ef: the level's monster in 0x6c9338 (2, 7, 14, 8, 9 and 41 from 0 to 5) and, for each record of
// 0x7681eb8 with that type, sprintf(buffer, "%s %s", its name, the 103): the last one stays.
TEST_F(ItemNamesTest, TheTransformationRingTakesTheLastMonsterOfItsLevel)
{
    const auto giant = Name(1);
    ASSERT_TRUE(giant.HasValue()) << giant.Error();
    EXPECT_EQ(giant.Value(), "Gigante B Anillo");
    const auto dragon = Name(0);
    ASSERT_TRUE(dragon.HasValue()) << dragon.Error();
    EXPECT_EQ(dragon.Value(), "Dragon Anillo");
}

// Without a record of the monster (level 2's 14) it does not write the buffer: empty, like the others ItemNameOf does
// not write. From 6 to 10, 0x6c9338 reads the bytes of the next table (0x6c9350): 6 to 9 do not fit in 16 bits and
// 10's is 0xc7b1, which the table does not have. From 11 to 15, 0, the type of the table's empty records: the last one
// stays, with an empty name.
TEST_F(ItemNamesTest, TheTransformationRingWithoutItsMonsterLeavesTheBuffer)
{
    for (const std::int32_t level : {2, 6, 7, 10})
    {
        const auto name = Name(level);
        ASSERT_TRUE(name.HasValue()) << name.Error();
        EXPECT_EQ(name.Value(), "") << level;
    }
    const auto empty = Name(11);
    ASSERT_TRUE(empty.HasValue()) << empty.Error();
    EXPECT_EQ(empty.Value(), " Anillo");
}

// 0x5b1d52..0x5b1d6e: the level 2 0x1c0c (the ticket), sprintf(buffer, "%s" (0x6c98f0), 0x6c9350 + Item.bmd+0x2d ·
// 100): the prize among the ten 100-byte ones of the .data, in Korean (EUC-KR), with its bytes as is. 4 is "256M 램".
TEST(ItemNamesTicketTest, TheTicketOfLevelTwoNamesThePrizeOfItsRecord)
{
    const Client::Tables::ItemTable items =
        Client::Tests::ItemTableOf({}, {{.type = EventTicket, .offset = PrizeOffset, .value = 4}});
    const auto name = Client::Items::ItemNameOf(&items, nullptr, nullptr, EventTicket, 2, {});
    ASSERT_TRUE(name.HasValue()) << name.Error();
    EXPECT_EQ(name.Value(), "256M \xb7\xa5");
}

// Past the ten prizes, 0x6c9350 + i · 100 reads the .data that follows: 10 is the "\n" of 0x6c9738. Without Item.bmd,
// it cuts.
TEST(ItemNamesTicketTest, TheTicketPastTheTenPrizesNamesTheDataThatFollows)
{
    const Client::Tables::ItemTable items =
        Client::Tests::ItemTableOf({}, {{.type = EventTicket, .offset = PrizeOffset, .value = 10}});
    const auto name = Client::Items::ItemNameOf(&items, nullptr, nullptr, EventTicket, 2, {});
    ASSERT_TRUE(name.HasValue()) << name.Error();
    EXPECT_EQ(name.Value(), "\n");
    const auto unloaded = Client::Items::ItemNameOf(nullptr, nullptr, nullptr, EventTicket, 2, {});
    ASSERT_FALSE(unloaded.HasValue());
    EXPECT_NE(unloaded.Error().find("0x5b1c76"), std::string::npos) << unloaded.Error();
}

namespace
{
constexpr std::uint32_t TicketTexts = 256;

std::uint64_t HashOfTheTexts(const Client::Items::EventTicketGlobals& globals)
{
    constexpr std::uint64_t FnvOffset = 0xcbf29ce484222325ULL;
    constexpr std::uint64_t FnvPrime = 0x100000001b3ULL;
    std::uint64_t hash = FnvOffset;
    for (std::uint32_t index = 0; index < TicketTexts; ++index)
    {
        const std::string text = Client::Items::EventTicketTextOf(static_cast<std::uint8_t>(index), globals);
        for (const char byte : text + '\0')
        {
            hash ^= static_cast<unsigned char>(byte);
            hash *= FnvPrime;
        }
    }
    return hash;
}
} // namespace

// The 256 texts of 0x6c9350 + i · 100, each up to its '\0', with c32bbd5f's .data and its globals as they start: the
// ten prizes, then format strings and file names. 2,788 bytes, 11 of them empty, and the FNV-1a of each with its '\0'.
TEST(ItemNamesTicketTest, TheTextsAreTheBytesOfTheData)
{
    constexpr std::array<std::size_t, 10> Lengths{18, 14, 12, 30, 7, 17, 16, 9, 8, 20};
    const Client::Items::EventTicketGlobals globals{};
    std::size_t bytes = 0;
    std::size_t empty = 0;
    for (std::uint32_t index = 0; index < TicketTexts; ++index)
    {
        const std::string text = Client::Items::EventTicketTextOf(static_cast<std::uint8_t>(index), globals);
        if (index < Lengths.size())
        {
            EXPECT_EQ(text.size(), Lengths[index]) << index;
        }
        bytes += text.size();
        if (text.empty())
            ++empty;
    }
    EXPECT_EQ(bytes, 2788u);
    EXPECT_EQ(empty, 11u);
    EXPECT_EQ(HashOfTheTexts(globals), 0xebf07e507267988dULL);
    EXPECT_EQ(Client::Items::EventTicketTextOf(0, globals),
              "\xc8\xf7\xb5\xf9\xc5\xa9 \xb0\xed\xc7\xe2 \xbf\xa9\xc7\xe0\xb1\xc7");
    EXPECT_EQ(Client::Items::EventTicketTextOf(12, globals), "%3d%%");
    EXPECT_EQ(Client::Items::EventTicketTextOf(13, globals), "");
    EXPECT_EQ(Client::Items::EventTicketTextOf(28, globals), "PlayerTest");
    EXPECT_EQ(Client::Items::EventTicketTextOf(255, globals), "2\\Player\\");
}

// 27 starts at 0x6c9ddc, the object collapse's counter, which 0x606560 lowers by one each step also below −1. It runs
// over its delay (0x6c9de0) and the items' pulse (0x6c9de4, 0x6c9de8) up to the first 0 byte, and 0x6c9dec starts
// with one nobody writes.
TEST(ItemNamesTicketTest, TheText27RunsOverTheCollapseAndThePulse)
{
    using Client::Items::EventTicketGlobals;
    using Client::Items::EventTicketTextOf;
    EXPECT_EQ(EventTicketTextOf(27, EventTicketGlobals{}), "\xff\xff\xff\xff");
    EXPECT_EQ(EventTicketTextOf(27, EventTicketGlobals{.collapseCounter = -1501}), "\x23\xfa\xff\xff");
    EXPECT_EQ(EventTicketTextOf(27, EventTicketGlobals{.collapseCounter = 30}), "\x1e");
    EXPECT_EQ(EventTicketTextOf(27, EventTicketGlobals{.collapseCounter = -256}), "");
    EXPECT_EQ(EventTicketTextOf(27, EventTicketGlobals{.collapseDelay = -1.1f}), "\xff\xff\xff\xff\xcd\xcc\x8c\xbf");
    EXPECT_EQ(EventTicketTextOf(27, EventTicketGlobals{.collapseDelay = -1.1f, .itemPulse = {0.51f, 0.01f}}),
              "\xff\xff\xff\xff\xcd\xcc\x8c\xbf\x5c\x8f\x02\x3f\x0a\xd7\x23\x3c");
}

// 0x5b1d60 reads 27 the same way.
TEST(ItemNamesTicketTest, TheTicketOfRecord27NamesTheCollapseCounter)
{
    const Client::Tables::ItemTable items =
        Client::Tests::ItemTableOf({}, {{.type = EventTicket, .offset = PrizeOffset, .value = 27}});
    const auto name = Client::Items::ItemNameOf(&items, nullptr, nullptr, EventTicket, 2,
                                                Client::Items::EventTicketGlobals{.collapseCounter = -1501});
    ASSERT_TRUE(name.HasValue()) << name.Error();
    EXPECT_EQ(name.Value(), "\x23\xfa\xff\xff");
}

// Without the 0x7681eb8 table, it cuts.
TEST_F(ItemNamesTest, TheTransformationRingNeedsTheMonsterTable)
{
    const auto name = Client::Items::ItemNameOf(nullptr, &texts, nullptr, TransformationRing, 1, {});
    ASSERT_FALSE(name.HasValue());
    EXPECT_NE(name.Error().find("0x5b21a6"), std::string::npos) << name.Error();
}
} // namespace
