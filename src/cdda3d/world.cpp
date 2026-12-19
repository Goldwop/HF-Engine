#include "world.h"

#include <sstream>
#include <vector>

#include "avatar.h"
#include "bodypart.h"
#include "calendar.h"
#include "character.h"
#include "creature.h"
#include "creature_ids.h"
#include "effect.h"
#include "game.h"
#include "item.h"
#include "item_location.h"
#include "json.h"
#include "looks_like.h"
#include "map.h"
#include "map_scale_constants.h"
#include "messages.h"
#include "monster.h"
#include "move_mode.h"
#include "mtype.h"
#include "npc.h"
#include "output.h"
#include "player_activity.h"
#include "visibility.h"

namespace cdda3d
{
namespace
{

constexpr size_t messages_sent = 5;

void write_position( JsonOut &out, const tripoint_abs_ms &p )
{
    out.member( "x", p.x() );
    out.member( "y", p.y() );
    out.member( "z", p.z() );
}

void write_item_summary( JsonOut &out, const item &thing )
{
    out.member( "id", thing.typeId().str() );
    out.member( "name", remove_color_tags( thing.tname() ) );
}

void write_effects( JsonOut &out, const Creature &creature )
{
    out.member( "effects" );
    out.start_array();
    for( const effect &active : creature.get_effects() ) {
        out.start_object();
        out.member( "id", active.get_id().str() );
        out.member( "body_part", active.get_bp().id().str() );
        out.member( "intensity", active.get_intensity() );
        out.end_object();
    }
    out.end_array();
}

void write_wielded( JsonOut &out, const Character &player )
{
    out.member( "wielded" );
    const item_location wielded = player.get_wielded_item();
    if( !wielded ) {
        out.write_null();
        return;
    }
    const item &weapon = *wielded;
    out.start_object();
    write_item_summary( out, weapon );
    // Engine move units per attack; the client paces attacks with it.
    out.member( "attack_cost", player.attack_speed( weapon ) );
    const bool uses_ammo = weapon.is_gun() && !weapon.ammo_types().empty();
    out.member( "ammo", uses_ammo ? weapon.ammo_remaining() : -1 );
    out.member( "ammo_max", uses_ammo ? weapon.ammo_capacity( *weapon.ammo_types().begin() ) : -1 );
    out.end_object();
}

void write_worn( JsonOut &out, const Character &player )
{
    out.member( "worn" );
    out.start_array();
    for( const item_location &clothing : player.get_visible_worn_items() ) {
        out.start_object();
        write_item_summary( out, *clothing );
        out.end_object();
    }
    out.end_array();
}

void write_activity( JsonOut &out, const Character &player )
{
    out.member( "activity" );
    if( !player.activity ) {
        out.write_null();
        return;
    }
    out.start_object();
    out.member( "id", player.activity.id().str() );
    out.member( "moves_total", player.activity.moves_total );
    out.member( "moves_left", player.activity.moves_left );
    out.end_object();
}

void write_player( JsonOut &out, avatar &player )
{
    out.member( "player" );
    out.start_object();
    out.member( "id", creature_id( player ) );
    write_position( out, player.pos_abs() );
    out.member( "name", player.get_name() );
    out.member( "hp", player.get_hp() );
    out.member( "hp_max", player.get_hp_max() );
    out.member( "moves", player.get_moves() );
    out.member( "stamina", player.get_stamina() );
    out.member( "stamina_max", player.get_stamina_max() );
    out.member( "move_mode", player.move_mode.str() );
    write_activity( out, player );
    write_wielded( out, player );
    write_worn( out, player );
    write_effects( out, player );
    out.end_object();
}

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

// What a client without a model for the type can draw instead.
void write_monster_look( JsonOut &out, const mtype &type )
{
    out.member( "looks_like", looks_like_chain( type.id ) );
    out.member( "species" );
    out.start_array();
    for( const species_id &species : type.species ) {
        out.write( species.str() );
    }
    out.end_array();
}

void write_creature( JsonOut &out, const avatar &player, Creature &creature,
                     const std::string &type )
{
    out.start_object();
    out.member( "id", creature_id( creature ) );
    out.member( "type", type );
    if( const monster *critter = creature.as_monster() ) {
        write_monster_look( out, *critter->type );
    }
    out.member( "size", size_name( creature.get_size() ) );
    write_position( out, creature.pos_abs() );
    out.member( "name", creature.get_name() );
    out.member( "hostile", creature.attitude_to( player ) == Creature::Attitude::HOSTILE );
    out.member( "hp", creature.get_hp() );
    out.member( "hp_max", creature.get_hp_max() );
    write_effects( out, creature );
    out.end_object();
}

// Seen by the engine's own sight check, on a tile that is shown in detail. A
// glow-only tile (visible_dark) shows no creatures.
bool is_shown( const map &here, const avatar &player, const Creature &creature,
               const visibility_layer &visibility )
{
    return player.sees( here, creature ) && visibility.shows_detail( creature.pos_abs() );
}

void write_creatures( JsonOut &out, const map &here, avatar &player,
                      const visibility_layer &visibility )
{
    out.member( "creatures" );
    out.start_array();
    for( monster &critter : g->all_monsters() ) {
        if( is_shown( here, player, critter, visibility ) ) {
            write_creature( out, player, critter, critter.type->id.str() );
        }
    }
    for( npc &person : g->all_npcs() ) {
        if( is_shown( here, player, person, visibility ) ) {
            write_creature( out, player, person, "npc" );
        }
    }
    out.end_array();
}

// Item piles on tiles the player sees in detail, in the engine's order.
void write_items( JsonOut &out, map &here, const avatar &player,
                  const visibility_layer &visibility )
{
    out.member( "items" );
    out.start_array();
    const tripoint_bub_ms center = player.pos_bub( here );
    for( int dy = -MAX_VIEW_DISTANCE; dy <= MAX_VIEW_DISTANCE; ++dy ) {
        for( int dx = -MAX_VIEW_DISTANCE; dx <= MAX_VIEW_DISTANCE; ++dx ) {
            const tripoint_bub_ms p = center + point( dx, dy );
            if( !here.inbounds( p ) || !visibility.shows_detail( here.get_abs( p ) ) ||
                !here.has_items( p ) ) {
                continue;
            }
            out.start_object();
            write_position( out, here.get_abs( p ) );
            out.member( "items" );
            out.start_array();
            for( const item &thing : here.i_at( p ) ) {
                out.write( thing.typeId().str() );
            }
            out.end_array();
            out.end_object();
        }
    }
    out.end_array();
}

void write_messages( JsonOut &out )
{
    out.member( "messages" );
    out.start_array();
    for( const auto &[time, text] : Messages::recent_messages( messages_sent ) ) {
        out.write( remove_color_tags( text ) );
    }
    out.end_array();
}

void write_clock( JsonOut &out )
{
    out.member( "turn", to_turn<int>( calendar::turn ) );
    out.member( "time_of_day", to_string_time_of_day( calendar::turn ) );
    out.member( "day", to_days<int>( calendar::turn - calendar::turn_zero ) + 1 );
    const auto [azimuth, altitude] = sun_azimuth_altitude( calendar::turn );
    out.member( "sun_azimuth", to_degrees( azimuth ) );
    out.member( "sun_altitude", to_degrees( altitude ) );
}

} // namespace

std::string world_message( map &here, avatar &player, const visibility_layer &visibility )
{
    std::ostringstream text;
    JsonOut out( text );
    out.start_object();
    out.member( "type", "world" );
    write_clock( out );
    write_player( out, player );
    write_creatures( out, here, player, visibility );
    write_items( out, here, player, visibility );
    write_messages( out );
    out.end_object();
    return text.str();
}

} // namespace cdda3d
