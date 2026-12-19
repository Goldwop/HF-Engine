// cdda3d: tells the client about every melee attack the player sees.
#pragma once
#ifndef CATA_SRC_CDDA3D_COMBAT_H
#define CATA_SRC_CDDA3D_COMBAT_H

#include <string>

#include "coordinates.h"

class Creature;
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
        melee_report( Creature &attacker, Creature &target );

        void miss() const;
        void hit( const dealt_damage_instance &dealt, bool critical = false,
                  const std::string &technique = std::string() ) const;

    private:
        std::string attacker_; // ids, empty if not seen
        std::string target_;
        tripoint_abs_ms target_place_;
};

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_COMBAT_H
