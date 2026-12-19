#include "threat.h"

#include <utility>

namespace cdda3d
{
namespace
{

bool noticed = false;

} // namespace

void on_new_threat()
{
    noticed = true;
}

bool take_new_threat()
{
    return std::exchange( noticed, false );
}

} // namespace cdda3d
