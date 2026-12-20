// cdda3d: the client shows a completed achievement itself, in place of CDDA's popup,
// which would stop the game until a key is pressed.
#pragma once
#ifndef CATA_SRC_CDDA3D_ACHIEVEMENT_POPUP_H
#define CATA_SRC_CDDA3D_ACHIEVEMENT_POPUP_H

class achievement;

namespace cdda3d
{

void show_achievement( const achievement &completed );

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_ACHIEVEMENT_POPUP_H
