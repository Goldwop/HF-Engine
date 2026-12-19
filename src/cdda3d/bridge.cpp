#include "bridge.h"

#include <chrono>
#include <optional>
#include <sstream>
#include <utility>

#include "avatar.h"
#include "calendar.h"
#include "client_input.h"
#include "json.h"
#include "link.h"
#include "map.h"
#include "paced_action.h"
#include "protocol.h"
#include "save_and_quit.h"
#include "screen.h"
#include "terrain.h"
#include "visibility.h"
#include "world.h"

namespace cdda3d
{
namespace
{

bool game_loaded = false;

void send_mode_if_changed( const bool in_gameplay )
{
    static std::optional<std::pair<bool, bool>> last_sent;
    const std::pair<bool, bool> now{ in_gameplay, game_loaded };
    if( last_sent != now ) {
        std::ostringstream text;
        JsonOut out( text );
        out.start_object();
        out.member( "type", "mode" );
        out.member( "gameplay", in_gameplay );
        out.member( "in_game", game_loaded );
        out.end_object();
        send_line( text.str() );
        last_sent = now;
    }
}

// The game waits for input many times per turn (the real-time timer polls
// every 125 ms), so the world is only sent when the player's turn or moves
// changed since the last update.
bool world_changed_since_last_send( const avatar &player )
{
    static std::optional<std::pair<int, int>> last_sent;
    const std::pair<int, int> now{ to_turn<int>( calendar::turn ), player.get_moves() };
    if( last_sent == now ) {
        return false;
    }
    last_sent = now;
    return true;
}

void send_world()
{
    map &here = get_map();
    avatar &player = get_avatar();
    if( !world_changed_since_last_send( player ) ) {
        return;
    }
    using clock = std::chrono::steady_clock;
    const clock::time_point started = clock::now();
    const visibility_layer visibility = read_visibility( here, player );
    send_changed_terrain( here, player, visibility );
    const long long cost_us = std::chrono::duration_cast<std::chrono::microseconds>
                              ( clock::now() - started ).count();

    // The client shows all three together when the world message arrives.
    send_line( visibility_message( visibility, cost_us ) );
    send_line( world_message( here, player, visibility ) );
}

} // namespace

void on_input_wait( const std::string &input_category )
{
    const bool in_gameplay = input_category == gameplay_category;
    // The client must know the mode before it receives a screen.
    send_mode_if_changed( in_gameplay );
    if( in_gameplay ) {
        send_world();
    }
    set_screen_streaming( !in_gameplay );
}

const std::string *requested_action( const std::string &input_category )
{
    if( const std::string *action = save_and_quit_action( input_category ) ) {
        return action;
    }
    return take_paced_action( input_category );
}

void set_in_game( const bool loaded )
{
    game_loaded = loaded;
    forget_sent_terrain();
}

void on_turn_start()
{
    handle_commands_between_turns();
}

} // namespace cdda3d
