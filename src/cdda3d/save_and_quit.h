// cdda3d: the client's "save_and_quit" command, carried out with the engine's
// own actions, so it does not depend on the player's key bindings: close any
// open menu, run "save", answer yes.
#pragma once
#ifndef CATA_SRC_CDDA3D_SAVE_AND_QUIT_H
#define CATA_SRC_CDDA3D_SAVE_AND_QUIT_H

#include <string>

namespace cdda3d
{

void request_save_and_quit();

// Drops the request. Called when the engine has tried to save.
void forget_save_and_quit();

// True once after each request: an input wait in progress has to end so that
// the request can be seen.
bool take_save_and_quit_wakeup();

// The action an input wait of this category returns instead of waiting for a
// key, or nullptr to wait as usual. Called by input_context::handle_input().
const std::string *requested_action( const std::string &input_category );

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_SAVE_AND_QUIT_H
