// cdda3d: the two places where the game calls the bridge.
//
// The bridge connects the engine to its client (see README.md in this folder
// and docs/PROTOCOL.md). These hooks are the only calls from the game's own
// files; each call site is marked with a "cdda3d:" comment.
#pragma once
#ifndef CATA_SRC_CDDA3D_BRIDGE_H
#define CATA_SRC_CDDA3D_BRIDGE_H

#include <string>

namespace cdda3d
{

// Called by input_context::handle_input() right before the game waits for a
// key. Tells the client whether the game is in gameplay or showing a menu and,
// in gameplay, sends the world and the visibility layer when they changed.
void on_input_wait( const std::string &input_category );

// Called by main() when a game starts and when it has ended, so that the
// client knows whether there is something to save.
void set_in_game( bool loaded );

// Called by do_turn() at the start of every turn. Handles client commands
// that arrived while the game was busy, and holds the game while paused.
void on_turn_start();

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_BRIDGE_H
