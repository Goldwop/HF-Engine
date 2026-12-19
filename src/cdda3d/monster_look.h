// cdda3d: what a client without a model for a monster's type can draw instead.
#pragma once
#ifndef CATA_SRC_CDDA3D_MONSTER_LOOK_H
#define CATA_SRC_CDDA3D_MONSTER_LOOK_H

#include <string>
#include <vector>

enum class creature_size : int;
struct mtype;

namespace cdda3d
{

std::string size_name( creature_size size );
std::vector<std::string> species_names( const mtype &type );

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_MONSTER_LOOK_H
