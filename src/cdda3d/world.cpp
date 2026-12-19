#include "world.h"

#include <sstream>
#include <vector>

#include "avatar.h"
#include "bodypart.h"
#include "calendar.h"
#include "character.h"
#include "creature.h"
#include "creature_ids.h"
#include "display.h"
#include "effect.h"
#include "game.h"
#include "item.h"
#include "item_location.h"
#include "json.h"
#include "looks_like.h"
#include "map.h"
#include "map_scale_constants.h"
#include "messages.h"
#include "monster_look.h"
#include "monster.h"
#include "move_mode.h"
#include "mtype.h"
#include "npc.h"
#include "output.h"
#include "player_activity.h"
#include "threat.h"
#include "visibility.h"
#include "weather.h"
#include "weather_type.h"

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

void write_body_parts( JsonOut &out, const Character &player )
{
    out.member( "body_parts" );
    out.start_array();
    for( const bodypart_id &part : player.get_all_body_parts( get_body_part_flags::only_main ) ) {
        out.start_object();
        out.member( "id", part.id().str() );
        out.member( "name", body_part_name( part ) );
        out.member( "hp", player.get_part_hp_cur( part ) );
        out.member( "hp_max", player.get_part_hp_max( part ) );
        out.end_object();
    }
    out.end_array();
}

// In the engine's own words, as its sidebar shows them; empty if all is well.
void write_needs( JsonOut &out, const Character &player )
{
    out.member( "hunger", display::hunger_text_color( player ).first );
    out.member( "thirst", display::thirst_text_color( player ).first );
    out.member( "sleepiness", display::sleepiness_text_color( player ).first );
    out.member( "pain", display::pain_text_color( player ).first );
    out.member( "morale", player.get_morale_level() );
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
    write_body_parts( out, player );
    write_needs( out, player );
    write_activity( out, player );
    out.member( "unarmed_attack_cost", player.attack_speed( null_item_reference() ) );
    write_wielded( out, player );
    write_worn( out, player );
    write_effects( out, player );
    out.end_object();
}

// What a client without a model for the type can draw instead.
void write_monster_look( JsonOut &out, const mtype &type )
{
    out.member( "looks_like", looks_like_chain( type.id ) );
    out.member( "species", species_names( type ) );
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

void write_creatures( JsonOut &out, const map &here, const avatar &player )
{
    out.member( "creatures" );
    out.start_array();
    for( monster &critter : g->all_monsters() ) {
        if( is_creature_shown( here, player, critter ) ) {
            write_creature( out, player, critter, critter.type->id.str() );
        }
    }
    for( npc &person : g->all_npcs() ) {
        if( is_creature_shown( here, player, person ) ) {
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

void write_clock( JsonOut &out, const avatar &player )
{
    out.member( "turn", to_turn<int>( calendar::turn ) );
    // Exact only with a watch, and unknown indoors without one.
    out.member( "time_of_day", display::time_string( player ) );
    out.member( "day", to_days<int>( calendar::turn - calendar::turn_zero ) + 1 );
    out.member( "days_since_cataclysm", to_days<float>( calendar::turn - calendar::start_of_cataclysm ) );
    const auto [azimuth, altitude] = sun_azimuth_altitude( calendar::turn );
    out.member( "sun_azimuth", to_degrees( azimuth ) );
    out.member( "sun_altitude", to_degrees( altitude ) );
}

bool sees_outside( const map &here, const visibility_layer &visibility )
{
    const tripoint_abs_ms &start = visibility.north_west();
    for( int y = 0; y < visibility.size(); ++y ) {
        for( int x = 0; x < visibility.size(); ++x ) {
            const tripoint_abs_ms p = start + point( x, y );
            if( visibility.shows_detail( p ) && here.is_outside( here.get_bub( p ) ) ) {
                return true;
            }
        }
    }
    return false;
}

// Without a view outside, the sky would tell the player the time and the weather.
void write_sky( JsonOut &out, const map &here, const visibility_layer &visibility )
{
    out.member( "sky" );
    if( !sees_outside( here, visibility ) ) {
        out.write_null();
        return;
    }
    out.start_object();
    out.member( "sunlight", get_weather().weather_id->sun_multiplier );
    out.member( "moon_phase", static_cast<int>( get_moon_phase( calendar::turn ) ) );
    out.end_object();
}

} // namespace

std::string world_message( map &here, avatar &player, const visibility_layer &visibility )
{
    std::ostringstream text;
    JsonOut out( text );
    out.start_object();
    out.member( "type", "world" );
    write_clock( out, player );
    out.member( "new_threat", take_new_threat() );
    write_sky( out, here, visibility );
    write_player( out, player );
    write_creatures( out, here, player );
    write_items( out, here, player, visibility );
    write_messages( out );
    out.end_object();
    return text.str();
}

} // namespace cdda3d
