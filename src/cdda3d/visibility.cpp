#include "visibility.h"

#include <algorithm>
#include <array>
#include <optional>
#include <sstream>
#include <unordered_map>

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
#include "submap.h"
#include "vehicle_memory.h"

namespace cdda3d
{
namespace
{

// is_open_air() for a whole read: each level is worked out once, when asked for.
class open_air
{
    public:
        explicit open_air( const map &here ) : here( here ) {}

        // Only for tiles inside the map.
        bool at( const tripoint_bub_ms &p ) {
            std::vector<bool> &level = levels[p.z() + OVERMAP_DEPTH];
            if( level.empty() ) {
                level = here.open_air_tiles( p.z() );
            }
            return level[static_cast<size_t>( p.x() ) * MAPSIZE_Y + p.y()];
        }

    private:
        const map &here;
        std::array<std::vector<bool>, OVERMAP_LAYERS> levels;
};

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
int highest_level( const map &here, open_air &air, const view_square &view, const int from )
{
    int z = from;
    while( z < OVERMAP_HEIGHT ) {
        bool anything = false;
        for( int y = 0; y < view.size && !anything; ++y ) {
            for( int x = 0; x < view.size && !anything; ++x ) {
                const tripoint_bub_ms p = view.tile( x, y, z + 1 );
                anything = here.inbounds( p ) && !air.at( p );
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
void memorize_seen( const map &here, open_air &air, avatar &player, const tripoint_bub_ms &p )
{
    const tripoint_abs_ms abs = here.get_abs( p );
    const memorized_tile &memory = player.get_memorized_tile( abs );
    if( air.at( p ) && memory.get_ter_id().empty() ) {
        return;
    }
    const std::string &terrain = here.ter( p ).id().str();
    const std::string decoration = decoration_at( here, p );
    if( memory.get_ter_id() != terrain || memory.get_dec_id() != decoration ) {
        player.memorize_terrain( abs, terrain, 0, 0 );
        player.memorize_decoration( abs, decoration, 0, 0 );
    }
}

// The engine's sight never shows a tile with a floor from below, though its
// sides are in plain view. A tile above is seen through a side that faces the
// player with open air in front of it, when that air is seen.
std::optional<tile_visibility> seen_from_side( const map &here, open_air &air, const avatar &player,
        const tripoint_bub_ms &p, const visibility_variables &variables, const level_cache &cache )
{
    const tripoint_bub_ms viewer = player.pos_bub( here );
    const int east = ( viewer.x() > p.x() ) - ( viewer.x() < p.x() );
    const int south = ( viewer.y() > p.y() ) - ( viewer.y() < p.y() );
    std::optional<tile_visibility> best;
    for( const point &side : {
             point( east, 0 ), point( 0, south )
         } ) {
        const tripoint_bub_ms beside = p + side;
        if( side == point::zero || !here.inbounds( beside ) || !air.at( beside ) ) {
            continue;
        }
        const tile_visibility state = classify( here, player, beside, variables, cache );
        // The states a side can take are ordered by how much they show.
        if( is_detailed( state ) && ( !best || state > *best ) ) {
            best = state;
        }
    }
    return best;
}

// Terrain ids of the outlines drawn so far.
std::unordered_map<tripoint_abs_ms, std::string> outlines;

bool is_building_part( const ter_t &type )
{
    // An open door has no flag, but can be closed.
    return type.has_flag( ter_furn_flag::TFLAG_WALL ) || type.has_flag( ter_furn_flag::TFLAG_WINDOW ) ||
           type.has_flag( ter_furn_flag::TFLAG_DOOR ) || !type.close.is_null();
}

// Finds the outsides of buildings: on the player's level the walls, windows and
// doors between indoors and outdoors, above it whatever has air beside or over it.
class building_outline
{
    public:
        building_outline( const map &here, open_air &air, const view_square &view, const int ground ) :
            here( here ), air( air ), view( view ), ground( ground ) {}

        // Marks the unseen outside of every building of which some outside is
        // known. `levels` start at the player's and go up.
        void mark( std::vector<visibility_layer> &levels ) {
            const size_t level_tiles = static_cast<size_t>( view.size ) * view.size;
            reached.assign( levels.size() * level_tiles, false );
            tried = reached;
            for( size_t level = 0; level < levels.size(); ++level ) {
                for( size_t tile = 0; tile < level_tiles; ++tile ) {
                    if( is_known( levels[level].tiles()[tile] ) ) {
                        const tripoint place( tile % view.size, tile / view.size, level );
                        if( is_outside( place ) && ( level > 0 || is_known_outdoors_beside( levels[0], place ) ) ) {
                            reach( place );
                        }
                    }
                }
            }
            while( !open.empty() ) {
                const tripoint from = open.back();
                open.pop_back();
                visibility_layer &layer = levels[from.z];
                if( layer.tiles()[static_cast<size_t>( from.y ) * view.size + from.x] == tile_visibility::unseen ) {
                    layer.set( from.x, from.y, tile_visibility::outline );
                    remember( from );
                }
                for( int dy = -1; dy <= 1; ++dy ) {
                    for( int dx = -1; dx <= 1; ++dx ) {
                        try_reach( from + tripoint( dx, dy, 0 ), levels.size() );
                    }
                }
                try_reach( from + tripoint::above, levels.size() );
                try_reach( from + tripoint::below, levels.size() );
            }
        }

    private:
        static bool is_known( const tile_visibility visibility ) {
            return visibility == tile_visibility::remembered || is_detailed( visibility );
        }

        tripoint_bub_ms tile_at( const tripoint &place ) const {
            return view.tile( place.x, place.y, ground + place.z );
        }

        bool is_in_view( const tripoint &place ) const {
            return place.x >= 0 && place.y >= 0 && place.x < view.size && place.y < view.size;
        }

        bool is_outdoors( const tripoint_bub_ms &p ) const {
            const ter_t &type = here.ter( p ).obj();
            return !type.has_flag( ter_furn_flag::TFLAG_INDOORS ) && !is_building_part( type );
        }

        bool is_outside( const tripoint &place ) const {
            const tripoint_bub_ms p = tile_at( place );
            if( !here.inbounds( p ) ) {
                return false;
            }
            const ter_t &type = here.ter( p ).obj();
            if( place.z == 0 && !is_building_part( type ) ) {
                return false;
            }
            // Treetops are no buildings.
            if( place.z > 0 && ( air.at( p ) || type.has_flag( ter_furn_flag::TFLAG_SINGLE_SUPPORT ) ) ) {
                return false;
            }
            if( place.z > 0 && ( p.z() == OVERMAP_HEIGHT || air.at( p + tripoint::above ) ) ) {
                return true;
            }
            bool indoors = false;
            bool outdoors = false;
            for( const tripoint_bub_ms &beside : here.points_in_radius( p, 1 ) ) {
                if( place.z > 0 ) {
                    outdoors |= air.at( beside );
                } else {
                    indoors |= here.has_flag_ter( ter_furn_flag::TFLAG_INDOORS, beside );
                    outdoors |= is_outdoors( beside );
                }
            }
            return outdoors && ( indoors || place.z > 0 );
        }

        // From inside, a wall does not tell what the building looks like outside.
        bool is_known_outdoors_beside( const visibility_layer &layer, const tripoint &place ) const {
            for( int dy = -1; dy <= 1; ++dy ) {
                for( int dx = -1; dx <= 1; ++dx ) {
                    const tripoint beside = place + tripoint( dx, dy, 0 );
                    if( is_in_view( beside ) && here.inbounds( tile_at( beside ) ) &&
                        is_known( layer.tiles()[static_cast<size_t>( beside.y ) * view.size + beside.x] ) &&
                        is_outdoors( tile_at( beside ) ) ) {
                        return true;
                    }
                }
            }
            return false;
        }

        size_t index( const tripoint &place ) const {
            return ( static_cast<size_t>( place.z ) * view.size + place.y ) * view.size + place.x;
        }

        void reach( const tripoint &place ) {
            reached[index( place )] = true;
            open.push_back( place );
        }

        void try_reach( const tripoint &place, const size_t levels ) {
            if( !is_in_view( place ) || place.z < 0 || place.z >= static_cast<int>( levels ) ||
                reached[index( place )] || tried[index( place )] ) {
                return;
            }
            // Up to ten neighbours ask, and the answer stays the same.
            tried[index( place )] = true;
            if( ( outlines.count( here.get_abs( tile_at( place ) ) ) > 0 || is_outside( place ) ) ) {
                reach( place );
            }
        }

        // A door out of sight is taken to be closed.
        void remember( const tripoint &place ) const {
            const tripoint_bub_ms p = tile_at( place );
            const ter_t &type = here.ter( p ).obj();
            outlines.try_emplace( here.get_abs( p ), ( type.close.is_null() ? type.id : type.close ).str() );
        }

        const map &here;
        open_air &air;
        const view_square &view;
        const int ground;
        std::vector<bool> reached;
        std::vector<bool> tried;
        std::vector<tripoint> open;
};

// Adds the outlines to the layers of the player's level and those above it.
void add_outlines( const map &here, open_air &air, const view_square &view, const int ground, const int top,
                   std::vector<visibility_layer> &layers )
{
    std::vector<visibility_layer> levels;
    for( int z = ground; z <= top; ++z ) {
        const auto layer = std::find_if( layers.begin(), layers.end(), [&]( const visibility_layer & each ) {
            return each.north_west().z() == z;
        } );
        levels.push_back( layer != layers.end() ? *layer :
                          visibility_layer( here.get_abs( view.tile( 0, 0, z ) ), view.size ) );
    }
    building_outline( here, air, view, ground ).mark( levels );
    layers.clear();
    for( visibility_layer &level : levels ) {
        const std::vector<tile_visibility> &tiles = level.tiles();
        if( layers.empty() || std::any_of( tiles.begin(), tiles.end(), []( const tile_visibility each ) {
        return each != tile_visibility::unseen;
    } ) ) {
            layers.push_back( std::move( level ) );
        }
    }
}

// The layer of a level other than the player's, or nothing if there is nothing
// on it to draw. Only the tiles marked in `open` can show.
std::optional<visibility_layer> read_other_level( map &here, open_air &air, avatar &player, const view_square &view,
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
            if( z > player.posz() && !is_detailed( state ) && !air.at( p ) ) {
                state = seen_from_side( here, air, player, p, variables, cache ).value_or( state );
            }
            if( state == tile_visibility::unseen ) {
                continue;
            }
            const tripoint_abs_ms abs = here.get_abs( p );
            if( is_detailed( state ) ) {
                memorize_seen( here, air, player, p );
                anything |= !air.at( p );
            } else if( state == tile_visibility::visible_dark ) {
                // No glow hangs in empty air.
                if( air.at( p ) ) {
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
    open_air air( here );
    const int top = is_under_roof( here, center ) ? center.z() :
                    highest_level( here, air, view, center.z() );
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
        if( std::optional<visibility_layer> layer = read_other_level( here, air, player, view, z, open ) ) {
            layers.push_back( std::move( *layer ) );
        }
    }
    // Underground, the outside of a place would give away the way through the rock.
    if( center.z() >= 0 ) {
        add_outlines( here, air, view, center.z(), top, layers );
    }
    const int bottom = std::max( center.z() - fov_3d_z_range, -OVERMAP_DEPTH );
    for( int z = center.z() - 1; z >= bottom; --z ) {
        bool any_open = false;
        for( int y = 0; y < view.size; ++y ) {
            for( int x = 0; x < view.size; ++x ) {
                const size_t tile = static_cast<size_t>( y ) * view.size + x;
                const tripoint_bub_ms above = view.tile( x, y, z + 1 );
                open[tile] = open[tile] && here.inbounds( above ) && air.at( above );
                any_open = any_open || open[tile];
            }
        }
        if( !any_open ) {
            break;
        }
        if( std::optional<visibility_layer> layer = read_other_level( here, air, player, view, z, open ) ) {
            layers.push_back( std::move( *layer ) );
        }
    }
    return layers;
}

const std::string &outline_terrain( const tripoint_abs_ms &p )
{
    return outlines.at( p );
}

void forget_outlines()
{
    outlines.clear();
}

bool is_open_air( const map &here, const tripoint_bub_ms &p )
{
    return here.ter( p ).obj().has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) && !here.furn( p );
}

bool is_tile_shown( const map &here, const avatar &player, const tripoint_bub_ms &p )
{
    return here.inbounds( p ) && is_drawn_level( here, player.pos_bub( here ), p ) &&
           is_detailed( classify( here, player, p, here.get_visibility_variables_cache(),
                                  here.get_cache_ref( p.z() ) ) );
}

bool is_creature_shown( const map &here, const avatar &player, const Creature &creature )
{
    if( creature.is_avatar() ) {
        return true;
    }
    return is_tile_shown( here, player, creature.pos_bub( here ) ) && player.sees( here, creature );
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

std::vector<bool> map::open_air_tiles( const int zlev ) const
{
    std::vector<bool> tiles( static_cast<size_t>( MAPSIZE_X ) * MAPSIZE_Y, false );
    for( int x = 0; x < MAPSIZE_X; ++x ) {
        for( int y = 0; y < MAPSIZE_Y; ) {
            const submap *const sm = get_submap_at_grid( tripoint_rel_sm( x / SEEX, y / SEEY, zlev ) );
            for( const int end = y + SEEY; y < end; ++y ) {
                const point_sm_ms p( x % SEEX, y % SEEY );
                tiles[static_cast<size_t>( x ) * MAPSIZE_Y + y] = sm && !sm->get_furn( p ) &&
                        sm->get_ter( p ).obj().has_flag( ter_furn_flag::TFLAG_NO_FLOOR );
            }
        }
    }
    return tiles;
}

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
