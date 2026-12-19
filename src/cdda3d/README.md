# cdda3d: the Hell Followed engine bridge

This folder connects the CDDA engine to the Hell Followed client over a
loopback TCP connection. The protocol is described in `docs/PROTOCOL.md` of
the Hell Followed project. The game itself calls the bridge in three places,
each marked with a `// cdda3d:` comment:

| Game file | Call | Why |
|---|---|---|
| `input_context.cpp` | `cdda3d::on_input_wait( category )` | mode switch, world and visibility updates |
| `do_turn.cpp` | `cdda3d::on_turn_start()` | client commands while the game is busy, pause |
| `handle_action.cpp` | `cdda3d::unpaused_now()` | the real-time turn timer stops while paused |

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
| `visibility.h/.cpp` | the per-tile visibility layer |
| `creature_ids.h/.cpp` | stable creature ids, saved with the game |
