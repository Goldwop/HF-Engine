#include "save_and_quit.h"

#include <algorithm>
#include <vector>

#include "avatar.h"
#include "game.h"
#include "input_context.h"
#include "link.h"
#include "protocol.h"

namespace cdda3d
{
namespace
{

// A menu that does not let itself be closed must not be asked forever.
constexpr int max_menus_closed = 10;

bool requested = false;
bool wakeup = false;
bool save_started = false;
int menus_closed = 0;

// After the character's death there is nothing to save, and the way out is through the
// engine's own last screens.
bool is_game_over()
{
    return get_avatar().is_dead_state() || g->uquit == QUIT_DIED || g->uquit == QUIT_SUICIDE;
}

// Each kind of menu has its own name for closing it. Null if it has none.
const std::string *closing_action( const input_context &context )
{
    static const std::vector<std::string> names = {
        "QUIT", "UILIST.QUIT", "TEXT.QUIT", "WORLDGEN_CONFIRM.QUIT", "ANY_INPUT"
    };
    const auto found = std::find_if( names.begin(), names.end(), [&context]( const std::string & name ) {
        return context.is_registered_action( name );
    } );
    return found != names.end() ? &*found : nullptr;
}

// The client waits for an answer, so it must get one: then it shows the player what is in the way.
void refuse()
{
    forget_save_and_quit();
    send_line( is_game_over() ? R"({"type":"saving","active":false,"ok":false,"dead":true})" :
               R"({"type":"saving","active":false,"ok":false})" );
}

} // namespace

void request_save_and_quit()
{
    requested = true;
    wakeup = true;
    save_started = false;
    menus_closed = 0;
}

void forget_save_and_quit()
{
    requested = false;
    wakeup = false;
}

bool take_save_and_quit_wakeup()
{
    const bool was = wakeup;
    wakeup = false;
    return was;
}

const std::string *save_and_quit_action( const input_context &context,
        const std::string &input_category )
{
    static const std::string save = "save";
    static const std::string yes = "YES";
    static const std::string no = "NO";

    if( !requested ) {
        return nullptr;
    }
    if( is_game_over() ) {
        refuse();
        return nullptr;
    }
    if( input_category == gameplay_category ) {
        // Activities also wait in this category and ignore "save", so stop
        // whatever would keep the game from reaching the normal wait.
        avatar &player = get_avatar();
        if( player.activity ) {
            player.cancel_activity();
        }
        player.abort_automove();
        save_started = true;
        return &save;
    }
    // "Something happened. Stop waiting?" during an activity.
    if( input_category == "CANCEL_ACTIVITY_OR_IGNORE_QUERY" ) {
        return &yes;
    }
    if( input_category == "YESNO" && save_started ) {
        return &yes;
    }
    const std::string *quit = input_category == "YESNO" ? &no : closing_action( context );
    if( quit == nullptr || menus_closed >= max_menus_closed ) {
        refuse();
        return nullptr;
    }
    ++menus_closed;
    return quit;
}

} // namespace cdda3d
