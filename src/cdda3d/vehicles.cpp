#include "vehicles.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <utility>

#include "avatar.h"
#include "coordinates.h"
#include "json.h"
#include "link.h"
#include "map.h"
#include "point.h"
#include "string_formatter.h"
#include "units.h"
#include "veh_type.h"
#include "vehicle.h"
#include "visibility.h"
#include "vpart_range.h"

namespace cdda3d
{
namespace
{

// Enough to follow a vehicle from turn to turn. Not saved: after loading, ids start over.
struct sent_vehicle {
    int id;
    std::string parts; // the last "vehicle" message
};

std::map<const vehicle *, sent_vehicle> sent;
std::vector<const vehicle *> seen; // in this turn
int next_id = 1;

using parts_by_mount = std::map<std::pair<int, int>, std::vector<const vehicle_part *>>;

bool is_shown( const std::vector<visibility_layer> &layers, const tripoint_abs_ms &p )
{
    return std::any_of( layers.begin(), layers.end(), [&p]( const visibility_layer & layer ) {
        return layer.shows_detail( p );
    } );
}

parts_by_mount seen_parts( const vehicle &car, const std::vector<visibility_layer> &layers )
{
    parts_by_mount found;
    for( const vpart_reference &part : car.get_all_parts() ) {
        const vehicle_part &piece = part.part();
        if( !piece.removed && !piece.hidden && is_shown( layers, car.abs_part_pos( piece ) ) ) {
            found[ { piece.mount.x(), piece.mount.y() } ].push_back( &piece );
        }
    }
    return found;
}

void write_part( JsonOut &out, const vehicle_part &part )
{
    out.start_object();
    out.member( "id", part.info().id.str() );
    if( !part.variant.empty() ) {
        out.member( "variant", part.variant );
    }
    if( part.is_broken() ) {
        out.member( "broken", true );
    }
    if( part.open ) {
        out.member( "open", true );
    }
    if( part.direction != 0_degrees ) {
        out.member( "direction", to_degrees( part.direction ) );
    }
    out.end_object();
}

// A number from 0 to 999 that the client picks the paint by. It is kept with the vehicle's own tags,
// which are saved, so that a vehicle looks the same whenever the player comes back to it.
int look_of( vehicle &car )
{
    static const std::string prefix = "cdda3d_look:";
    for( const std::string &tag : car.tags ) {
        if( tag.compare( 0, prefix.size(), prefix ) == 0 ) {
            return std::atoi( tag.c_str() + prefix.size() );
        }
    }
    // Not the engine's random numbers: showing a vehicle must not change the game.
    const tripoint_abs_ms place = car.pos_abs();
    const int look = std::hash<std::string>()( car.type.str() + string_format( ":%d:%d:%d", place.x(), place.y(),
                     place.z() ) ) % 1000;
    car.add_tag( prefix + std::to_string( look ) );
    return look;
}

std::string vehicle_message( const int id, vehicle &car, const parts_by_mount &tiles )
{
    std::ostringstream text;
    JsonOut out( text );
    out.start_object();
    out.member( "type", "vehicle" );
    out.member( "id", id );
    out.member( "prototype", car.type.str() );
    out.member( "look", look_of( car ) );
    out.member( "tiles" );
    out.start_array();
    for( const auto &[mount, parts] : tiles ) {
        // Where the engine puts this tile for the way the vehicle faces.
        const tripoint_rel_ms &offset = parts.front()->precalc[0];
        out.start_object();
        out.member( "mount", std::vector<int> { mount.first, mount.second } );
        out.member( "offset", std::vector<int> { offset.x(), offset.y(), offset.z() } );
        out.member( "parts" );
        out.start_array();
        for( const vehicle_part *part : parts ) {
            write_part( out, *part );
        }
        out.end_array();
        out.end_object();
    }
    out.end_array();
    out.end_object();
    return text.str();
}

double metres_per_second( const int velocity )
{
    return velocity / 100.0 * 0.44704; // the engine counts in hundredths of a mile per hour
}

// How far the wheels are turned: the way to the direction it is going to face, -180 to 180.
double steering_of( const vehicle &car )
{
    return std::remainder( units::to_degrees( car.turn_dir - car.face.dir() ), 360.0 );
}

bool is_driven_by_player( const vehicle &car )
{
    const avatar &player = get_avatar();
    if( !player.controlling_vehicle ) {
        return false;
    }
    const optional_vpart_position part = get_map().veh_at( player.pos_abs() );
    return part && &part->vehicle() == &car;
}

// Where the middle of a vehicle is: the mean of its mount points, and of the tiles that they are on
// now, relative to the vehicle's position. Of the whole vehicle, so that it does not shift as more
// of it comes into view. At a diagonal the engine's tiles form a longer, skewed shape than the
// vehicle has. Put middle on middle, a model of the true shape is as close to them as it gets.
void write_middle( JsonOut &out, const vehicle &car )
{
    std::map<std::pair<int, int>, tripoint_rel_ms> tiles;
    for( const vpart_reference &part : car.get_all_parts() ) {
        const vehicle_part &piece = part.part();
        if( !piece.removed ) {
            tiles.try_emplace( { piece.mount.x(), piece.mount.y() }, piece.precalc[0] );
        }
    }
    double mount_x = 0.0;
    double mount_y = 0.0;
    double offset_x = 0.0;
    double offset_y = 0.0;
    for( const auto &[mount, offset] : tiles ) {
        mount_x += mount.first;
        mount_y += mount.second;
        offset_x += offset.x();
        offset_y += offset.y();
    }
    const double count = std::max<double>( tiles.size(), 1.0 );
    out.member( "middle", std::vector<double> { mount_x / count, mount_y / count } );
    out.member( "middle_offset", std::vector<double> { offset_x / count, offset_y / count } );
}

} // namespace

void send_changed_vehicles( const map &here, const std::vector<visibility_layer> &layers )
{
    seen.clear();
    // The engine has no const way to its vehicles.
    for( const wrapped_vehicle &found : const_cast<map &>( here ).get_vehicles() ) {
        vehicle &car = *found.v;
        const parts_by_mount tiles = seen_parts( car, layers );
        if( tiles.empty() ) {
            continue;
        }
        seen.push_back( &car );
        const auto [entry, is_new] = sent.try_emplace( &car, sent_vehicle{ next_id, "" } );
        if( is_new ) {
            ++next_id;
        }
        std::string message = vehicle_message( entry->second.id, car, tiles );
        if( message != entry->second.parts ) {
            send_line( message );
            entry->second.parts = std::move( message );
        }
    }
    // Both sides forget what is out of sight. It comes back with a new id.
    for( auto entry = sent.begin(); entry != sent.end(); ) {
        const bool is_seen = std::find( seen.begin(), seen.end(), entry->first ) != seen.end();
        entry = is_seen ? std::next( entry ) : sent.erase( entry );
    }
}

void write_vehicles( JsonOut &out )
{
    out.member( "vehicles" );
    out.start_array();
    for( const vehicle *car : seen ) {
        const tripoint_abs_ms place = car->pos_abs();
        out.start_object();
        out.member( "id", sent.at( car ).id );
        out.member( "x", place.x() );
        out.member( "y", place.y() );
        out.member( "z", place.z() );
        write_middle( out, *car );
        out.member( "facing", to_degrees( car->face.dir() ) );
        out.member( "steering", steering_of( *car ) );
        out.member( "speed", metres_per_second( car->velocity ) );
        if( is_driven_by_player( *car ) ) {
            out.member( "driving", true );
        }
        out.end_object();
    }
    out.end_array();
}

void forget_sent_vehicles()
{
    sent.clear();
    seen.clear();
}

} // namespace cdda3d
