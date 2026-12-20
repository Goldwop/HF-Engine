#include "vehicles.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <map>
#include <optional>
#include <set>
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
#include "vehicle_memory.h"
#include "visibility.h"
#include "vpart_position.h"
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

// A vehicle of this turn: what the player sees of it, and remembers of the rest.
struct shown_vehicle {
    const vehicle *car;
    known_vehicle known;
    bool in_sight; // at least a part of it
};

std::map<const vehicle *, sent_vehicle> sent;
std::vector<shown_vehicle> shown; // in this turn
// What is stored with the vehicles, so that it is read only once.
std::map<const vehicle *, std::optional<known_vehicle>> recalled;
int next_id = 1;

using visibility_layers = std::vector<visibility_layer>;

bool is_shown( const visibility_layers &layers, const tripoint_abs_ms &p )
{
    return std::any_of( layers.begin(), layers.end(), [&p]( const visibility_layer & layer ) {
        return layer.shows_detail( p );
    } );
}

bool is_shown_as_memory( const visibility_layers &layers, const tripoint_abs_ms &p )
{
    return std::any_of( layers.begin(), layers.end(), [&p]( const visibility_layer & layer ) {
        return layer.at( p ) == tile_visibility::remembered;
    } );
}

// How far the wheels are turned: the way to the direction it is going to face, -180 to 180.
double steering_of( const vehicle &car )
{
    return std::remainder( units::to_degrees( car.turn_dir - car.face.dir() ), 360.0 );
}

// The middle is the mean of its mount points, and of the tiles that they are on now, relative to
// the vehicle's position. Of the whole vehicle, so that it does not shift as more
// of it comes into view. At a diagonal the engine's tiles form a longer, skewed shape than the
// vehicle has. Put middle on middle, a model of the true shape is as close to them as it gets.
void find_middle( const vehicle &car, known_vehicle &found )
{
    std::map<std::pair<int, int>, tripoint_rel_ms> tiles;
    for( const vpart_reference &part : car.get_all_parts() ) {
        const vehicle_part &piece = part.part();
        if( !piece.removed ) {
            tiles.try_emplace( { piece.mount.x(), piece.mount.y() }, piece.precalc[0] );
        }
    }
    const double count = std::max<double>( tiles.size(), 1.0 );
    for( const auto &[mount, offset] : tiles ) {
        found.middle[0] += mount.first / count;
        found.middle[1] += mount.second / count;
        found.middle_offset[0] += offset.x() / count;
        found.middle_offset[1] += offset.y() / count;
    }
}

// The vehicle as it is now, with the tiles that the player sees in detail.
known_vehicle look_at( const vehicle &car, const visibility_layers &layers )
{
    known_vehicle found;
    found.place = car.pos_abs();
    for( const vpart_reference &part : car.get_all_parts() ) {
        const vehicle_part &piece = part.part();
        if( !piece.removed && !piece.hidden && is_shown( layers, car.abs_part_pos( piece ) ) ) {
            // Where the engine puts this tile for the way the vehicle faces.
            known_tile &tile = found.tiles.try_emplace( { piece.mount.x(), piece.mount.y() },
                               known_tile{ piece.precalc[0], {} } ).first->second;
            tile.parts.push_back( { piece.info().id.str(), piece.variant, piece.is_broken(), piece.open,
                                    to_degrees( piece.direction ) } );
        }
    }
    if( !found.tiles.empty() ) {
        found.facing = to_degrees( car.face.dir() );
        found.steering = steering_of( car );
        find_middle( car, found );
    }
    return found;
}

std::optional<known_vehicle> &recalled_of( const vehicle &car )
{
    const auto [entry, is_new] = recalled.try_emplace( &car );
    if( is_new ) {
        entry->second = recall( car );
    } else if( entry->second && entry->second->place != car.pos_abs() ) {
        entry->second.reset(); // the engine has forgotten it as well
    }
    return entry->second;
}

// What the player knows of a vehicle, or nothing. Keeps it for when it is out of sight.
std::optional<shown_vehicle> show( const map &here, const avatar &player, vehicle &car,
                                   const visibility_layers &layers )
{
    known_vehicle now = look_at( car, layers );
    const bool in_sight = !now.tiles.empty();
    std::optional<known_vehicle> &before = recalled_of( car );
    if( in_sight && !is_memorable( here, car ) ) {
        before.reset();
        forget( car );
        return shown_vehicle{ &car, std::move( now ), true };
    }
    if( !before ) {
        if( !in_sight ) {
            return std::nullopt;
        }
        before = now;
    }
    // Its tiles out of sight stay as they were, for as long as the engine remembers them.
    known_vehicle known = in_sight ? now : *before;
    known_vehicle drawn = known;
    if( !in_sight ) {
        known.tiles.clear();
        drawn.tiles.clear();
    }
    for( const auto &[mount, tile] : before->tiles ) {
        const tripoint_abs_ms place = before->place + tile.offset;
        if( !is_shown( layers, place ) && is_vehicle_remembered( player, place ) ) {
            known.tiles.try_emplace( mount, tile );
            if( is_shown_as_memory( layers, place ) ) {
                drawn.tiles.try_emplace( mount, tile );
            }
        }
    }
    if( known.tiles.empty() ) {
        before.reset();
        forget( car );
        return std::nullopt;
    }
    remember( car, known );
    before = std::move( known );
    if( drawn.tiles.empty() ) {
        return std::nullopt;
    }
    return shown_vehicle{ &car, std::move( drawn ), in_sight };
}

void write_part( JsonOut &out, const known_part &part )
{
    out.start_object();
    out.member( "id", part.id );
    if( !part.variant.empty() ) {
        out.member( "variant", part.variant );
    }
    if( part.broken ) {
        out.member( "broken", true );
    }
    if( part.open ) {
        out.member( "open", true );
    }
    if( part.direction != 0.0 ) {
        out.member( "direction", part.direction );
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

std::string vehicle_message( const int id, vehicle &car, const known_vehicle &known )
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
    for( const auto &[mount, tile] : known.tiles ) {
        out.start_object();
        out.member( "mount", std::vector<int> { mount.first, mount.second } );
        out.member( "offset", std::vector<int> { tile.offset.x(), tile.offset.y(), tile.offset.z() } );
        out.member( "parts" );
        out.start_array();
        for( const known_part &part : tile.parts ) {
            write_part( out, part );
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

bool is_driven_by_player( const vehicle &car )
{
    return get_avatar().controlling_vehicle && is_player_in( car );
}

// Whether a roof of the vehicle hides the player from above.
bool covers_player( const vehicle &car )
{
    const optional_vpart_position part = get_map().veh_at( get_avatar().pos_abs() );
    return part && &part->vehicle() == &car &&
           car.part_with_feature( part->mount_pos(), VPFLAG_ROOF, false ) >= 0;
}

} // namespace

bool is_player_in( const vehicle &car )
{
    const optional_vpart_position part = get_map().veh_at( get_avatar().pos_abs() );
    return part && &part->vehicle() == &car;
}

int sent_vehicle_id( const vehicle &car )
{
    const auto found = sent.find( &car );
    return found != sent.end() ? found->second.id : 0;
}

void send_changed_vehicles( const map &here, const avatar &player,
                            const std::vector<visibility_layer> &layers )
{
    shown.clear();
    std::set<const vehicle *> present;
    // The engine has no const way to its vehicles.
    for( const wrapped_vehicle &found : const_cast<map &>( here ).get_vehicles() ) {
        vehicle &car = *found.v;
        present.insert( &car );
        std::optional<shown_vehicle> seen = show( here, player, car, layers );
        if( !seen ) {
            sent.erase( &car );
            continue;
        }
        shown.push_back( std::move( *seen ) );
        const auto [entry, is_new] = sent.try_emplace( &car, sent_vehicle{ next_id, "" } );
        if( is_new ) {
            ++next_id;
        }
        std::string message = vehicle_message( entry->second.id, car, shown.back().known );
        if( message != entry->second.parts ) {
            send_line( message );
            entry->second.parts = std::move( message );
        }
    }
    // Both sides forget what is neither seen nor remembered. It comes back with a new id.
    const auto forget_absent = [&present]( auto & cars ) {
        for( auto entry = cars.begin(); entry != cars.end(); ) {
            entry = present.count( entry->first ) > 0 ? std::next( entry ) : cars.erase( entry );
        }
    };
    forget_absent( sent );
    forget_absent( recalled );
}

void write_vehicles( JsonOut &out )
{
    out.member( "vehicles" );
    out.start_array();
    for( const shown_vehicle &entry : shown ) {
        const known_vehicle &known = entry.known;
        out.start_object();
        out.member( "id", sent.at( entry.car ).id );
        out.member( "x", known.place.x() );
        out.member( "y", known.place.y() );
        out.member( "z", known.place.z() );
        out.member( "middle", std::vector<double>( known.middle.begin(), known.middle.end() ) );
        out.member( "middle_offset", std::vector<double>( known.middle_offset.begin(), known.middle_offset.end() ) );
        out.member( "facing", known.facing );
        out.member( "steering", known.steering );
        out.member( "speed", entry.in_sight ? metres_per_second( entry.car->velocity ) : 0.0 );
        if( is_driven_by_player( *entry.car ) ) {
            out.member( "driving", true );
        }
        if( covers_player( *entry.car ) ) {
            out.member( "covers_player", true );
        }
        out.end_object();
    }
    out.end_array();
}

void forget_sent_vehicles()
{
    sent.clear();
    shown.clear();
    recalled.clear();
}

} // namespace cdda3d
