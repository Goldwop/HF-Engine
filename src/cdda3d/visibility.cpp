#include "visibility.h"

#include <algorithm>
#include <optional>
#include <sstream>

#include "avatar.h"
#include "creature.h"
#include "game.h"
#include "game_constants.h"
#include "json.h"
#include "level_cache.h"
#include "lightmap.h"
#include "map.h"
#include "map_memory.h"
#include "map_scale_constants.h"
#include "mapdata.h"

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

// Whether something is over the tile. The levels above are then not drawn, so
// that the roof does not hide the room.
bool is_under_roof( const map &here, const tripoint_bub_ms &p )
{
    return here.has_flag( ter_furn_flag::TFLAG_INDOORS, p ) ||
           ( p.z() < OVERMAP_HEIGHT && here.has_floor( p + tripoint::above ) );
}

// Whether a tile of another level can be drawn at all: below the player only
// through open air all the way down, above only with nothing over the player.
bool is_drawn_level( const map &here, const tripoint_bub_ms &player, const tripoint_bub_ms &p )
{
    if( p.z() > player.z() ) {
        return !is_under_roof( here, player );
    }
    if( player.z() - p.z() > fov_3d_z_range ) {
        return false;
    }
    for( int z = p.z() + 1; z <= player.z(); ++z ) {
        if( !is_open_air( here, tripoint_bub_ms( p.xy(), z ) ) ) {
            return false;
        }
    }
    return true;
}

// The square of tiles that every layer covers, on one level.
struct view_square {
    tripoint_bub_ms north_west;
    int size;

    tripoint_bub_ms tile( const int x, const int y, const int z ) const {
        return tripoint_bub_ms( north_west.x() + x, north_west.y() + y, z );
    }
};

// The highest level with anything but air on it, looking up from the player.
int highest_level( const map &here, const view_square &view, const int from )
{
    int z = from;
    while( z < OVERMAP_HEIGHT ) {
        bool anything = false;
        for( int y = 0; y < view.size && !anything; ++y ) {
            for( int x = 0; x < view.size && !anything; ++x ) {
                const tripoint_bub_ms p = view.tile( x, y, z + 1 );
                anything = here.inbounds( p ) && !is_open_air( here, p );
            }
        }
        if( !anything ) {
            break;
        }
        ++z;
    }
    return z;
}

// The engine only memorizes what its own screen draws, which is not the levels
// above. Air is written only over something remembered there.
void memorize_seen( const map &here, avatar &player, const tripoint_bub_ms &p )
{
    const tripoint_abs_ms abs = here.get_abs( p );
    const memorized_tile &memory = player.get_memorized_tile( abs );
    if( is_open_air( here, p ) && memory.get_ter_id().empty() ) {
        return;
    }
    const std::string terrain = here.ter( p ).id().str();
    const furn_id furniture = here.furn( p );
    const std::string decoration = furniture ? furniture.id().str() : std::string();
    if( memory.get_ter_id() != terrain || memory.get_dec_id() != decoration ) {
        player.memorize_terrain( abs, terrain, 0, 0 );
        player.memorize_decoration( abs, decoration, 0, 0 );
    }
}

// The engine's sight never shows a tile with a floor from below, though its
// sides are in plain view. A tile above is seen through a side that faces the
// player with open air in front of it, when that air is seen.
std::optional<tile_visibility> seen_from_side( const map &here, const avatar &player,
        const tripoint_bub_ms &p, const visibility_variables &variables, const level_cache &cache )
{
    const tripoint_bub_ms viewer = player.pos_bub( here );
    const int east = ( viewer.x() > p.x() ) - ( viewer.x() < p.x() );
    const int south = ( viewer.y() > p.y() ) - ( viewer.y() < p.y() );
    std::optional<tile_visibility> best;
    for( const point &side : {
             point( east, 0 ), point( 0, south )
         } ) {
        const tripoint_bub_ms air = p + side;
        if( side == point::zero || !here.inbounds( air ) || !is_open_air( here, air ) ) {
            continue;
        }
        const tile_visibility state = classify( here, player, air, variables, cache );
        // The states a side can take are ordered by how much they show.
        if( is_detailed( state ) && ( !best || state > *best ) ) {
            best = state;
        }
    }
    return best;
}

// The layer of a level other than the player's, or nothing if there is nothing
// on it to draw. Only the tiles marked in `open` can show.
std::optional<visibility_layer> read_other_level( map &here, avatar &player, const view_square &view,
        const int z, const std::vector<bool> &open )
{
    const visibility_variables &variables = here.get_visibility_variables_cache();
    const level_cache &cache = here.get_cache_ref( z );
    visibility_layer layer( here.get_abs( view.tile( 0, 0, z ) ), view.size );
    bool anything = false;
    for( int y = 0; y < view.size; ++y ) {
        for( int x = 0; x < view.size; ++x ) {
            const tripoint_bub_ms p = view.tile( x, y, z );
            if( !open[static_cast<size_t>( y ) * view.size + x] || !here.inbounds( p ) ) {
                continue;
            }
            tile_visibility state = classify( here, player, p, variables, cache );
            if( z > player.posz() && !is_detailed( state ) && !is_open_air( here, p ) ) {
                state = seen_from_side( here, player, p, variables, cache ).value_or( state );
            }
            if( state == tile_visibility::unseen ) {
                continue;
            }
            const tripoint_abs_ms abs = here.get_abs( p );
            if( is_detailed( state ) ) {
                memorize_seen( here, player, p );
                anything |= !is_open_air( here, p );
            } else if( state == tile_visibility::visible_dark ) {
                // No glow hangs in empty air.
                if( is_open_air( here, p ) ) {
                    state = tile_visibility::unseen;
                }
                anything |= state != tile_visibility::unseen;
            } else {
                const ter_str_id known( player.get_memorized_tile( abs ).get_ter_id() );
                anything |= known.is_valid() && !known->has_flag( ter_furn_flag::TFLAG_NO_FLOOR );
            }
            layer.set( x, y, state );
        }
    }
    if( !anything ) {
        return std::nullopt;
    }
    return layer;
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

std::vector<visibility_layer> read_visibility( map &here, avatar &player )
{
    const tripoint_bub_ms center = player.pos_bub( here );
    const view_square view{ center + point( -MAX_VIEW_DISTANCE, -MAX_VIEW_DISTANCE ),
                            2 * MAX_VIEW_DISTANCE + 1 };
    const int top = is_under_roof( here, center ) ? center.z() :
                    highest_level( here, view, center.z() );
    // Fills the levels below as well.
    here.update_visibility_cache( center.z() );
    for( int z = center.z() + 1; z <= top; ++z ) {
        here.update_visibility_above( z );
    }

    const tripoint_abs_ms north_west = here.get_abs( view.north_west );
    // The terrain chunks at the edge reach up to 15 tiles further out. The
    // memory region covers the levels above and below too.
    constexpr int margin = 16;
    player.prepare_map_memory_region( north_west - point( margin, margin ),
                                      north_west + point( view.size + margin, view.size + margin ) );

    const visibility_variables &variables = here.get_visibility_variables_cache();
    const level_cache &cache = here.get_cache_ref( center.z() );
    std::vector<visibility_layer> layers( 1, visibility_layer( north_west, view.size ) );
    for( int y = 0; y < view.size; ++y ) {
        for( int x = 0; x < view.size; ++x ) {
            layers.front().set( x, y, classify( here, player, view.tile( x, y, center.z() ),
                                                variables, cache ) );
        }
    }

    std::vector<bool> open( static_cast<size_t>( view.size ) * view.size, true );
    for( int z = center.z() + 1; z <= top; ++z ) {
        if( std::optional<visibility_layer> layer = read_other_level( here, player, view, z, open ) ) {
            layers.push_back( std::move( *layer ) );
        }
    }
    const int bottom = std::max( center.z() - fov_3d_z_range, -OVERMAP_DEPTH );
    for( int z = center.z() - 1; z >= bottom; --z ) {
        bool any_open = false;
        for( int y = 0; y < view.size; ++y ) {
            for( int x = 0; x < view.size; ++x ) {
                const size_t tile = static_cast<size_t>( y ) * view.size + x;
                const tripoint_bub_ms above = view.tile( x, y, z + 1 );
                open[tile] = open[tile] && here.inbounds( above ) && is_open_air( here, above );
                any_open = any_open || open[tile];
            }
        }
        if( !any_open ) {
            break;
        }
        if( std::optional<visibility_layer> layer = read_other_level( here, player, view, z, open ) ) {
            layers.push_back( std::move( *layer ) );
        }
    }
    return layers;
}

bool is_open_air( const map &here, const tripoint_bub_ms &p )
{
    return here.ter( p ).obj().has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) && !here.furn( p );
}

bool is_creature_shown( const map &here, const avatar &player, const Creature &creature )
{
    if( creature.is_avatar() ) {
        return true;
    }
    const tripoint_bub_ms p = creature.pos_bub( here );
    return here.inbounds( p ) && is_drawn_level( here, player.pos_bub( here ), p ) &&
           player.sees( here, creature ) &&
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

void map::update_visibility_above( const int zlev )
{
    visibility_variables variables = visibility_variables_cache;
    variables.g_light_level = static_cast<int>( g->light_level( zlev ) );
    auto &visibility_cache = get_cache( zlev ).visibility_cache;
    for( int x = 0; x < MAPSIZE_X; ++x ) {
        for( int y = 0; y < MAPSIZE_Y; ++y ) {
            visibility_cache[x][y] = apparent_light_at( tripoint_bub_ms( x, y, zlev ), variables );
        }
    }
}
