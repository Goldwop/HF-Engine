# cdda3d: the Hell Followed engine bridge

This folder connects the CDDA engine to the Hell Followed client over a
loopback TCP connection. The protocol is described in `docs/PROTOCOL.md` of
the Hell Followed project. The game itself calls the bridge in a few places,
each marked with a `// cdda3d:` comment:

| Game file | Call | Why |
|---|---|---|
| `input_context.cpp` | `cdda3d::on_input_wait( category )` | mode switch, world and visibility updates |
| `do_turn.cpp` | `cdda3d::on_turn_start()` | client commands while the game is busy, pause |
| `handle_action.cpp` | `cdda3d::turn_timer_start()`, `unpaused_now()` | the real-time turn timer stops while paused, and starts after a step or attack is over |
| `input_context.cpp` | `cdda3d::requested_action( category )` | save and quit, moves, attacks and interactions, for the client |
| `melee.cpp`, `monster.cpp`, `mattack_actors.cpp` | `cdda3d::melee_report` | combat events |
| `vehicle_move.cpp`, `map.cpp` | `cdda3d::crash_report`, `report_crash()` | crash events |
| `activity_type.h/.cpp` | adds `activity_type::get_all()` | the id catalog |
| `main.cpp` | `cdda3d::set_in_game()` | whether a game is loaded |
| `loading_ui.cpp` | `cdda3d::on_loading()`, `on_loading_done()` | loading screen |
| `map.cpp` | `cdda3d::memorize_ids()` | ids in the map memory, not just symbols |
| `map.h` | `map::update_visibility_above()`, written in `visibility.cpp` | the levels above the player |
| `game.cpp` | `cdda3d::saving_scope` | the client waits while the engine saves |
| `action.cpp` | `cdda3d::direction_prompt` | the client shows "Smash where?" as a menu |
| `game_inventory.cpp` | `cdda3d::has_chosen_item()`, `chosen_item()` | an item chosen in the client needs no menu |
| `handle_action.cpp` | `cdda3d::has_chosen_item()` | eating a chosen item does not ask about grazing |
| `translation.cpp`, `npctalk.cpp`, `profession.cpp` | `cdda3d::replacement_of( text )` | texts of the data that name real brands read differently |
| `game.cpp` | `cdda3d::on_new_threat()` | the client stops passing time |
| `messages.h/.cpp` | adds `Messages::recent_entries()` | the log with its kinds, times and repeats |
| `game.cpp` | `cdda3d::show_achievement()` | the client shows the popup, and the game goes on |
| `item.cpp`, `options.cpp`, `wish.cpp` | the option `SHOW_GUN_VARIANTS` is hidden and has no effect | guns only ever have their generic names |
| `mondeath.h/.cpp`, `monster.cpp` | `mdeath::broken()` returns the remains it placed | a machine's remains are its body, marked like a corpse |

The build files (`CMakeLists.txt`, `src/CMakeLists.txt`,
`src/third-party/CMakeLists.txt`) and ImTui's curses include are changed in
the same marked way. Build with CMake and `-DCDDA3D=ON` (the default).

| File | Responsibility |
|---|---|
| `curses/curses.h`, `curses_grid.cpp` | the curses API on an in-memory 130x40 grid, used instead of ncurses/PDCurses |
| `screen.h` | whether the grid is sent to the client |
| `link.h/.cpp` | the TCP connection; sends hello on connect; exits when the client goes |
| `protocol.h/.cpp` | protocol version and the hello message |
| `client_input.h/.cpp` | keys and commands from the client; pause; the unpaused clock |
| `bridge.h/.cpp` | the hooks the game calls |
| `world.h/.cpp` | the world message |
| `tile_objects.h/.cpp` | vehicles, traps, fields and items in the world message |
| `vehicles.h/.cpp` | the vehicle messages: each vehicle whole, at its mount points |
| `vehicle_memory.h/.cpp` | vehicles as last seen, saved with the game |
| `crash.h/.cpp` | the crash message |
| `achievement_popup.h/.cpp` | the achievement message |
| `carried_items.h/.cpp` | the inventory message, the quickbar slots, and using an item |
| `interaction.h/.cpp` | what the player can do beside them, and the interact command |
| `tile_info.h/.cpp` | the info message, the answer to look |
| `visibility.h/.cpp` | the per-tile visibility layer |
| `status.h/.cpp` | the loading and saving messages |
| `save_and_quit.h/.cpp` | the save_and_quit command |
| `paced_action.h/.cpp` | the move and attack commands, at the pace of real time |
| `engine_action.h/.cpp` | the action command: an engine action by its name |
| `threat.h/.cpp` | whether the engine noticed a new hostile |
| `combat.h/.cpp` | the combat message |
| `catalog.h/.cpp` | the id catalog |
| `monster_look.h/.cpp` | size and species names |
| `terrain.h/.cpp` | the terrain chunks, and ids in the map memory |
| `looks_like.h` | the looks_like chain of a type |
| `test_commands.h/.cpp` | commands for automated tests only |
| `creature_ids.h/.cpp` | stable creature ids, saved with the game |
| `texts.h/.cpp` | the texts of `data/cdda3d/texts.json`, which replace those that name real brands |
