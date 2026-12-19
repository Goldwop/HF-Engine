#include "engine_action.h"

#include <utility>

#include "avatar.h"
#include "protocol.h"

namespace cdda3d
{
namespace
{

std::string requested;
std::string taken; // the caller keeps a pointer to it
bool wakeup = false;

} // namespace

void request_engine_action( const std::string &action )
{
    requested = action;
    wakeup = true;
}

bool take_engine_action_wakeup()
{
    return std::exchange( wakeup, false );
}

const std::string *take_engine_action( const std::string &input_category )
{
    taken = std::exchange( requested, std::string() );
    if( taken.empty() || input_category != gameplay_category || get_avatar().activity ) {
        return nullptr;
    }
    return &taken;
}

} // namespace cdda3d
