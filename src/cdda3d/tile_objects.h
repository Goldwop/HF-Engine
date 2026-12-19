// cdda3d: what lies or stands on the tiles the player sees, besides terrain,
// furniture and creatures: vehicle parts, traps, fields and items.
#pragma once
#ifndef CATA_SRC_CDDA3D_TILE_OBJECTS_H
#define CATA_SRC_CDDA3D_TILE_OBJECTS_H

#include <vector>

#include "coordinates.h"
#include "type_id.h"

class JsonOut;
class avatar;
class map;

namespace cdda3d
{

class visibility_layer;

// Writes the "objects" of the "world" message: one entry for each tile that has
// any. Only tiles shown in detail count, and on them only what the engine's own
// map would show: no unnoticed traps, invisible fields or closed containers.
void write_tile_objects( JsonOut &out, const map &here, const avatar &player,
                         const std::vector<visibility_layer> &layers );

// Whether the player can see the items lying on a tile, as in map::draw_maptile().
bool shows_items( const map &here, const avatar &player, const tripoint_bub_ms &p );

// False for fields that the engine draws nothing for.
bool is_seen_field( const field_type_id &type );

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_TILE_OBJECTS_H
