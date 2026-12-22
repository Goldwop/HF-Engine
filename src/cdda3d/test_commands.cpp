#include "test_commands.h"

#include <cstdlib>
#include <functional>
#include <map>
#include <string>

#include "achievement.h"
#include "avatar.h"
#include "bodypart.h"
#include "calendar.h"
#include "creature.h"
#include "creature_tracker.h"
#include "field_type.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "item.h"
#include "map.h"
#include "mapdata.h"
#include "trap.h"
#include "type_id.h"
#include "units.h"
#include "vehicle.h"
#include "vpart_position.h"

namespace cdda3d
{

namespace
{

using test_command = std::function<void( map &, const tripoint_bub_ms &, const JsonObject & )>;

const std::map<std::string, test_command> &test_commands()
{
    static const std::map<std::string, test_command> commands = {
        {
            "test_set_terrain", []( map & here, const tripoint_bub_ms & p, const JsonObject & command )
            {
                // Nothing else stays on the tile.
                if( const optional_vpart_position part = here.veh_at( p ) ) {
                    here.destroy_vehicle( &part->vehicle() );
                }
                here.ter_set( p, ter_str_id( command.get_string( "terrain" ) ) );
                here.furn_set( p, furn_str_id::NULL_ID() );
            }
        },
        {
            "test_set_furniture", []( map & here, const tripoint_bub_ms & p, const JsonObject & command )
            {
                here.furn_set( p, furn_str_id( command.get_string( "furniture" ) ) );
            }
        },
        {
            "test_set_trap", []( map & here, const tripoint_bub_ms & p, const JsonObject & command )
            {
                here.trap_set( p, trap_str_id( command.get_string( "trap" ) ) );
            }
        },
        {
            "test_add_field", []( map & here, const tripoint_bub_ms & p, const JsonObject & command )
            {
                here.add_field( p, field_type_str_id( command.get_string( "field" ) ), 1 );
            }
        },
        {
            "test_add_item", []( map & here, const tripoint_bub_ms & p, const JsonObject & command )
            {
                here.add_item( p, item( itype_id( command.get_string( "item" ) ), calendar::turn ) );
            }
        },
        {
            "test_give_item", []( map &, const tripoint_bub_ms &, const JsonObject & command )
            {
                get_avatar().i_add( item( itype_id( command.get_string( "item" ) ), calendar::turn ) );
            }
        },
        {
            "test_add_vehicle", []( map & here, const tripoint_bub_ms & p, const JsonObject & command )
            {
                here.add_vehicle( vproto_id( command.get_string( "vehicle" ) ), p,
                                  units::from_degrees( command.get_float( "facing", 0.0 ) ),
                                  -1, command.get_int( "status", -1 ) );
            }
        },
        {
            "test_push_vehicle", []( map & here, const tripoint_bub_ms & p, const JsonObject & command )
            {
                // Rolls ahead, in hundredths of a mile per hour.
                if( const optional_vpart_position part = here.veh_at( p ) ) {
                    part->vehicle().velocity = command.get_int( "velocity" );
                }
            }
        },
        {
            "test_break_parts", []( map & here, const tripoint_bub_ms & p, const JsonObject & )
            {
                if( const optional_vpart_position part = here.veh_at( p ) ) {
                    vehicle &car = part->vehicle();
                    for( const int index : car.parts_at_relative( part->mount_pos(), true ) ) {
                        car.set_hp( car.part( index ), 0, true );
                    }
                }
            }
        },
        {
            "test_spawn_monster", []( map &, const tripoint_bub_ms & p, const JsonObject & command )
            {
                g->place_critter_at( mtype_id( command.get_string( "monster" ) ), p );
            }
        },
        {
            "test_kill", []( map & here, const tripoint_bub_ms & p, const JsonObject & )
            {
                Creature *victim = get_creature_tracker().creature_at( p );
                if( victim != nullptr && !victim->is_avatar() ) {
                    victim->apply_damage( &get_avatar(), bodypart_id( "torso" ), 100000 );
                    victim->check_dead_state( &here );
                }
            }
        },
        {
            "test_spawn_npc", []( map & here, const tripoint_bub_ms & p, const JsonObject & command )
            {
                here.place_npc( p.xy(), string_id<npc_template>( command.get_string( "npc" ) ) );
                g->load_npcs();
            }
        },
        {
            "test_kill_player", []( map &, const tripoint_bub_ms &, const JsonObject & )
            {
                get_avatar().set_all_parts_hp_cur( 0 );
            }
        },
        {
            "test_give_achievement", []( map &, const tripoint_bub_ms &, const JsonObject & command )
            {
                const achievement_id id( command.get_string( "achievement" ) );
                if( get_achievements().is_completed( id ) == achievement_completion::pending ) {
                    get_achievements().report_achievement( &id.obj(), achievement_completion::completed );
                }
            }
        },
        {
            "test_place_player", []( map &, const tripoint_bub_ms & p, const JsonObject & )
            {
                g->place_player( p );
            }
        },
    };
    return commands;
}

} // namespace

bool handle_test_command( const std::string &type, const JsonObject &command )
{
    static const bool enabled = std::getenv( "CDDA3D_TEST" ) != nullptr;
    const auto found = test_commands().find( type );
    if( !enabled || found == test_commands().end() ) {
        return false;
    }
    map &here = get_map();
    const tripoint_bub_ms p = here.get_bub( tripoint_abs_ms( command.get_int( "x" ),
                              command.get_int( "y" ), command.get_int( "z" ) ) );
    found->second( here, p, command );
    return true;
}

} // namespace cdda3d
