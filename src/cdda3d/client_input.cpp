#include "client_input.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <deque>
#include <optional>
#include <sstream>
#include <string>

#include "calendar.h"
#include "bridge.h"
#include "carried_items.h"
#include "catalog.h"
#include "debug.h"
#include "engine_action.h"
#include "interaction.h"
#include "json.h"
#include "json_loader.h"
#include "link.h"
#include "paced_action.h"
#include "point.h"
#include "save_and_quit.h"
#include "test_commands.h"

namespace cdda3d
{
namespace
{

using clock = std::chrono::steady_clock;

std::deque<int> keys;
bool paused = false;
clock::time_point pause_started;
clock::duration total_paused{};

void send_pause_state()
{
    std::ostringstream text;
    JsonOut out( text );
    out.start_object();
    out.member( "type", paused ? "paused" : "resumed" );
    out.member( "turn", to_turn<int>( calendar::turn ) );
    out.end_object();
    send_line( text.str() );
}

void set_paused( const bool pause )
{
    if( pause == paused ) {
        return;
    }
    paused = pause;
    if( paused ) {
        pause_started = clock::now();
    } else {
        total_paused += clock::now() - pause_started;
    }
    send_pause_state();
}

point read_direction( const JsonObject &command )
{
    return point( command.get_int( "dx" ), command.get_int( "dy" ) );
}

tripoint_abs_ms read_place( const JsonObject &command )
{
    return tripoint_abs_ms( command.get_int( "x" ), command.get_int( "y" ), command.get_int( "z" ) );
}

void handle_command( const std::string &line )
{
    try {
        const JsonValue command = json_loader::from_string( line );
        const JsonObject object = command.get_object();
        object.allow_omitted_members();
        const std::string type = object.get_string( "type" );
        if( type == "pause" ) {
            set_paused( true );
        } else if( type == "resume" ) {
            set_paused( false );
        } else if( type == "save_and_quit" ) {
            request_save_and_quit();
        } else if( type == "move" ) {
            request_paced_action( paced_action_type::move, read_direction( object ) );
        } else if( type == "attack" ) {
            request_paced_action( paced_action_type::attack, read_direction( object ) );
        } else if( type == "drive" ) {
            request_paced_action( paced_action_type::drive, read_direction( object ) );
        } else if( type == "handbrake" ) {
            request_paced_action( paced_action_type::handbrake, point::zero );
        } else if( type == "action" ) {
            request_engine_action( object.get_string( "id" ) );
        } else if( type == "interact" ) {
            request_interaction( object.get_string( "action" ), read_place( object ) );
        } else if( type == "use_item" ) {
            request_item_action( object.get_int( "revision" ), object.get_int( "item" ), object.get_string( "action" ) );
        } else if( type == "use_slot" ) {
            request_slot( object.get_int( "slot" ) );
        } else if( type == "set_slot" ) {
            choose_slot( object.get_int( "slot" ), object.get_int( "revision", 0 ), object.get_int( "item", -1 ) );
        } else if( type == "look" ) {
            send_info( read_place( object ) );
        } else if( type == "export_catalog" ) {
            send_catalog();
        } else if( !handle_test_command( type, object ) ) {
            DebugLog( D_WARNING, D_MAIN ) << "cdda3d: unknown command " << type;
        }
    } catch( const JsonError &error ) {
        DebugLog( D_WARNING, D_MAIN ) << "cdda3d: unreadable command: " << error.what();
    }
}

void handle_line( const std::string &line )
{
    if( !line.empty() && ( std::isdigit( static_cast<unsigned char>( line[0] ) ) ||
                           line[0] == '-' ) ) {
        keys.push_back( std::atoi( line.c_str() ) );
    } else if( !line.empty() ) {
        handle_command( line );
    }
}

// Waits for one line and handles it. Returns false if none arrived in time.
bool handle_next_line( const int timeout_ms )
{
    const std::optional<std::string> line = receive_line( timeout_ms );
    if( !line ) {
        return false;
    }
    handle_line( *line );
    return true;
}

int remaining_ms( const clock::time_point deadline )
{
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>
                      ( deadline - unpaused_now() ).count();
    return left > 0 ? static_cast<int>( left ) : 0;
}

} // namespace

int next_key( const int timeout_ms )
{
    const bool waits_forever = timeout_ms < 0;
    const clock::time_point deadline = unpaused_now() + std::chrono::milliseconds( timeout_ms );
    while( paused || keys.empty() ) {
        if( !paused && ( take_save_and_quit_wakeup() || take_engine_action_wakeup() ||
                        take_interaction_wakeup() || take_item_wakeup() ) ) {
            return -1;
        }
        int wait_ms = paused || waits_forever ? -1 : remaining_ms( deadline );
        if( const std::optional<clock::time_point> due = paced_action_due(); due && !paused ) {
            if( unpaused_now() >= *due ) {
                return -1;
            }
            const int until_due = remaining_ms( *due ) + 1;
            wait_ms = wait_ms < 0 ? until_due : std::min( wait_ms, until_due );
        }
        if( !handle_next_line( wait_ms ) && !paused && !waits_forever &&
            remaining_ms( deadline ) == 0 ) {
            return -1;
        }
    }
    const int key = keys.front();
    keys.pop_front();
    return key;
}

void handle_commands_between_turns()
{
    while( handle_next_line( paused ? -1 : 0 ) || paused ) {
    }
}

clock::time_point unpaused_now()
{
    const clock::time_point now = clock::now();
    const clock::duration paused_now = paused ? now - pause_started : clock::duration{};
    return now - total_paused - paused_now;
}

} // namespace cdda3d
