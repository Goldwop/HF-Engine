// cdda3d: the terrain the player knows, sent in 16x16 chunks when it changes.
//
// Tiles the player sees in detail carry the true terrain. All others carry
// what the avatar's map memory holds, which may be out of date, so a change
// out of sight never reaches the client until the tile is seen again. The unseen
// outside of a partly known building is sent as it was when first drawn.
#pragma once
#ifndef CATA_SRC_CDDA3D_TERRAIN_H
#define CATA_SRC_CDDA3D_TERRAIN_H

#include <string>
#include <vector>

#include "coords_fwd.h"

class avatar;
class map;

namespace cdda3d
{

class visibility_layer;

// Called by map::draw_maptile() where the engine memorizes a tile. The text
// build memorizes a symbol only; this adds the terrain and furniture ids.
void memorize_ids( const map &here, const tripoint_bub_ms &p );

// Sends the "terrain" message of every chunk under the visibility layers that
// differs from what the client has.
void send_changed_terrain( const map &here, const avatar &player,
                           const std::vector<visibility_layer> &layers );

// The client starts a game with no terrain.
void forget_sent_terrain();

// The broad class of a terrain, for clients with no model for its id.
std::string terrain_class( const std::string &id );

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_TERRAIN_H
