// cdda3d: every id a client may have to draw, for planning which models to make.
#pragma once
#ifndef CATA_SRC_CDDA3D_CATALOG_H
#define CATA_SRC_CDDA3D_CATALOG_H

namespace cdda3d
{

// Sends one "catalog" message for each kind of thing: terrain, furniture,
// monsters, items, fields, vehicle parts, effects and activities. It covers the
// data that is loaded, so in a game it includes the mods of that world.
void send_catalog();

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_CATALOG_H
