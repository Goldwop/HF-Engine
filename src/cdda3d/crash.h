// cdda3d: tells the client about every crash of a vehicle that the player sees or is part of.
#pragma once
#ifndef CATA_SRC_CDDA3D_CRASH_H
#define CATA_SRC_CDDA3D_CRASH_H

#include <string>

#include "coordinates.h"

class Creature;
class vehicle;

namespace cdda3d
{

// A part of a vehicle hits a creature, or else the terrain or furniture of a tile. Make it
// before the damage is done: it remembers who was seen where, and in what health.
class crash_report
{
    public:
        crash_report( const vehicle &car, const tripoint_abs_ms &place, Creature *target );

        // The force is the damage to the part. "Broke" is about the terrain or furniture.
        void send( float force, bool broke ) const;

    private:
        const vehicle &car_;
        tripoint_abs_ms place_;
        Creature *target_;
        std::string target_id_; // empty if not seen
        int target_hp_ = 0;
        bool is_seen_;
};

// Two vehicles hit each other. The force is the damage to both together.
void report_crash( const vehicle &car, const vehicle &other, const tripoint_abs_ms &place,
                   float force );

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_CRASH_H
