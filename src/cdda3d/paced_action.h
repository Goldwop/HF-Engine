// cdda3d: the client's move and attack commands, one at a time, in real time.
//
// The engine acts on a key at once, and a step ends the turn. A key held down
// would therefore run through many turns a second, and everybody else with it.
// So an action here takes the real time it costs in game time: the next one,
// and the real-time turn timer, wait until that has passed. That also makes
// heavy weapons slow and light ones fast.
#pragma once
#ifndef CATA_SRC_CDDA3D_PACED_ACTION_H
#define CATA_SRC_CDDA3D_PACED_ACTION_H

#include <chrono>
#include <optional>
#include <string>

struct point;

namespace cdda3d
{

enum class paced_action_type {
    move,   // never onto a creature
    attack, // only onto a creature
    drive,  // at the controls of a vehicle: x steers, y brakes and, negative, speeds up
    handbrake, // at the controls; has no direction
};

// Asks for an action towards a neighbouring tile. Replaces one that has not
// been made yet; a direction of zero just drops it.
void request_paced_action( paced_action_type type, const point &direction );

// When the requested action may be made, or nothing if there is none.
std::optional<std::chrono::steady_clock::time_point> paced_action_due();

// The direction action of the engine for a request that is due, for an input
// wait of this category, or nullptr. Outside of gameplay, and where a creature
// is in the way of a move or missing for an attack, the request is dropped.
const std::string *take_paced_action( const std::string &input_category );

// When the time that the player spends thinking starts to count. That is now,
// or when the last action is over. Called by the turn timer of handle_action.cpp.
std::chrono::steady_clock::time_point turn_timer_start();

// The engine's name for a direction of at most one tile each way, as its own
// direction keys give it. None at all is "pause", the player's own tile.
const std::string &direction_action( const point &direction );

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_PACED_ACTION_H
