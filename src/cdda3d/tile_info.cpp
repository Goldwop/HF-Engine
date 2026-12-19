#include "tile_info.h"

#include <algorithm>
#include <map>
#include <sstream>
#include <utility>

#include "avatar.h"
#include "color.h"
#include "creature.h"
#include "creature_tracker.h"
#include "field.h"
#include "field_type.h"
#include "item.h"
#include "json.h"
#include "map.h"
#include "mapdata.h"
#include "monster.h"
#include "output.h"
#include "string_formatter.h"
#include "tile_objects.h"
#include "translations.h"
#include "trap.h"
#include "vehicle.h"
#include "visibility.h"
#include "vpart_position.h"

static const trait_id trait_ILLITERATE( "ILLITERATE" );

namespace cdda3d
{
namespace
{

using text_lines = std::vector<std::string>;

struct info_entry {
    std::string kind;
    std::string name;
    text_lines lines; // an empty one is a gap
};

const std::string separator = "--"; // the engine's own

std::string plain( const std::string &text )
{
    return remove_color_tags( replace_colors( text ) );
}

text_lines plain_lines( const text_lines::const_iterator begin, const text_lines::const_iterator end )
{
    text_lines lines;
    for( auto line = begin; line != end; ++line ) {
        const std::string text = *line == separator ? std::string() : plain( *line );
        if( !text.empty() || ( !lines.empty() && !lines.back().empty() ) ) {
            lines.push_back( text );
        }
    }
    while( !lines.empty() && lines.back().empty() ) {
        lines.pop_back();
    }
    return lines;
}

info_entry describe( const Creature &creature )
{
    const text_lines all = creature.extended_description();
    info_entry entry{ "creature", plain( creature.get_name() ), {} };
    // Up to the first separators stand the mod it is from, and its name again.
    auto begin = std::find( all.begin(), all.end(), separator );
    if( const monster *const critter = creature.as_monster() ) {
        begin = begin == all.end() ? begin : std::find( begin + 1, all.end(), separator );
        entry.lines.push_back( plain( critter->get_attitude().first ) );
    }
    const text_lines rest = plain_lines( begin, all.end() );
    entry.lines.insert( entry.lines.end(), rest.begin(), rest.end() );
    return entry;
}

// Not what it can be smashed or taken apart into: that would fill the screen.
info_entry describe( const std::string &kind, const std::string &name, const map_data_common_t &type )
{
    const text_lines all = type.map_data_common_t::extended_description();
    return { kind, plain( name ), plain_lines( all.begin() + std::min<size_t>( 1, all.size() ), all.end() ) };
}

info_entry describe( const vpart_position &part )
{
    const vehicle &car = part.vehicle();
    info_entry entry{ "vehicle", plain( car.name ), {} };
    for( const int index : car.parts_at_relative( part.mount_pos(), true ) ) {
        entry.lines.push_back( plain( car.part( index ).name( false ) ) );
    }
    return entry;
}

void describe_items( std::vector<info_entry> &entries, map &here, const avatar &player,
                     const tripoint_bub_ms &p )
{
    if( !here.sees_some_items( p, player ) ) {
        return;
    }
    info_entry entry{ "items", _( "Items" ), {} };
    if( !shows_items( here, player, p ) || !here.could_see_items( p, player ) ) {
        entry.lines.emplace_back( _( "You cannot see what is inside of it." ) );
    } else {
        std::map<std::string, int> counts;
        for( const item &thing : here.i_at( p ) ) {
            ++counts[plain( thing.tname() )];
        }
        for( const auto &[name, count] : counts ) {
            entry.lines.push_back( count > 1 ? string_format( "%s [%d]", name, count ) : name );
        }
    }
    entries.push_back( std::move( entry ) );
}

void describe_writing( std::vector<info_entry> &entries, map &here, const avatar &player,
                       const tripoint_bub_ms &p )
{
    const bool can_read = !player.has_trait( trait_ILLITERATE );
    for( const auto &[title, text] : {
             std::pair( _( "Sign" ), here.get_signage( p ) ),
             std::pair( _( "Inscription" ), here.graffiti_at( p ) )
         } ) {
        if( !text.empty() ) {
            entries.push_back( { "writing", title, { can_read ? plain( text ) : "???" } } );
        }
    }
}

std::vector<info_entry> entries_at( map &here, const avatar &player, const tripoint_bub_ms &p )
{
    std::vector<info_entry> entries;
    const Creature *const creature = get_creature_tracker().creature_at( p, true );
    if( creature && ( creature->is_avatar() || player.sees( here, *creature ) ) ) {
        entries.push_back( describe( *creature ) );
    }
    if( const optional_vpart_position part = here.veh_at( p ) ) {
        entries.push_back( describe( *part ) );
    }
    const trap &trap_here = here.tr_at( p );
    if( !trap_here.is_null() && trap_here.can_see( p, player ) ) {
        entries.push_back( { "trap", plain( trap_here.name() ), {} } );
    }
    for( const auto &[type, field] : here.field_at( p ) ) {
        if( is_seen_field( type ) ) {
            entries.push_back( { "field", plain( field.name() ), {} } );
        }
    }
    describe_items( entries, here, player, p );
    describe_writing( entries, here, player, p );
    if( here.has_furn( p ) ) {
        entries.push_back( describe( "furniture", here.furnname( p ), here.furn( p ).obj() ) );
    }
    if( !is_open_air( here, p ) ) {
        entries.push_back( describe( "terrain", here.tername( p ), here.ter( p ).obj() ) );
    }
    return entries;
}

} // namespace

std::string info_message( map &here, const avatar &player,
                          const std::vector<visibility_layer> &layers, const tripoint_abs_ms &place )
{
    const tripoint_bub_ms p = here.get_bub( place );
    const bool seen = here.inbounds( p ) && std::any_of( layers.begin(), layers.end(),
    [&place]( const visibility_layer & layer ) {
        return layer.shows_detail( place );
    } );
    std::ostringstream text;
    JsonOut out( text );
    out.start_object();
    out.member( "type", "info" );
    out.member( "x", place.x() );
    out.member( "y", place.y() );
    out.member( "z", place.z() );
    out.member( "entries" );
    out.start_array();
    for( const info_entry &entry : seen ? entries_at( here, player, p ) : std::vector<info_entry>() ) {
        out.start_object();
        out.member( "kind", entry.kind );
        out.member( "name", entry.name );
        out.member( "lines", entry.lines );
        out.end_object();
    }
    out.end_array();
    out.end_object();
    return text.str();
}

} // namespace cdda3d
