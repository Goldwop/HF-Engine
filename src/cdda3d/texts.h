// cdda3d: texts of the game's data that read differently in Hell Followed.
//
// data/cdda3d/texts.json gives new texts for those that name real brands, by
// the original text. The Hell Followed project writes it with
// scripts/gun_names.py, so the game's own data files stay as they are.
#pragma once
#ifndef CATA_SRC_CDDA3D_TEXTS_H
#define CATA_SRC_CDDA3D_TEXTS_H

#include <string>

namespace cdda3d
{

struct replaced_text {
    std::string text;
    // Empty if the table gives none.
    std::string plural;
};

// The new text for a text of the data, or null if it stays.
// Called from translation::deserialize().
const replaced_text *replacement_of( const std::string &original );

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_TEXTS_H
