#include "tile_objects.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "combat.h"
#include "coordinates.h"
#include "field.h"
#include "field_type.h"
#include "item.h"
#include "json.h"
#include "map.h"
#include "mapdata.h"
#include "trap.h"
#include "veh_type.h"
#include "visibility.h"
#include "vpart_position.h"

namespace cdda3d
{
namespace
{

struct tile_objects {
    std::string vehicle_part; // the one the engine would draw; empty if there is none
    std::string trap;         // empty if there is none
    std::vector<std::pair<std::string, int>> fields; // with their intensity
    std::vector<std::string> items; // in the engine's order
    // Of the bodies the player saw die: the creature's id and its item, a corpse or a machine's remains.
    std::vector<std::pair<std::string, std::string>> corpses;

    bool empty() const {
        return vehicle_part.empty() && trap.empty() && fields.empty() && items.empty();
    }
};

tile_objects objects_at( const map &here, const avatar &player, const tripoint_bub_ms &p )
{
    tile_objects found;
    if( const std::optional<vpart_reference> part = here.veh_at( p ).part_displayed() ) {
        found.vehicle_part = part->info().id.str();
    }
    const trap &trap_here = here.tr_at( p );
    if( trap_here.can_see( p, player ) ) {
        found.trap = trap_here.id.str();
    }
    for( const auto &[type, entry] : here.field_at( p ) ) {
        if( is_seen_field( type ) ) {
            found.fields.emplace_back( type.id().str(), entry.get_field_intensity() );
        }
    }
    if( shows_items( here, player, p ) ) {
        // The engine has no const way to a tile's items.
        for( const item &thing : const_cast<map &>( here ).i_at( p ) ) {
            found.items.push_back( thing.typeId().str() );
            std::string of = corpse_of( thing );
            if( !of.empty() ) {
                found.corpses.emplace_back( std::move( of ), thing.typeId().str() );
            }
        }
    }
    return found;
}

void write_objects_at( JsonOut &out, const tripoint_abs_ms &p, const tile_objects &objects )
{
    out.start_object();
    out.member( "x", p.x() );
    out.member( "y", p.y() );
    out.member( "z", p.z() );
    if( !objects.vehicle_part.empty() ) {
        out.member( "vehicle_part", objects.vehicle_part );
    }
    if( !objects.trap.empty() ) {
        out.member( "trap", objects.trap );
    }
    if( !objects.fields.empty() ) {
        out.member( "fields" );
        out.start_array();
        for( const auto &[id, intensity] : objects.fields ) {
            out.start_object();
            out.member( "id", id );
            out.member( "intensity", intensity );
            out.end_object();
        }
        out.end_array();
    }
    if( !objects.items.empty() ) {
        out.member( "items", objects.items );
    }
    if( !objects.corpses.empty() ) {
        out.member( "corpses" );
        out.start_array();
        for( const auto &[creature, item_id] : objects.corpses ) {
            out.start_object();
            out.member( "creature", creature );
            out.member( "item", item_id );
            out.end_object();
        }
        out.end_array();
    }
    out.end_object();
}

} // namespace

bool shows_items( const map &here, const avatar &player, const tripoint_bub_ms &p )
{
    const bool under_water = here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, p ) &&
                             here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, p );
    return here.sees_some_items( p, player ) && ( !under_water || player.is_underwater() );
}

bool is_seen_field( const field_type_id &type )
{
    // The engine marks the others with this symbol.
    return type->get_symbol() != "&";
}

void write_tile_objects( JsonOut &out, const map &here, const avatar &player,
                         const std::vector<visibility_layer> &layers )
{
    out.member( "objects" );
    out.start_array();
    for( const visibility_layer &layer : layers ) {
        for( int y = 0; y < layer.size(); ++y ) {
            for( int x = 0; x < layer.size(); ++x ) {
                const tripoint_abs_ms p = layer.north_west() + point( x, y );
                const tripoint_bub_ms local = here.get_bub( p );
                if( !layer.shows_detail( p ) || !here.inbounds( local ) ) {
                    continue;
                }
                const tile_objects objects = objects_at( here, player, local );
                if( !objects.empty() ) {
                    write_objects_at( out, p, objects );
                }
            }
        }
    }
    out.end_array();
}

} // namespace cdda3d
