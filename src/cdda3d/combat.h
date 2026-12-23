// cdda3d: tells the client about every melee attack the player sees.
#pragma once
#ifndef CATA_SRC_CDDA3D_COMBAT_H
#define CATA_SRC_CDDA3D_COMBAT_H

#include <string>

#include "coordinates.h"

class Creature;
class item;
struct dealt_damage_instance;

namespace cdda3d
{

// One attack, reported by the game's melee code. Make it before the attack
// starts: it remembers who was seen where, because the blow may throw the
// target back into the dark. It says no more than the player saw: an unseen
// side is null, and an attack with nobody in sight is not sent.
class melee_report
{
    public:
        // Kind: "bite" or "grab", or empty for any other attack.
        melee_report( Creature &attacker, Creature &target, const std::string &kind = std::string() );

        void miss() const;
        void hit( const dealt_damage_instance &dealt, bool critical = false,
                  const std::string &technique = std::string() ) const;

    private:
        std::string attacker_; // ids, empty if not seen
        std::string target_;
        tripoint_abs_ms target_place_;
        std::string kind_;
};

// A vehicle hit a creature that the player sees. The vehicle's id is 0 if it is not seen.
void report_run_over( int vehicle, const std::string &target, const tripoint_abs_ms &target_place,
                      int damage );

// Writes the creature's id on its corpse, so the client can tell whose it is.
void mark_corpse( Creature &dead, item &corpse );
// The corpse's creature id, or empty if it has none.
std::string corpse_of( const item &corpse );

// A creature the player sees has died. Call while it is still on the map.
void report_death( Creature &dead, Creature *killer, bool left_corpse );

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_COMBAT_H
