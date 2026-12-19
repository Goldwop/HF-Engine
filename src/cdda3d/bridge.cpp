#include "bridge.h"

#include <chrono>
#include <optional>
#include <utility>

#include "avatar.h"
#include "calendar.h"
#include "client_input.h"
#include "link.h"
#include "map.h"
#include "screen.h"
#include "visibility.h"
#include "world.h"

namespace cdda3d
{
namespace
{

// The input category of the main gameplay screen.
const std::string gameplay_category = "DEFAULTMODE";

void send_mode_if_changed( const bool in_gameplay )
{
    static std::optional<bool> last_sent;
    if( last_sent != in_gameplay ) {
        send_line( in_gameplay ? R"({"type":"mode","gameplay":true})" :
                   R"({"type":"mode","gameplay":false})" );
        last_sent = in_gameplay;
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
    const long long cost_us = std::chrono::duration_cast<std::chrono::microseconds>
                              ( clock::now() - started ).count();

    send_line( world_message( here, player, visibility ) );
    send_line( visibility_message( visibility, cost_us ) );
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

void on_turn_start()
{
    handle_commands_between_turns();
}

} // namespace cdda3d
