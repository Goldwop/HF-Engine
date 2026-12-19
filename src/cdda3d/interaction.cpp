#include "interaction.h"

#include <algorithm>
#include <cstdlib>
#include <optional>
#include <utility>

#include "action.h"
#include "avatar.h"
#include "construction.h"
#include "construction_group.h"
#include "creature.h"
#include "creature_tracker.h"
#include "item.h"
#include "json.h"
#include "map.h"
#include "mapdata.h"
#include "monster.h"
#include "mtype.h"
#include "output.h"
#include "paced_action.h"
#include "protocol.h"
#include "string_formatter.h"
#include "trap.h"
#include "veh_type.h"
#include "vehicle.h"
#include "visibility.h"
#include "vpart_position.h"

static const efftype_id effect_pet( "pet" );

namespace cdda3d
{
namespace
{

// "talk" is the engine's examine, aimed at someone.
const std::string talk = "talk";

struct offered_action {
    std::string id;   // the engine's name of the action, or talk
    std::string name; // what it is done to, in the game's language
    int count = 1;    // of items to pick up
};

struct request {
    std::string action;
    tripoint_abs_ms place;
};
std::optional<request> requested;
bool wakeup = false;
std::optional<point> direction; // the answer for the engine's question
std::string taken; // the caller keeps a pointer to it

std::string engine_id( const std::string &action )
{
    return action == talk ? action_ident( ACTION_EXAMINE ) : action;
}

// Those that game::examine() does something with. Not the hostile ones.
bool answers_to_examine( const avatar &player, const Creature &creature )
{
    const monster *const critter = creature.as_monster();
    if( !critter ) {
        return !creature.is_avatar();
    }
    return critter->has_effect( effect_pet ) || critter->has_flag( mon_flag_RIDEABLE_MECH ) ||
           critter->has_flag( mon_flag_PAY_BOT ) || critter->has_flag( mon_flag_CONVERSATION ) ||
           critter->attitude_to( player ) == Creature::Attitude::FRIENDLY;
}

// The name of what there is to examine, or nothing. As can_examine_at(), which
// would also give away creatures and traps the player does not know of.
std::optional<std::string> examinable( map &here, const avatar &player, const tripoint_bub_ms &p )
{
    if( const optional_vpart_position part = here.veh_at( p ) ) {
        return part->vehicle().name;
    }
    if( const partial_con *const unfinished = here.partial_con_at( p ) ) {
        return unfinished->id.obj().group->name();
    }
    if( here.has_flag( ter_furn_flag::TFLAG_CONSOLE, p ) ||
        ( here.has_furn( p ) ? here.furn( p )->can_examine( p ) : here.ter( p )->can_examine( p ) ) ) {
        return here.name( p );
    }
    const trap &trap_here = here.tr_at( p );
    if( !trap_here.is_null() && trap_here.can_see( p, player ) ) {
        return trap_here.name();
    }
    return std::nullopt;
}

// The vehicle part that opening or closing would move, or the door itself.
std::string door_name( map &here, const avatar &player, const tripoint_bub_ms &p, const bool opens )
{
    if( const optional_vpart_position part = here.veh_at( p ) ) {
        const vehicle &car = part->vehicle();
        const bool outside = veh_pointer_or_null( here.veh_at( player.pos_bub( here ) ) ) != &car;
        const int index = part->part_index();
        const int door = opens ? car.next_part_to_open( index, outside ) :
                         car.next_part_to_close( index, outside );
        if( door >= 0 ) {
            return car.part( door ).name( false );
        }
    }
    return here.name( p );
}

void offer_items( std::vector<offered_action> &offers, map &here, const tripoint_bub_ms &p )
{
    if( !can_interact_at( ACTION_PICKUP, here, p ) ) {
        return;
    }
    offered_action pickup{ action_ident( ACTION_PICKUP ), std::string(), 0 };
    const auto add = [&pickup]( const item & thing ) {
        if( pickup.count++ == 0 ) {
            pickup.name = thing.tname();
        }
    };
    if( const std::optional<vpart_reference> cargo = here.veh_at( p ).cargo() ) {
        for( const item &thing : cargo->items() ) {
            add( thing );
        }
    }
    for( const item &thing : here.i_at( p ) ) {
        add( thing );
    }
    offers.push_back( std::move( pickup ) );
}

void offer_own_tile( std::vector<offered_action> &offers, map &here, const avatar &player,
                     const tripoint_bub_ms &p )
{
    const optional_vpart_position part = here.veh_at( p );
    if( part && player.in_vehicle &&
        ( part.part_with_feature( "CONTROLS", true ) || part.part_with_feature( "CONTROL_ANIMAL", true ) ) ) {
        offers.push_back( { action_ident( ACTION_CONTROL_VEHICLE ), part->vehicle().name } );
    }
    for( const action_id act : {
             ACTION_MOVE_UP, ACTION_MOVE_DOWN
         } ) {
        if( can_interact_at( act, here, p ) ) {
            offers.push_back( { action_ident( act ), here.name( p ) } );
        }
    }
}

// What the engine would let the player do there, the most likely thing first.
std::vector<offered_action> offers_at( map &here, const avatar &player, const tripoint_bub_ms &p )
{
    std::vector<offered_action> offers;
    const bool own_tile = p == player.pos_bub( here );
    const Creature *const creature = get_creature_tracker().creature_at( p, true );
    if( creature && !own_tile && player.sees( here, *creature ) && answers_to_examine( player, *creature ) ) {
        offers.push_back( { talk, creature->get_name() } );
        return offers; // in the way of everything else there
    }
    if( own_tile ) {
        offer_own_tile( offers, here, player, p );
    } else if( can_interact_at( ACTION_OPEN, here, p ) ) {
        offers.push_back( { action_ident( ACTION_OPEN ), door_name( here, player, p, true ) } );
    }
    offer_items( offers, here, p );
    if( !own_tile && !creature && can_interact_at( ACTION_CLOSE, here, p ) ) {
        offers.push_back( { action_ident( ACTION_CLOSE ), door_name( here, player, p, false ) } );
    }
    if( const std::optional<std::string> name = examinable( here, player, p ) ) {
        offers.push_back( { action_ident( ACTION_EXAMINE ), *name } );
    }
    if( own_tile && can_interact_at( ACTION_BUTCHER, here, p ) ) {
        offers.push_back( { action_ident( ACTION_BUTCHER ), std::string() } );
    }
    return offers;
}

bool is_beside( const avatar &player, const tripoint_abs_ms &place )
{
    const tripoint_rel_ms offset = place - player.pos_abs();
    return offset.z() == 0 && std::abs( offset.x() ) <= 1 && std::abs( offset.y() ) <= 1;
}

void write_offers( JsonOut &out, const tripoint_abs_ms &place, const std::vector<offered_action> &offers )
{
    out.start_object();
    out.member( "x", place.x() );
    out.member( "y", place.y() );
    out.member( "z", place.z() );
    out.member( "actions" );
    out.start_array();
    for( const offered_action &offer : offers ) {
        out.start_object();
        out.member( "id", offer.id );
        out.member( "name", remove_color_tags( offer.name ) );
        out.member( "count", offer.count );
        out.end_object();
    }
    out.end_array();
    out.end_object();
}

} // namespace

void write_interactables( JsonOut &out, const map &here, const avatar &player,
                          const std::vector<visibility_layer> &layers )
{
    out.member( "interactables" );
    out.start_array();
    for( const tripoint_bub_ms &p : here.points_in_radius( player.pos_bub( here ), 1 ) ) {
        const tripoint_abs_ms place = here.get_abs( p );
        if( !layers.front().shows_detail( place ) ) {
            continue;
        }
        // The engine has no const way to ask.
        const std::vector<offered_action> offers = offers_at( const_cast<map &>( here ), player, p );
        if( !offers.empty() ) {
            write_offers( out, place, offers );
        }
    }
    out.end_array();
}

void request_interaction( const std::string &action, const tripoint_abs_ms &place )
{
    requested = { action, place };
    wakeup = true;
}

bool take_interaction_wakeup()
{
    return std::exchange( wakeup, false );
}

const std::string *take_interaction( const std::string &input_category )
{
    const std::optional<request> wanted = std::exchange( requested, std::nullopt );
    avatar &player = get_avatar();
    if( input_category == gameplay_category ) {
        direction.reset(); // the last action never asked
    }
    if( !wanted || input_category != gameplay_category || player.activity ||
        !is_beside( player, wanted->place ) ) {
        return nullptr;
    }
    map &here = get_map();
    const std::vector<offered_action> offers = offers_at( here, player, here.get_bub( wanted->place ) );
    if( std::none_of( offers.begin(), offers.end(), [&wanted]( const offered_action & offer ) {
    return offer.id == wanted->action;
} ) ) {
        return nullptr;
    }
    direction = ( wanted->place - player.pos_abs() ).raw().xy();
    taken = engine_id( wanted->action );
    return &taken;
}

bool knows_direction()
{
    return direction.has_value();
}

const std::string *take_direction()
{
    const std::optional<point> answer = std::exchange( direction, std::nullopt );
    return answer ? &direction_action( *answer ) : nullptr;
}

} // namespace cdda3d
