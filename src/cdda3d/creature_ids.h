// cdda3d: stable ids for creatures, so the client can match them between updates.
#pragma once
#ifndef CATA_SRC_CDDA3D_CREATURE_IDS_H
#define CATA_SRC_CDDA3D_CREATURE_IDS_H

#include <string>

class Creature;

namespace cdda3d
{

// "player" for the avatar, "npc:<n>" for NPCs (their own character id) and
// "monster:<n>" for monsters. A monster's number is stored in the monster's
// own variables the first time it is asked for, so it is saved with the game.
std::string creature_id( Creature &critter );

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_CREATURE_IDS_H
