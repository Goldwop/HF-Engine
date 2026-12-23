#include "combat.h"

#include <algorithm>
#include <functional>
#include <sstream>

#include "avatar.h"
#include "bodypart.h"
#include "creature.h"
#include "creature_ids.h"
#include "damage.h"
#include "item.h"
#include "json.h"
#include "link.h"
#include "map.h"
#include "visibility.h"

namespace cdda3d
{
namespace
{

std::string id_if_seen( Creature &creature )
{
    return is_creature_shown( get_map(), get_avatar(), creature ) ? creature_id( creature ) : "";
}

void write_id( JsonOut &out, const std::string &name, const std::string &id )
{
    out.member( name );
    if( id.empty() ) {
        out.write_null();
    } else {
        out.write( id );
    }
}

// The outcome is what can be told of a target that the player sees.
void send_attack( const std::string &attacker, const std::string &target,
                  const tripoint_abs_ms &target_place,
                  const std::function<void( JsonOut & )> &write_outcome )
{
    if( attacker.empty() && target.empty() ) {
        return;
    }
    std::ostringstream text;
    JsonOut out( text );
    out.start_object();
    out.member( "type", "combat" );
    write_id( out, "attacker", attacker );
    write_id( out, "target", target );
    if( !target.empty() ) {
        out.member( "x", target_place.x() );
        out.member( "y", target_place.y() );
        out.member( "z", target_place.z() );
        write_outcome( out );
    }
    out.end_object();
    send_line( text.str() );
}

std::string main_damage_type( const dealt_damage_instance &dealt )
{
    const auto most = std::max_element( dealt.dealt_dams.begin(), dealt.dealt_dams.end(),
    []( const auto & a, const auto & b ) {
        return a.second < b.second;
    } );
    return most == dealt.dealt_dams.end() || most->second <= 0 ? "" : most->first.str();
}

} // namespace

melee_report::melee_report( Creature &attacker, Creature &target, const std::string &kind ) :
    attacker_( id_if_seen( attacker ) ), target_( id_if_seen( target ) ),
    target_place_( target.pos_abs() ), kind_( kind ) {}

void melee_report::miss() const
{
    send_attack( attacker_, target_, target_place_, [&]( JsonOut & out ) {
        out.member( "hit", false );
        out.member( "kind", kind_ );
    } );
}

void melee_report::hit( const dealt_damage_instance &dealt, const bool critical,
                        const std::string &technique ) const
{
    send_attack( attacker_, target_, target_place_, [&]( JsonOut & out ) {
        out.member( "hit", true );
        out.member( "kind", kind_ );
        out.member( "critical", critical );
        out.member( "damage", dealt.total_damage() );
        out.member( "damage_type", main_damage_type( dealt ) );
        out.member( "body_part", dealt.bp_hit.id().str() );
        out.member( "technique", technique );
    } );
}

constexpr const char *corpse_variable = "cdda3d_creature";

void mark_corpse( Creature &dead, item &corpse )
{
    corpse.set_var( corpse_variable, creature_id( dead ) );
}

std::string corpse_of( const item &corpse )
{
    return corpse.get_var( corpse_variable, std::string() );
}

void report_death( Creature &dead, Creature *killer, const bool left_corpse )
{
    if( !is_creature_shown( get_map(), get_avatar(), dead ) ) {
        return;
    }
    std::ostringstream text;
    JsonOut out( text );
    out.start_object();
    out.member( "type", "death" );
    out.member( "creature", creature_id( dead ) );
    out.member( "x", dead.pos_abs().x() );
    out.member( "y", dead.pos_abs().y() );
    out.member( "z", dead.pos_abs().z() );
    write_id( out, "killer", killer ? id_if_seen( *killer ) : "" );
    out.member( "corpse", left_corpse );
    out.end_object();
    send_line( text.str() );
}

void report_run_over( const int vehicle, const std::string &target,
                      const tripoint_abs_ms &target_place, const int damage )
{
    send_attack( "", target, target_place, [&]( JsonOut & out ) {
        out.member( "hit", true );
        out.member( "critical", false );
        out.member( "damage", damage );
        out.member( "damage_type", damage > 0 ? "bash" : "" );
        out.member( "body_part", "torso" );
        out.member( "technique", "" );
        if( vehicle != 0 ) {
            out.member( "vehicle", vehicle );
        }
    } );
}

} // namespace cdda3d
