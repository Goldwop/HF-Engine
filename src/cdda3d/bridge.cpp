#include "bridge.h"

#include <chrono>
#include <optional>
#include <sstream>
#include <utility>
#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "carried_items.h"
#include "client_input.h"
#include "engine_action.h"
#include "interaction.h"
#include "json.h"
#include "link.h"
#include "map.h"
#include "paced_action.h"
#include "protocol.h"
#include "save_and_quit.h"
#include "screen.h"
#include "terrain.h"
#include "tile_info.h"
#include "vehicles.h"
#include "visibility.h"
#include "world.h"

namespace cdda3d
{
namespace
{

bool game_loaded = false;
bool asks_direction = false;
std::vector<visibility_layer> shown; // as last sent to the client

const std::string &category_for_client( const std::string &input_category )
{
    static const std::string direction_category = "DIRECTION";
    return asks_direction ? direction_category : input_category;
}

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
    shown = read_visibility( here, player );
    send_changed_terrain( here, player, shown );
    const long long cost_us = std::chrono::duration_cast<std::chrono::microseconds>
                              ( clock::now() - started ).count();

    // The client shows all of it together when the world message arrives.
    for( const visibility_layer &layer : shown ) {
        send_line( visibility_message( layer, cost_us ) );
    }
    send_changed_vehicles( here, player, shown );
    send_changed_items( player );
    send_line( world_message( here, player, shown ) );
}

} // namespace

void on_input_wait( const std::string &input_category )
{
    if( asks_direction && knows_direction() ) {
        return; // answered at once, so the client never shows the question
    }
    const bool in_gameplay = category_for_client( input_category ) == gameplay_category;
    // The client must know the mode before it receives a screen.
    send_mode_if_changed( in_gameplay );
    if( in_gameplay ) {
        send_world();
    }
    set_screen_streaming( !in_gameplay );
}

direction_prompt::direction_prompt()
{
    asks_direction = true;
}

direction_prompt::~direction_prompt()
{
    asks_direction = false;
}

const std::string *requested_action( const input_context &context, const std::string &input_category )
{
    if( asks_direction && knows_direction() ) {
        return take_direction();
    }
    const std::string &category = category_for_client( input_category );
    if( const std::string *action = save_and_quit_action( context, category ) ) {
        return action;
    }
    // Before the others, so that the last one's direction never answers for them.
    if( const std::string *action = take_interaction( category ) ) {
        return action;
    }
    if( const std::string *action = take_item_action( category ) ) {
        return action;
    }
    if( const std::string *action = take_engine_action( category ) ) {
        return action;
    }
    return take_paced_action( category );
}

void set_in_game( const bool loaded )
{
    game_loaded = loaded;
    forget_sent_terrain();
    forget_sent_vehicles();
    forget_sent_items();
    shown.clear();
}

void send_info( const tripoint_abs_ms &place )
{
    if( game_loaded ) {
        send_line( info_message( get_map(), get_avatar(), shown, place ) );
    }
}

void choose_slot( const int slot, const int revision, const int index )
{
    if( game_loaded ) {
        set_slot( get_avatar(), slot, revision, index );
    }
}

void on_turn_start()
{
    handle_commands_between_turns();
}

} // namespace cdda3d
