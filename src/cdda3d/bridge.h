// cdda3d: the places where the game calls the bridge.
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

// The action an input wait of this category returns instead of waiting for a
// key, because a client command asks for it, or nullptr to wait as usual.
// Called by input_context::handle_input().
const std::string *requested_action( const std::string &input_category );

// While one exists, the game asks for a direction ("Smash where?"). It waits in
// the gameplay category then, but the client has to show it as a menu.
class direction_prompt
{
    public:
        direction_prompt();
        ~direction_prompt();
        direction_prompt( const direction_prompt & ) = delete;
        direction_prompt &operator=( const direction_prompt & ) = delete;
};

// Called by main() when a game starts and when it has ended, so that the
// client knows whether there is something to save.
void set_in_game( bool loaded );

// Called by do_turn() at the start of every turn. Handles client commands
// that arrived while the game was busy, and holds the game while paused.
void on_turn_start();

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_BRIDGE_H
