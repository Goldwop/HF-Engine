#include "crash.h"

#include <functional>
#include <sstream>

#include "avatar.h"
#include "combat.h"
#include "creature.h"
#include "creature_ids.h"
#include "json.h"
#include "link.h"
#include "map.h"
#include "vehicle.h"
#include "vehicles.h"
#include "visibility.h"

namespace cdda3d
{
namespace
{

bool is_place_seen( const tripoint_abs_ms &place )
{
    const map &here = get_map();
    return is_tile_shown( here, get_avatar(), here.get_bub( place ) );
}

void write_vehicle_id( JsonOut &out, const std::string &name, const vehicle &car )
{
    out.member( name );
    if( const int id = sent_vehicle_id( car ) ) {
        out.write( id );
    } else {
        out.write_null();
    }
}

void send_crash( const vehicle &car, const tripoint_abs_ms &place, const float force,
                 const bool is_player_inside, const std::function<void( JsonOut & )> &write_target )
{
    std::ostringstream text;
    JsonOut out( text );
    out.start_object();
    out.member( "type", "crash" );
    write_vehicle_id( out, "vehicle", car );
    out.member( "x", place.x() );
    out.member( "y", place.y() );
    out.member( "z", place.z() );
    out.member( "force", force );
    if( is_player_inside ) {
        out.member( "player_inside", true );
    }
    write_target( out );
    out.end_object();
    send_line( text.str() );
}

} // namespace

crash_report::crash_report( const vehicle &car, const tripoint_abs_ms &place, Creature *target ) :
    car_( car ), place_( place ), target_( target ), is_seen_( is_place_seen( place ) )
{
    if( target_ != nullptr ) {
        target_hp_ = target_->get_hp();
        if( is_creature_shown( get_map(), get_avatar(), *target_ ) ) {
            target_id_ = creature_id( *target_ );
        }
    }
}

void crash_report::send( const float force, const bool broke ) const
{
    const bool is_player_inside = is_player_in( car_ );
    // What only the player imagines stops no vehicle.
    if( ( !is_seen_ && !is_player_inside ) || ( target_ != nullptr && target_->is_hallucination() ) ) {
        return;
    }
    send_crash( car_, place_, force, is_player_inside, [&]( JsonOut & out ) {
        if( target_ == nullptr ) {
            out.member( "into", "terrain" );
            out.member( "broke", broke );
            return;
        }
        out.member( "into", "creature" );
        if( !target_id_.empty() ) {
            out.member( "creature", target_id_ );
        }
    } );
    if( !target_id_.empty() ) {
        report_run_over( sent_vehicle_id( car_ ), target_id_, place_, target_hp_ - target_->get_hp() );
    }
}

void report_crash( const vehicle &car, const vehicle &other, const tripoint_abs_ms &place,
                   const float force )
{
    const bool is_player_inside = is_player_in( car ) || is_player_in( other );
    if( !is_player_inside && !is_place_seen( place ) ) {
        return;
    }
    send_crash( car, place, force, is_player_inside, [&]( JsonOut & out ) {
        out.member( "into", "vehicle" );
        write_vehicle_id( out, "other_vehicle", other );
    } );
}

} // namespace cdda3d
