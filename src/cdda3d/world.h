// cdda3d: the "world" message: the player, the creatures the player sees, what
// is on the tiles the player sees, recent messages and the clock.
#pragma once
#ifndef CATA_SRC_CDDA3D_WORLD_H
#define CATA_SRC_CDDA3D_WORLD_H

#include <string>
#include <vector>

class avatar;
class map;

namespace cdda3d
{

class visibility_layer;

// Positions are absolute map coordinates. Only what the engine says the
// player sees is included: creatures by the engine's own sight check, and
// creatures and objects only on tiles a visibility layer shows in detail. The
// player's level is the first layer.
std::string world_message( const map &here, avatar &player,
                           const std::vector<visibility_layer> &layers );

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_WORLD_H
