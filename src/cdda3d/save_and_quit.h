// cdda3d: the client's "save_and_quit" command, carried out with the engine's
// own actions, so it does not depend on the player's key bindings: close any
// open menu, run "save", answer yes.
#pragma once
#ifndef CATA_SRC_CDDA3D_SAVE_AND_QUIT_H
#define CATA_SRC_CDDA3D_SAVE_AND_QUIT_H

#include <string>

class input_context;

namespace cdda3d
{

void request_save_and_quit();

// Drops the request. Called when the engine has tried to save, or cannot.
void forget_save_and_quit();

// True once after each request: an input wait in progress has to end so that
// the request can be seen.
bool take_save_and_quit_wakeup();

// The action that brings the game closer to saving, for an input wait of this
// category, or nullptr if nothing was requested. If the game is over, or a menu
// does not close, it drops the request and tells the client.
const std::string *save_and_quit_action( const input_context &context, const std::string &input_category );

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_SAVE_AND_QUIT_H
