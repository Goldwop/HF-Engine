// cdda3d: what the player remembers of vehicles out of sight.
//
// The engine's map memory says on which tiles the player remembers a vehicle, and
// forgets them as soon as it moves or is gone. It keeps only one part for each tile, so
// this keeps the rest: the vehicle as it was when last seen. That is stored with the
// vehicle's own tags, which are saved with the game.
#pragma once
#ifndef CATA_SRC_CDDA3D_VEHICLE_MEMORY_H
#define CATA_SRC_CDDA3D_VEHICLE_MEMORY_H

#include <array>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "coordinates.h"

class avatar;
class map;
class vehicle;

namespace cdda3d
{

struct known_part {
    std::string id;
    std::string variant; // empty if it has only one
    bool broken = false;
    bool open = false;
    double direction = 0.0; // degrees
};

struct known_tile {
    tripoint_rel_ms offset; // from the vehicle's place to the map tile it is on
    std::vector<known_part> parts; // from the bottom up
};

struct known_vehicle {
    tripoint_abs_ms place;
    double facing = 0.0;   // degrees
    double steering = 0.0; // degrees
    std::array<double, 2> middle = {};
    std::array<double, 2> middle_offset = {};
    std::map<std::pair<int, int>, known_tile> tiles; // by mount point
};

// The engine remembers only vehicles that stand, and that the player neither drives nor drags.
bool is_memorable( const map &here, const vehicle &car );

// What the map memory keeps of a tile besides its terrain: a part of a vehicle, or else its furniture.
std::string decoration_at( const map &here, const tripoint_bub_ms &p );
// The furniture in what the map memory kept of a tile. Empty if it is something else.
std::string remembered_furniture( const std::string &decoration );
bool is_vehicle_remembered( const avatar &player, const tripoint_abs_ms &p );

// What was last stored with a vehicle. Nothing if it has moved since, or was never seen.
std::optional<known_vehicle> recall( const vehicle &car );
void remember( vehicle &car, const known_vehicle &known );
void forget( vehicle &car );

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_VEHICLE_MEMORY_H
