// cdda3d: the client's "action" command: one of the engine's own actions by its
// name in keybindings.json, such as "toggle_run", whether or not it has a key.
#pragma once
#ifndef CATA_SRC_CDDA3D_ENGINE_ACTION_H
#define CATA_SRC_CDDA3D_ENGINE_ACTION_H

#include <string>

namespace cdda3d
{

// Replaces an action that has not been made yet.
void request_engine_action( const std::string &action );

// True once after each request: an input wait in progress has to end so that
// the request can be seen.
bool take_engine_action_wakeup();

// The requested action for an input wait of this category, or nullptr. Outside
// of gameplay and during an activity the request is dropped.
const std::string *take_engine_action( const std::string &input_category );

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_ENGINE_ACTION_H
