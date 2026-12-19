#include "test_commands.h"

#include <cstdlib>

#include "flexbuffer_json.h"
#include "game.h"
#include "map.h"
#include "mapdata.h"
#include "type_id.h"

namespace cdda3d
{

bool handle_test_command( const std::string &type, const JsonObject &command )
{
    static const bool enabled = std::getenv( "CDDA3D_TEST" ) != nullptr;
    if( !enabled || ( type != "test_set_terrain" && type != "test_place_player" &&
                      type != "test_spawn_monster" ) ) {
        return false;
    }
    map &here = get_map();
    const tripoint_bub_ms p = here.get_bub( tripoint_abs_ms( command.get_int( "x" ),
                              command.get_int( "y" ), command.get_int( "z" ) ) );
    if( type == "test_set_terrain" ) {
        here.ter_set( p, ter_str_id( command.get_string( "terrain" ) ) );
        here.furn_set( p, furn_str_id::NULL_ID() );
    } else if( type == "test_spawn_monster" ) {
        g->place_critter_at( mtype_id( command.get_string( "monster" ) ), p );
    } else {
        g->place_player( p );
    }
    return true;
}

} // namespace cdda3d
