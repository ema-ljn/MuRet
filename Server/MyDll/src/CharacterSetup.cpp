#include "CharacterSetup.h"

namespace MyDll
{
namespace Boot
{
namespace
{
enum
{
    ClassOffset = 0x1d,
    ClassShift = 4,
    SkillsOffset = 0x338,
    SkillSlots = 20,
    SkillStride = 3,
    // 0x0045cfd4: the stock continuation copies the quest record.
    QuestRecordOffset = 0x387,
    QuestRecordBytes = 0x32,
    RequiredStockRecordBytes = QuestRecordOffset + QuestRecordBytes,
    EmptySkill = 0xff,
    RemovedSkill = 0x3c
};

struct BasicSkill
{
    unsigned char id;
    unsigned char characterClass;
};

const BasicSkill BasicSkills[] = {{0x2c, 1}, {0x2d, 0}, {0x2e, 2}, {0x39, 3}, {0x49, 3}, {0x4a, 4}, {0, 0}};

void RemoveDuplicateSkills(unsigned char* skills)
{
    for (unsigned i = 0; i < SkillSlots; ++i)
    {
        const unsigned char candidate = skills[i * SkillStride];
        bool found = false;
        for (unsigned j = 0; j < SkillSlots; ++j)
        {
            unsigned char& id = skills[j * SkillStride];
            if (id == candidate)
            {
                if (found)
                    id = EmptySkill;
                found = true;
            }
            if (id == RemovedSkill)
                id = EmptySkill;
        }
    }
}

void InsertIfMissing(unsigned char* skills, unsigned char id)
{
    unsigned char* empty = NULL;
    for (unsigned i = 0; i < SkillSlots; ++i)
    {
        unsigned char& candidate = skills[i * SkillStride];
        if (candidate == id)
            return;
        if (candidate == EmptySkill && empty == NULL)
            empty = &candidate;
    }
    if (empty != NULL)
        *empty = id;
}
} // namespace

// 0x1002bdb1
int SetUpCharacter(unsigned char* character, size_t writableBytes, unsigned index, StockCharacterSetup stockSetup)
{
    if (!character || writableBytes < RequiredStockRecordBytes || !IsPlayableCharacterIndex(index) || !stockSetup)
        return 0;

    unsigned char* skills = character + SkillsOffset;
    const unsigned char characterClass = static_cast<unsigned char>(character[ClassOffset] >> ClassShift);
    RemoveDuplicateSkills(skills);
    for (unsigned i = 0; i < sizeof(BasicSkills) / sizeof(BasicSkills[0]); ++i)
    {
        if (BasicSkills[i].characterClass == characterClass)
            InsertIfMissing(skills, BasicSkills[i].id);
    }
    return stockSetup(character, index);
}
} // namespace Boot
} // namespace MyDll
