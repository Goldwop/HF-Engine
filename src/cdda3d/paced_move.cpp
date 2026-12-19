#include "paced_move.h"

#include <algorithm>
#include <array>

#include "avatar.h"
#include "calendar.h"
#include "client_input.h"
#include "creature_tracker.h"
#include "options.h"
#include "point.h"
#include "protocol.h"

namespace cdda3d
{
namespace
{

using clock = std::chrono::steady_clock;

// Walking can start something long, such as digging with a running tool. That
// is not a step, and must not hold the game for its whole length.
constexpr double longest_step_turns = 10.0;

std::optional<point> requested;
clock::time_point busy_until;

// The step that was let through last, until its cost is known.
struct step_in_progress {
    clock::time_point started;
    int turn;
    int moves;
};
std::optional<step_in_progress> current;
clock::time_point timer_started;

const std::string &action_of( const point &step )
{
    static const std::array<std::array<std::string, 3>, 3> actions = { {
            { { "LEFTUP", "UP", "RIGHTUP" } },
            { { "LEFT", "", "RIGHT" } },
            { { "LEFTDOWN", "DOWN", "RIGHTDOWN" } }
        }
    };
    return actions[step.y + 1][step.x + 1];
}

// The game time a step took, in turns of this player.
double turns_taken( const step_in_progress &step )
{
    const avatar &player = get_avatar();
    const int speed = std::max( player.get_speed(), 1 );
    const int turns = to_turn<int>( calendar::turn ) - step.turn;
    // Every turn gives the player as many moves as their speed.
    const double spent = static_cast<double>( step.moves - player.get_moves() ) / speed + turns;
    return std::clamp( spent, 0.0, longest_step_turns );
}

} // namespace

void request_move( const point &step )
{
    const point one( std::clamp( step.x, -1, 1 ), std::clamp( step.y, -1, 1 ) );
    if( one == point::zero ) {
        requested.reset();
    } else {
        requested = one;
    }
}

std::optional<clock::time_point> move_due()
{
    if( !requested ) {
        return std::nullopt;
    }
    return busy_until;
}

const std::string *take_move( const std::string &input_category )
{
    const avatar &player = get_avatar();
    if( input_category != gameplay_category || player.activity ) {
        requested.reset();
        return nullptr;
    }
    if( !requested || unpaused_now() < busy_until ) {
        return nullptr;
    }
    const point step = *requested;
    requested.reset();
    if( get_creature_tracker().creature_at( player.pos_abs() + step ) ) {
        return nullptr;
    }
    // The time until now is charged as thinking, the step comes on top of it.
    current = { timer_started, to_turn<int>( calendar::turn ), player.get_moves() };
    return &action_of( step );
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
