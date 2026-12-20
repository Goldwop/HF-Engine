#include "achievement_popup.h"

#include <sstream>
#include <string>

#include "achievement.h"
#include "game.h"
#include "json.h"
#include "link.h"
#include "output.h"
#include "string_formatter.h"

namespace cdda3d
{

void show_achievement( const achievement &completed )
{
    std::ostringstream text;
    JsonOut out( text );
    out.start_object();
    out.member( "type", "achievement" );
    out.member( "id", completed.id.str() );
    out.member( "name", completed.name().translated() );
    out.member( "lines" );
    out.start_array();
    // What CDDA's own popup says: the name, then a line for each thing about it.
    std::istringstream lines( remove_color_tags( get_achievements().ui_text_for( &completed ) ) );
    std::string line;
    std::getline( lines, line );
    while( std::getline( lines, line ) ) {
        const size_t start = line.find_first_not_of( ' ' );
        if( start != std::string::npos ) {
            out.write( line.substr( start ) );
        }
    }
    out.end_array();
    out.end_object();
    send_line( text.str() );
}

} // namespace cdda3d
