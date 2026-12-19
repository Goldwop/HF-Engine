#include "monster_look.h"

#include "creature.h"
#include "mtype.h"

namespace cdda3d
{

std::string size_name( const creature_size size )
{
    switch( size ) {
        case creature_size::tiny:
            return "tiny";
        case creature_size::small:
            return "small";
        case creature_size::large:
            return "large";
        case creature_size::huge:
            return "huge";
        default:
            return "medium";
    }
}

std::vector<std::string> species_names( const mtype &type )
{
    std::vector<std::string> names;
    for( const species_id &species : type.species ) {
        names.push_back( species.str() );
    }
    return names;
}

} // namespace cdda3d
