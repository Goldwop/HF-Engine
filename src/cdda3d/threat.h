// cdda3d: whether the engine has just noticed a new hostile.
//
// CDDA counts the hostiles in view every turn. More than before is what stops
// its long activities, and what safe mode would react to.
#pragma once
#ifndef CATA_SRC_CDDA3D_THREAT_H
#define CATA_SRC_CDDA3D_THREAT_H

namespace cdda3d
{

// Called from game::mon_info_update().
void on_new_threat();

// Whether there was one since the last call.
bool take_new_threat();

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_THREAT_H
