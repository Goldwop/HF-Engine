// cdda3d: the client's move command, one step at a time, in real time.
//
// The engine acts on a key at once, and a step ends the turn. A key held down
// would therefore run through many turns a second, and everybody else with it.
// So a step here takes the real time it costs in game time: the next one, and
// the real-time turn timer, wait until that has passed.
#pragma once
#ifndef CATA_SRC_CDDA3D_PACED_MOVE_H
#define CATA_SRC_CDDA3D_PACED_MOVE_H

#include <chrono>
#include <optional>
#include <string>

struct point;

namespace cdda3d
{

// Asks for one step. Replaces a step that has not been made yet; a step of
// zero just drops it.
void request_move( const point &step );

// When the requested step may be made, or nothing if there is none.
std::optional<std::chrono::steady_clock::time_point> move_due();

// The direction action of a step that is due, for an input wait of this
// category, or nullptr. Outside of gameplay, and where a creature is in the
// way, the step is dropped: moving never attacks.
const std::string *take_move( const std::string &input_category );

// When the time that the player spends thinking starts to count. That is now,
// or when the last step is over. Called by the turn timer of handle_action.cpp.
std::chrono::steady_clock::time_point turn_timer_start();

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_PACED_MOVE_H
