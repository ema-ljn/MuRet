#include "CharacterEntryContinuation.h"

namespace MyDll
{
namespace Boot
{
bool StageCharacterEntry(CharacterLoadBinding& binding, const CharacterLoadTicket& ticket, const PostSetupActions& post,
                         const CharacterEntryStages& stages)
{
    if (!stages.mapJoin || !stages.inventory || !stages.skills || !stages.guildRequest)
        return false;
    if (binding.BeginLoad(ticket, post) == PostSetupSkipped || !binding.OwnsCurrentOccupant(ticket))
        return false;

    stages.mapJoin(stages.context, ticket.index);
    stages.inventory(stages.context, ticket.index);
    stages.skills(stages.context, ticket.index);
    stages.guildRequest(stages.context, ticket.index);
    return true;
}
} // namespace Boot
} // namespace MyDll
