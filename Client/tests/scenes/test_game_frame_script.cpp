#include "Scenes/GameStepStages.h"

#include "Scenes/FrameScript.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace
{
using Client::Scenes::FrameStage;
using Client::Scenes::GameFrame;

struct ExpectedStage
{
    std::string_view name;
    std::uint32_t address;
};

// 02, "Qué corre en cada paso y qué en cada frame": the frame start (0x4eb620), the connection (0x638640) and the
// dialogs (0x623e70) before 0x636290; 06, "El paso del juego": the entry block, then 0x636da3 onward; after it, the
// cloth's wind (0x637cec). 0 is what only MuRet does: the cursor requests (P-C202) and the chat rooms' orders.
constexpr ExpectedStage StepRows[] = {
    {"frame start", 0x4eb620}, {"lost connection", 0x638640}, {"dialogs", 0x623e70},  {"entry", 0x6362b2},
    {"world", 0x636da3},       {"cloth wind", 0x637cec},      {"cursor requests", 0}, {"chat room orders", 0},
};

// 06, "El paso del juego", row by row. 0x6370ef (the fish) runs inside the birds' stage (Fauna::StepGameFauna), and
// 0x637119 and 0x637144..0x63717a read nothing. 0 is what only MuRet does.
constexpr ExpectedStage WorldRows[] = {
    {"world loaded", 0x636da3},    {"camera shake", 0x636dc2},   {"siege skill", 0x636dd4},
    {"light and waves", 0x636de8}, {"interface", 0x636ded},      {"fauna sounds", 0},
    {"objects", 0x63706a},         {"world clock", 0},           {"floor items", 0x637078},
    {"leaves", 0x637082},          {"birds and fish", 0x6370ea}, {"helpers", 0x6370f4},
    {"chat bubbles", 0x6370f9},    {"shop keys", 0x6370fe},      {"hero", 0x63710a},
    {"characters", 0x63710f},      {"damage numbers", 0x637114}, {"model effects", 0x63711e},
    {"joints", 0x637123},          {"particles", 0x637128},      {"ground marks", 0x63712d},
    {"camera tour", 0x637138},     {"function keys", 0x63717f},
};

void ExpectTheRows(std::span<const FrameStage<GameFrame>> stages, std::span<const ExpectedStage> rows)
{
    ASSERT_EQ(stages.size(), rows.size());
    for (std::size_t row = 0; row < rows.size(); ++row)
    {
        SCOPED_TRACE(rows[row].name);
        EXPECT_EQ(stages[row].name, rows[row].name);
        EXPECT_EQ(stages[row].address, rows[row].address);
        EXPECT_NE(stages[row].run, nullptr);
    }
}

TEST(GameFrameScriptTest, TheStepRunsTheOriginalFramesStagesInItsOrder)
{
    ExpectTheRows(Client::Scenes::GameStepStages(), StepRows);
}

TEST(GameFrameScriptTest, TheWorldStepFollowsTheResearchTable)
{
    ExpectTheRows(Client::Scenes::GameWorldStepStages(), WorldRows);
}

TEST(GameFrameScriptTest, TheWorldStepsAddressesGrowInsideTheStep)
{
    std::uint32_t previous = 0;
    for (const FrameStage<GameFrame>& stage : Client::Scenes::GameWorldStepStages())
    {
        if (stage.address == 0)
            continue;
        SCOPED_TRACE(stage.name);
        EXPECT_GT(stage.address, previous);
        previous = stage.address;
    }
}
} // namespace
