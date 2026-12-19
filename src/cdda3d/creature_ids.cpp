#include "creature_ids.h"

#include "character.h"
#include "creature.h"
#include "global_vars.h"
#include "math_parser_diag_value.h"
#include "npc.h"

namespace cdda3d
{
namespace
{

const std::string monster_id_key = "cdda3d_id";
// The last monster number handed out, kept in the game's global variables so
// that numbers stay unique after a save and load.
const std::string last_monster_id_key = "cdda3d_last_monster_id";

double next_monster_number()
{
    global_variables &globals = get_globals();
    const diag_value *last = globals.maybe_get_global_value( last_monster_id_key );
    const double next = ( last != nullptr ? last->dbl() : 0.0 ) + 1.0;
    globals.set_global_value( last_monster_id_key, next );
    return next;
}

std::string monster_id( Creature &monster )
{
    const diag_value *stored = monster.maybe_get_value( monster_id_key );
    const double number = stored != nullptr ? stored->dbl() : next_monster_number();
    if( stored == nullptr ) {
        monster.set_value( monster_id_key, number );
    }
    return "monster:" + std::to_string( static_cast<long long>( number ) );
}

} // namespace

std::string creature_id( Creature &critter )
{
    if( critter.is_avatar() ) {
        return "player";
    }
    if( const npc *person = critter.as_npc() ) {
        return "npc:" + std::to_string( person->getID().get_value() );
    }
    return monster_id( critter );
}

} // namespace cdda3d
