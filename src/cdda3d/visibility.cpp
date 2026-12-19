#include "visibility.h"

#include <sstream>

#include "avatar.h"
#include "creature.h"
#include "json.h"
#include "level_cache.h"
#include "lightmap.h"
#include "map.h"
#include "map_memory.h"
#include "map_scale_constants.h"

namespace cdda3d
{
namespace
{

bool is_remembered( const avatar &player, const tripoint_abs_ms &p )
{
    // The curses build memorizes a symbol, the tiles build terrain ids.
    const memorized_tile &memory = player.get_memorized_tile( p );
    return memory.symbol != 0 || !memory.get_ter_id().empty();
}

// Mirrors how map::draw() turns the engine's light level into what is shown.
tile_visibility classify( const map &here, const avatar &player, const tripoint_bub_ms &p,
                          const visibility_variables &variables, const level_cache &cache )
{
    if( !here.inbounds( p ) ) {
        return is_remembered( player, here.get_abs( p ) ) ? tile_visibility::remembered :
               tile_visibility::unseen;
    }
    const lit_level light = cache.visibility_cache[p.x()][p.y()];
    switch( here.get_visibility( light, variables ) ) {
        case visibility_type::CLEAR:
            return light == lit_level::LOW ? tile_visibility::visible_dim : tile_visibility::visible_lit;
        case visibility_type::LIT:
        case visibility_type::BOOMER:
            return tile_visibility::visible_dark;
        case visibility_type::HIDDEN:
        case visibility_type::DARK:
            return is_remembered( player, here.get_abs( p ) ) ? tile_visibility::remembered :
                   tile_visibility::unseen;
        case visibility_type::BOOMER_DARK:
            return tile_visibility::unseen;
    }
    return tile_visibility::unseen;
}

bool is_detailed( const tile_visibility visibility )
{
    return visibility == tile_visibility::visible_dim || visibility == tile_visibility::visible_lit;
}

} // namespace

visibility_layer::visibility_layer( const tripoint_abs_ms &north_west, const int size ) :
    north_west_( north_west ), size_( size ),
    tiles_( static_cast<size_t>( size ) * size, tile_visibility::unseen ) {}

const tripoint_abs_ms &visibility_layer::north_west() const
{
    return north_west_;
}

int visibility_layer::size() const
{
    return size_;
}

tile_visibility visibility_layer::at( const tripoint_abs_ms &p ) const
{
    const int x = p.x() - north_west_.x();
    const int y = p.y() - north_west_.y();
    if( p.z() != north_west_.z() || x < 0 || y < 0 || x >= size_ || y >= size_ ) {
        return tile_visibility::unseen;
    }
    return tiles_[static_cast<size_t>( y ) * size_ + x];
}

void visibility_layer::set( const int x, const int y, const tile_visibility visibility )
{
    tiles_[static_cast<size_t>( y ) * size_ + x] = visibility;
}

bool visibility_layer::shows_detail( const tripoint_abs_ms &p ) const
{
    return is_detailed( at( p ) );
}

const std::vector<tile_visibility> &visibility_layer::tiles() const
{
    return tiles_;
}

visibility_layer read_visibility( map &here, avatar &player )
{
    const tripoint_bub_ms center = player.pos_bub( here );
    here.update_visibility_cache( center.z() );
    const visibility_variables &variables = here.get_visibility_variables_cache();
    const level_cache &cache = here.get_cache_ref( center.z() );

    const tripoint_bub_ms north_west_bub = center + point( -MAX_VIEW_DISTANCE, -MAX_VIEW_DISTANCE );
    const int size = 2 * MAX_VIEW_DISTANCE + 1;
    const tripoint_abs_ms north_west = here.get_abs( north_west_bub );
    // The terrain chunks at the edge reach up to 15 tiles further out.
    constexpr int margin = 16;
    player.prepare_map_memory_region( north_west - point( margin, margin ),
                                      north_west + point( size + margin, size + margin ) );

    visibility_layer layer( north_west, size );
    for( int y = 0; y < size; ++y ) {
        for( int x = 0; x < size; ++x ) {
            const tripoint_bub_ms p = north_west_bub + point( x, y );
            layer.set( x, y, classify( here, player, p, variables, cache ) );
        }
    }
    return layer;
}

bool is_creature_shown( const map &here, const avatar &player, const Creature &creature )
{
    if( creature.is_avatar() ) {
        return true;
    }
    const tripoint_bub_ms p = creature.pos_bub( here );
    return p.z() == player.posz() && player.sees( here, creature ) &&
           is_detailed( classify( here, player, p, here.get_visibility_variables_cache(),
                                  here.get_cache_ref( p.z() ) ) );
}

std::string visibility_message( const visibility_layer &layer, const long long cost_us )
{
    std::ostringstream text;
    JsonOut out( text );
    out.start_object();
    out.member( "type", "visibility" );
    out.member( "x", layer.north_west().x() );
    out.member( "y", layer.north_west().y() );
    out.member( "z", layer.north_west().z() );
    out.member( "size", layer.size() );
    out.member( "cost_us", cost_us );
    // Pairs of [state, count], row by row from the north-west corner.
    out.member( "runs" );
    out.start_array();
    const std::vector<tile_visibility> &tiles = layer.tiles();
    for( size_t start = 0; start < tiles.size(); ) {
        size_t end = start;
        while( end < tiles.size() && tiles[end] == tiles[start] ) {
            ++end;
        }
        out.write( static_cast<int>( tiles[start] ) );
        out.write( static_cast<int>( end - start ) );
        start = end;
    }
    out.end_array();
    out.end_object();
    return text.str();
}

} // namespace cdda3d
