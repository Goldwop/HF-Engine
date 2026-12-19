// cdda3d: whether the curses screen is sent to the client.
//
// Curses drawing always updates the in-memory screen (curses_grid.cpp). The
// screen is only sent while streaming is on, which the bridge turns on while
// the game shows a menu and off during gameplay, where the client draws the
// world itself.
#pragma once
#ifndef CATA_SRC_CDDA3D_SCREEN_H
#define CATA_SRC_CDDA3D_SCREEN_H

namespace cdda3d
{

// Turning streaming on sends the current screen straight away.
void set_screen_streaming( bool enabled );

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_SCREEN_H
