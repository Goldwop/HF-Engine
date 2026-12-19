// cdda3d: the "info" message: what the player can tell about one tile they see,
// in the engine's own words.
#pragma once
#ifndef CATA_SRC_CDDA3D_TILE_INFO_H
#define CATA_SRC_CDDA3D_TILE_INFO_H

#include <string>
#include <vector>

#include "coordinates.h"

class avatar;
class map;

namespace cdda3d
{

class visibility_layer;

// Says nothing (no entries) about a tile that no layer shows in detail.
std::string info_message( map &here, const avatar &player,
                          const std::vector<visibility_layer> &layers, const tripoint_abs_ms &place );

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_TILE_INFO_H
