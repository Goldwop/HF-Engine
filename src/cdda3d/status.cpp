#include "status.h"

#include <optional>
#include <random>
#include <sstream>

#include "json.h"
#include "link.h"
#include "output.h"
#include "save_and_quit.h"
#include "text_snippets.h"
#include "translations.h"

namespace cdda3d
{
namespace
{

std::string last_label;
std::string tip; // the same one for as long as a loading screen is up

// One of CDDA's tips of the day. Empty while the engine has not read them yet.
std::string choose_tip()
{
    // Not the engine's random numbers: showing a tip must not change the game.
    static std::random_device chance;
    const std::optional<translation> chosen = SNIPPET.random_from_category( "tip", chance() );
    return chosen ? remove_color_tags( chosen->translated() ) : std::string();
}

void send_loading( const bool active, const std::string &label )
{
    std::ostringstream text;
    JsonOut out( text );
    out.start_object();
    out.member( "type", "loading" );
    out.member( "active", active );
    out.member( "label", label );
    if( !tip.empty() ) {
        out.member( "tip", tip );
    }
    out.end_object();
    send_line( text.str() );
}

} // namespace

void on_loading( const std::string &context, const std::string &step )
{
    const std::string label = remove_color_tags( step.empty() ? context : context + " " + step );
    if( label != last_label ) {
        last_label = label;
        if( tip.empty() ) {
            tip = choose_tip();
        }
        send_loading( true, label );
    }
}

void on_loading_done()
{
    last_label.clear();
    tip.clear();
    send_loading( false, "" );
}

saving_scope::saving_scope()
{
    send_line( R"({"type":"saving","active":true})" );
}

saving_scope::~saving_scope()
{
    send_line( ok_ ? R"({"type":"saving","active":false,"ok":true})" :
               R"({"type":"saving","active":false,"ok":false})" );
    // A failed save shows a popup, which the player has to see and answer.
    forget_save_and_quit();
}

void saving_scope::succeeded()
{
    ok_ = true;
}

} // namespace cdda3d
