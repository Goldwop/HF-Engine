// cdda3d: what the client sends, and the pause that it controls.
//
// The client sends one message per line: a curses key code in decimal, or a
// JSON command object. Keys are handed to the game through curses getch().
// The commands are {"type":"pause"}, {"type":"resume"}, {"type":"save_and_quit"}
// (see save_and_quit.h), {"type":"action","id":"toggle_run"} (see
// engine_action.h) and {"type":"move","dx":1,"dy":0} (see
// paced_action.h).
//
// While paused, no turn advances: the game is held both where it waits for a
// key and between turns (see on_turn_start() in bridge.h). Keys that arrive
// while paused are kept and handled after resume, in order.
#pragma once
#ifndef CATA_SRC_CDDA3D_CLIENT_INPUT_H
#define CATA_SRC_CDDA3D_CLIENT_INPUT_H

#include <chrono>

namespace cdda3d
{

// The next key from the client, waiting at most timeout_ms milliseconds of
// unpaused time (forever if negative). Returns -1 (curses ERR) on timeout, or
// early when a command wants to answer the wait.
int next_key( int timeout_ms );

// Handles commands that arrived while the game was busy, without waiting.
// While paused, it waits here until the client resumes.
void handle_commands_between_turns();

// A clock that stands still while the game is paused. Real-time turns are
// measured with it, so that a pause neither ends a turn nor charges the
// player for the paused time.
std::chrono::steady_clock::time_point unpaused_now();

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_CLIENT_INPUT_H
