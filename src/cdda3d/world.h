// cdda3d: the "world" message: the player, the creatures the player sees, the
// items on tiles the player sees, recent messages and the clock.
#pragma once
#ifndef CATA_SRC_CDDA3D_WORLD_H
#define CATA_SRC_CDDA3D_WORLD_H

#include <string>

class avatar;
class map;

namespace cdda3d
{

class visibility_layer;

// Positions are absolute map coordinates. Only what the engine says the
// player sees is included: creatures by the engine's own sight check, and
// creatures and items only on tiles the visibility layer shows in detail.
std::string world_message( map &here, avatar &player, const visibility_layer &visibility );

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_WORLD_H
