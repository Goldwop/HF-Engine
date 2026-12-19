#include "paced_action.h"

#include <algorithm>
#include <array>

#include "avatar.h"
#include "calendar.h"
#include "client_input.h"
#include "creature_tracker.h"
#include "map.h"
#include "options.h"
#include "point.h"
#include "protocol.h"
#include "vehicle.h"

namespace cdda3d
{
namespace
{

using clock = std::chrono::steady_clock;

// Walking can start something long, such as digging with a running tool. That
// is not a step, and must not hold the game for its whole length.
constexpr double longest_action_turns = 10.0;

struct request {
    paced_action_type type;
    point direction;
};
std::optional<request> requested;
clock::time_point busy_until;

// The action that was let through last, until its cost is known.
struct action_in_progress {
    clock::time_point started;
    int turn;
    int moves;
};
std::optional<action_in_progress> current;
clock::time_point timer_started;

// The game time an action took, in turns of this player.
double turns_taken( const action_in_progress &action )
{
    const avatar &player = get_avatar();
    const int speed = std::max( player.get_speed(), 1 );
    const int turns = to_turn<int>( calendar::turn ) - action.turn;
    // Every turn gives the player as many moves as their speed.
    const double spent = static_cast<double>( action.moves - player.get_moves() ) / speed + turns;
    return std::clamp( spent, 0.0, longest_action_turns );
}

} // namespace

const std::string &direction_action( const point &direction )
{
    static const std::array<std::array<std::string, 3>, 3> actions = { {
            { { "LEFTUP", "UP", "RIGHTUP" } },
            { { "LEFT", "pause", "RIGHT" } },
            { { "LEFTDOWN", "DOWN", "RIGHTDOWN" } }
        }
    };
    return actions[direction.y + 1][direction.x + 1];
}

void request_paced_action( const paced_action_type type, const point &direction )
{
    if( type == paced_action_type::drive && requested &&
        requested->type == paced_action_type::handbrake ) {
        return; // a pedal or wheel that is still held must not undo the handbrake
    }
    const point one( std::clamp( direction.x, -1, 1 ), std::clamp( direction.y, -1, 1 ) );
    if( one == point::zero && type != paced_action_type::handbrake ) {
        requested.reset();
    } else {
        requested = { type, one };
    }
}

std::optional<clock::time_point> paced_action_due()
{
    if( !requested ) {
        return std::nullopt;
    }
    return busy_until;
}

const std::string *take_paced_action( const std::string &input_category )
{
    const avatar &player = get_avatar();
    if( input_category != gameplay_category || player.activity ) {
        requested.reset();
        return nullptr;
    }
    if( !requested || unpaused_now() < busy_until ) {
        return nullptr;
    }
    const request action = *requested;
    requested.reset();
    if( action.type == paced_action_type::drive || action.type == paced_action_type::handbrake ) {
        if( !player.controlling_vehicle ) {
            return nullptr;
        }
    } else {
        const bool occupied = get_creature_tracker().creature_at( player.pos_abs() + action.direction );
        if( occupied != ( action.type == paced_action_type::attack ) ) {
            return nullptr;
        }
    }
    // The time until now is charged as thinking, the action comes on top of it.
    current = { timer_started, to_turn<int>( calendar::turn ), player.get_moves() };
    if( action.type == paced_action_type::handbrake ) {
        // CDDA offers it in a menu only, so it is pulled here; the turn then goes by.
        handbrake( get_map() );
    }
    return &direction_action( action.direction );
}

clock::time_point turn_timer_start()
{
    if( current ) {
        const std::chrono::duration<double> length( turns_taken( *current ) *
                get_option<float>( "TURN_DURATION" ) );
        busy_until = current->started + std::chrono::duration_cast<clock::duration>( length );
        current.reset();
    }
    timer_started = std::max( unpaused_now(), busy_until );
    return timer_started;
}

} // namespace cdda3d
