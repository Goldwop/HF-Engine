// cdda3d: what the player can do with the things beside them, and the client's
// "interact" command, which does it through the engine's own actions.
#pragma once
#ifndef CATA_SRC_CDDA3D_INTERACTION_H
#define CATA_SRC_CDDA3D_INTERACTION_H

#include <string>
#include <vector>

#include "coordinates.h"

class JsonOut;
class avatar;
class map;

namespace cdda3d
{

class visibility_layer;

// Writes the "interactables" member of the world message: the player's tile and
// the eight around it, if seen, with what the engine would let the player do
// there, the most likely thing first.
void write_interactables( JsonOut &out, const map &here, const avatar &player,
                          const std::vector<visibility_layer> &layers );

// The next input wait in gameplay does this action at that place. Replaces one
// that has not been made yet.
void request_interaction( const std::string &action, const tripoint_abs_ms &place );

// True once after each request: an input wait in progress has to end so that
// the request can be seen.
bool take_interaction_wakeup();

// The engine action for a requested interaction, or nullptr. If the place does
// not offer it any more the request is dropped.
const std::string *take_interaction( const std::string &input_category );

// When the engine asks where to do what take_interaction() returned, this is
// the answer. Nullptr if the player has to be asked.
bool knows_direction();
const std::string *take_direction();

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_INTERACTION_H
