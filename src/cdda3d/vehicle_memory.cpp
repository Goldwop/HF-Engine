#include "vehicle_memory.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <sstream>

#include "avatar.h"
#include "debug.h"
#include "enums.h"
#include "flexbuffer_json.h"
#include "json.h"
#include "json_error.h"
#include "json_loader.h"
#include "map.h"
#include "map_memory.h"
#include "mapdata.h"
#include "units.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vpart_position.h"

namespace cdda3d
{
namespace
{

// Also how the engine itself marks vehicles in the map memory, and finds them to forget them.
const std::string memory_prefix = "vp_";
const std::string tag_prefix = "cdda3d_seen:";

enum part_flags { broken_flag = 1, open_flag = 2 };

bool starts_with( const std::string &text, const std::string &prefix )
{
    return text.compare( 0, prefix.size(), prefix ) == 0;
}

// Plain lists, because this ends up in every save: no names.
std::string to_text( const known_vehicle &known )
{
    std::ostringstream text;
    JsonOut out( text );
    out.start_array();
    out.write( std::vector<int> { known.place.x(), known.place.y(), known.place.z() } );
    out.write( std::vector<double> { known.facing, known.steering, known.middle[0], known.middle[1],
                                     known.middle_offset[0], known.middle_offset[1] } );
    out.start_array();
    for( const auto &[mount, tile] : known.tiles ) {
        out.start_array();
        out.write( std::vector<int> { mount.first, mount.second, tile.offset.x(), tile.offset.y(), tile.offset.z() } );
        for( const known_part &part : tile.parts ) {
            out.start_array();
            out.write( part.id );
            out.write( part.variant );
            out.write( ( part.broken ? broken_flag : 0 ) | ( part.open ? open_flag : 0 ) );
            out.write( part.direction );
            out.end_array();
        }
        out.end_array();
    }
    out.end_array();
    out.end_array();
    return text.str();
}

known_vehicle from_text( const std::string &text )
{
    known_vehicle known;
    const JsonArray all = json_loader::from_string( text );
    const JsonArray place = all.get_array( 0 );
    known.place = tripoint_abs_ms( place.get_int( 0 ), place.get_int( 1 ), place.get_int( 2 ) );
    const JsonArray numbers = all.get_array( 1 );
    known.facing = numbers.get_float( 0 );
    known.steering = numbers.get_float( 1 );
    known.middle = { numbers.get_float( 2 ), numbers.get_float( 3 ) };
    known.middle_offset = { numbers.get_float( 4 ), numbers.get_float( 5 ) };
    const JsonArray tiles = all.get_array( 2 );
    for( size_t i = 0; i < tiles.size(); ++i ) {
        const JsonArray tile = tiles.get_array( i );
        const JsonArray where = tile.get_array( 0 );
        known_tile &found = known.tiles[ { where.get_int( 0 ), where.get_int( 1 ) } ];
        found.offset = tripoint_rel_ms( where.get_int( 2 ), where.get_int( 3 ), where.get_int( 4 ) );
        for( size_t j = 1; j < tile.size(); ++j ) {
            const JsonArray part = tile.get_array( j );
            const int flags = part.get_int( 2 );
            found.parts.push_back( { part.get_string( 0 ), part.get_string( 1 ), ( flags & broken_flag ) != 0,
                                     ( flags & open_flag ) != 0, part.get_float( 3 ) } );
        }
    }
    return known;
}

std::set<std::string>::iterator find_tag( vehicle &car )
{
    const auto found = car.tags.lower_bound( tag_prefix );
    return found != car.tags.end() && starts_with( *found, tag_prefix ) ? found : car.tags.end();
}

} // namespace

bool is_memorable( const map &here, const vehicle &car )
{
    const avatar &player = get_avatar();
    const bool dragged = player.get_grab_type() == object_type::VEHICLE &&
                         const_cast<vehicle &>( car ).get_points().count( player.pos_abs() + player.grab_point ) > 0;
    return car.forward_velocity() == 0.0f && !car.player_in_control( here, player ) && !dragged;
}

std::string decoration_at( const map &here, const tripoint_bub_ms &p )
{
    if( const optional_vpart_position part = here.veh_at( p ) ) {
        const vpart_display shown = part->vehicle().get_display_of_tile( part->mount_pos() );
        if( !shown.id.is_null() && is_memorable( here, part->vehicle() ) ) {
            return memory_prefix + shown.id.str();
        }
    }
    const furn_id furniture = here.furn( p );
    return furniture ? furniture.id().str() : std::string();
}

std::string remembered_furniture( const std::string &decoration )
{
    return starts_with( decoration, memory_prefix ) ? std::string() : decoration;
}

bool is_vehicle_remembered( const avatar &player, const tripoint_abs_ms &p )
{
    return starts_with( player.get_memorized_tile( p ).get_dec_id(), memory_prefix );
}

std::optional<known_vehicle> recall( const vehicle &car )
{
    const auto tag = find_tag( const_cast<vehicle &>( car ) );
    if( tag == car.tags.end() ) {
        return std::nullopt;
    }
    try {
        known_vehicle known = from_text( tag->substr( tag_prefix.size() ) );
        const double turned = std::remainder( known.facing - units::to_degrees( car.face.dir() ), 360.0 );
        if( known.place == car.pos_abs() && std::abs( turned ) < 0.01 ) {
            return known;
        }
    } catch( const JsonError &error ) {
        DebugLog( D_WARNING, D_GAME ) << "cdda3d: unreadable vehicle memory: " << error.what();
    }
    return std::nullopt;
}

void remember( vehicle &car, const known_vehicle &known )
{
    std::string tag = tag_prefix + to_text( known );
    if( !car.has_tag( tag ) ) {
        forget( car );
        car.add_tag( tag );
    }
}

void forget( vehicle &car )
{
    for( auto tag = find_tag( car ); tag != car.tags.end(); tag = find_tag( car ) ) {
        car.tags.erase( tag );
    }
}

} // namespace cdda3d
