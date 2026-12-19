#include "protocol.h"

#include <sstream>

#include "json.h"
#include "map_scale_constants.h"

namespace cdda3d
{

std::string hello_message()
{
    std::ostringstream text;
    JsonOut out( text );
    out.start_object();
    out.member( "type", "hello" );
    out.member( "protocol", protocol_version );
    out.member( "view_distance", MAX_VIEW_DISTANCE );
    out.end_object();
    return text.str();
}

} // namespace cdda3d
