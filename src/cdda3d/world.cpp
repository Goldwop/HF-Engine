#include "world.h"

#include <cmath>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "bodypart.h"
#include "calendar.h"
#include "character.h"
#include "color.h"
#include "creature.h"
#include "creature_ids.h"
#include "creature_tracker.h"
#include "display.h"
#include "effect.h"
#include "enums.h"
#include "flag.h"
#include "game.h"
#include "gun_mode.h"
#include "interaction.h"
#include "item.h"
#include "item_location.h"
#include "itype.h"
#include "json.h"
#include "looks_like.h"
#include "map.h"
#include "messages.h"
#include "monster_look.h"
#include "monster.h"
#include "move_mode.h"
#include "mtype.h"
#include "mutation.h"
#include "npc.h"
#include "output.h"
#include "player_activity.h"
#include "subbodypart.h"
#include "threat.h"
#include "tile_objects.h"
#include "vehicles.h"
#include "visibility.h"
#include "visitable.h"
#include "weather.h"
#include "weather_type.h"

namespace cdda3d
{
namespace
{

constexpr size_t messages_sent = 9;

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

// Rounds of the kind that is loaded, anywhere but in the weapon itself.
int rounds_in_reserve( const Character &player, const item &weapon )
{
    const itype_id loaded = weapon.ammo_current();
    if( loaded.is_null() ) {
        return 0;
    }
    int rounds = 0;
    player.visit_items( [&]( const item * thing, const item * ) {
        if( thing == &weapon ) {
            return VisitResponse::SKIP;
        }
        if( thing->typeId() == loaded ) {
            rounds += thing->count();
        }
        return VisitResponse::NEXT;
    } );
    return rounds;
}

void write_gun( JsonOut &out, const Character &player, const item &gun )
{
    out.member( "fire_mode", gun.gun_current_mode().tname() );
    const itype_id loaded = gun.ammo_current();
    if( !loaded.is_null() ) {
        out.member( "ammo_name", item::nname( loaded, 2 ) );
        out.member( "ammo_reserve", rounds_in_reserve( player, gun ) );
    }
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
    if( weapon.is_gun() ) {
        write_gun( out, player, weapon );
    }
    out.end_object();
}

void write_worn( JsonOut &out, const Character &player )
{
    out.member( "worn" );
    out.start_array();
    for( const item_location &clothing : player.get_visible_worn_items() ) {
        out.start_object();
        write_item_summary( out, *clothing );
        // Only what is out of the ordinary.
        if( const int damage = clothing->damage_level(); damage > 0 ) {
            out.member( "damage", damage );
        }
        if( const side worn_on = clothing->get_side(); worn_on != side::BOTH ) {
            out.member( "side", worn_on == side::LEFT ? "left" : "right" );
        }
        if( clothing->has_itype_variant() ) {
            out.member( "variant", clothing->itype_variant().id );
        }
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

// How bad the sidebar says something is, by the colour it gives it.
std::string urgency_name( const nc_color &color )
{
    if( color == c_green ) {
        return "good";
    }
    if( color == c_yellow ) {
        return "caution";
    }
    if( color == c_light_red ) {
        return "warning";
    }
    return color == c_red ? "danger" : "neutral";
}

void write_need( JsonOut &out, const std::string &name, const std::pair<std::string, nc_color> &need )
{
    out.member( name, need.first );
    out.member( name + "_urgency", urgency_name( need.second ) );
}

// In the engine's own words, as its sidebar shows them; empty if all is well.
void write_needs( JsonOut &out, const Character &player )
{
    write_need( out, "hunger", display::hunger_text_color( player ) );
    write_need( out, "thirst", display::thirst_text_color( player ) );
    write_need( out, "sleepiness", display::sleepiness_text_color( player ) );
    write_need( out, "pain", display::pain_text_color( player ) );
    out.member( "morale", player.get_morale_level() );
}

bool is_wet( const Character &player )
{
    for( const bodypart_id &part : player.get_all_body_parts( get_body_part_flags::only_main ) ) {
        if( player.get_part_wetness( part ) > 0 ) {
            return true;
        }
    }
    return false;
}

// The traits that change how a body is built (Art/phase1-batch/README.md, "Builds").
const std::vector<trait_id> &build_traits()
{
    static const std::vector<trait_id> traits = {
        trait_id( "FAT" ), trait_id( "BOVINE_BULK" ), trait_id( "LARGE_OK" ), trait_id( "HUGE_OK" ),
        trait_id( "STOCKY_TROGLO" ), trait_id( "FLIMSY" ), trait_id( "FLIMSY2" ), trait_id( "FLIMSY3" )
    };
    return traits;
}

// What a person's body looks like: height in cm, body fat as CDDA's BMI, base strength and body traits.
// Body fat is rounded to a tenth, so that it changes seldom: the client redraws the body when it does.
void write_build( JsonOut &out, const Character &person )
{
    out.member( "build" );
    out.start_object();
    out.member( "height", person.height() );
    out.member( "bmi_fat", std::round( person.get_bmi_fat() * 10.0f ) / 10.0f );
    out.member( "strength", person.get_str_base() );
    out.member( "traits" );
    out.start_array();
    for( const trait_id &trait : build_traits() ) {
        if( person.has_trait( trait ) ) {
            out.write( trait.str() );
        }
    }
    out.end_array();
    out.end_object();
}

// The traits that say how a person's skin, hair and eyes look, by CDDA's own ids. What they have no trait for is left out.
void write_looks( JsonOut &out, const Character &person )
{
    static const std::string natural_colour( "natural_hair_color_" );
    std::map<std::string, std::string> looks;
    std::string natural;
    for( const trait_and_var &trait : person.get_mutations_variants() ) {
        const std::set<std::string> &types = trait.trait->types;
        if( types.count( "eye_color" ) ) {
            looks.emplace( "eyes", trait.variant );
        } else if( types.count( "skin_tone" ) ) {
            looks.emplace( "skin", trait.trait.str() );
        } else if( types.count( "facial_hair" ) ) {
            looks.emplace( "facial_hair", trait.trait.str() );
        } else if( types.count( "hair_style" ) ) {
            looks.emplace( "hair", trait.trait.str() );
            if( !trait.variant.empty() ) {
                looks.emplace( "hair_color", trait.variant );
            }
        } else if( trait.trait.str().compare( 0, natural_colour.size(), natural_colour ) == 0 ) {
            natural = trait.trait.str().substr( natural_colour.size() );
        }
    }
    // The style has the colour it is dyed in, and the bald have only their own, for a beard.
    if( !natural.empty() ) {
        looks.emplace( "hair_color", natural );
    }
    out.member( "looks" );
    out.start_object();
    for( const std::pair<const std::string, std::string> &look : looks ) {
        out.member( look.first, look.second );
    }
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
    out.member( "male", player.male );
    write_build( out, player );
    write_looks( out, player );
    out.member( "wet", is_wet( player ) );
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

// Whom a monster is after, and whom it holds by which part of the body. Only those the player sees.
void write_intent( JsonOut &out, const map &here, const avatar &player, monster &critter )
{
    static const efftype_id effect_grabbing( "grabbing" );
    static const flag_id json_flag_GRAB( "GRAB" );
    if( Creature *target = critter.attack_target() ) {
        if( is_creature_shown( here, player, *target ) ) {
            out.member( "after", creature_id( *target ) );
        }
    }
    if( !critter.has_effect( effect_grabbing ) ) {
        return;
    }
    for( const tripoint_bub_ms &beside : here.points_in_radius( critter.pos_bub(), 1 ) ) {
        Creature *held = get_creature_tracker().creature_at( beside );
        if( !held || held == &critter || !is_creature_shown( here, player, *held ) ) {
            continue;
        }
        for( const effect &grab : held->get_effects_with_flag( json_flag_GRAB ) ) {
            // A monster is held as a whole; a person by a part that this one has its hands on.
            if( held->is_monster() ? critter.attack_target() == held : critter.is_grabbing( grab.get_bp().id() ) ) {
                out.member( "holds" );
                out.start_object();
                out.member( "creature", creature_id( *held ) );
                out.member( "body_part", held->is_monster() ? "" : grab.get_bp().id().str() );
                out.end_object();
                return;
            }
        }
    }
}

void write_creature( JsonOut &out, const map &here, const avatar &player, Creature &creature,
                     const std::string &type )
{
    out.start_object();
    out.member( "id", creature_id( creature ) );
    out.member( "type", type );
    if( monster *critter = creature.as_monster() ) {
        write_monster_look( out, *critter->type );
        write_intent( out, here, player, *critter );
    } else if( const Character *person = creature.as_character() ) {
        out.member( "male", person->male );
        write_build( out, *person );
        write_looks( out, *person );
        write_wielded( out, *person );
        write_worn( out, *person );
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
            write_creature( out, here, player, critter, critter.type->id.str() );
        }
    }
    for( npc &person : g->all_npcs() ) {
        if( is_creature_shown( here, player, person ) ) {
            write_creature( out, here, player, person, "npc" );
        }
    }
    out.end_array();
}

std::string message_kind( const game_message_type type )
{
    switch( type ) {
        case m_good:
            return "good";
        case m_bad:
            return "bad";
        case m_mixed:
            return "mixed";
        case m_warning:
            return "warning";
        case m_info:
            return "info";
        default:
            return "neutral";
    }
}

// What a watch shows. Without the engine's seconds, which the client has no room for.
std::string watch_time( const time_point &time )
{
    return string_format( "%02d:%02d", hour_of_day<int>( time ), minute_of_hour<int>( time ) );
}

void write_messages( JsonOut &out, const avatar &player )
{
    out.member( "messages" );
    out.start_array();
    // As with the clock, only a watch tells when something was.
    const bool knows_time = player.has_watch();
    for( const Messages::recent_entry &entry : Messages::recent_entries( messages_sent ) ) {
        out.start_object();
        out.member( "text", remove_color_tags( entry.text ) );
        out.member( "kind", message_kind( entry.type ) );
        if( entry.count > 1 ) {
            out.member( "count", entry.count );
        }
        if( knows_time ) {
            out.member( "time", watch_time( entry.time ) );
        }
        out.end_object();
    }
    out.end_array();
}

void write_clock( JsonOut &out, const avatar &player )
{
    out.member( "turn", to_turn<int>( calendar::turn ) );
    // Exact only with a watch, and unknown indoors without one.
    out.member( "time_of_day", player.has_watch() ? watch_time( calendar::turn )
                : display::time_string( player ) );
    out.member( "season", calendar::name_season( season_of_year( calendar::turn ) ) );
    // Only with a thermometer.
    const std::string temperature = display::get_temp( player );
    out.member( "temperature", temperature == "-" ? std::string() : remove_color_tags( temperature ) );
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
    out.member( "weather", get_weather().weather_id.str() );
    out.member( "weather_name", get_weather().weather_id->name.translated() );
    out.member( "moon_phase", static_cast<int>( get_moon_phase( calendar::turn ) ) );
    out.end_object();
}

} // namespace

std::string world_message( const map &here, avatar &player,
                           const std::vector<visibility_layer> &layers )
{
    std::ostringstream text;
    JsonOut out( text );
    out.start_object();
    out.member( "type", "world" );
    write_clock( out, player );
    out.member( "new_threat", take_new_threat() );
    write_sky( out, here, layers.front() );
    write_player( out, player );
    write_creatures( out, here, player );
    write_tile_objects( out, here, player, layers );
    write_vehicles( out );
    write_interactables( out, here, player, layers );
    write_messages( out, player );
    out.end_object();
    return text.str();
}

} // namespace cdda3d
