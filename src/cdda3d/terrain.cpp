#include "terrain.h"

#include <algorithm>
#include <array>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "avatar.h"
#include "json.h"
#include "link.h"
#include "looks_like.h"
#include "map.h"
#include "map_memory.h"
#include "mapdata.h"
#include "vehicle.h"
#include "vehicle_memory.h"
#include "visibility.h"
#include "vpart_position.h"

namespace cdda3d
{
namespace
{

constexpr int chunk_size = 16;
constexpr int unknown = -1;

struct tile_kind {
    std::string terrain;
    std::string furniture; // empty if there is none

    bool operator==( const tile_kind &rhs ) const {
        return terrain == rhs.terrain && furniture == rhs.furniture;
    }
};

struct chunk {
    std::vector<tile_kind> kinds;
    std::array<int, chunk_size *chunk_size> tiles; // index into kinds, or unknown

    chunk() {
        tiles.fill( unknown );
    }
    bool operator==( const chunk &rhs ) const {
        return tiles == rhs.tiles && kinds == rhs.kinds;
    }
    void set( const size_t tile, const std::string &terrain, const std::string &furniture ) {
        // Neighbours are mostly alike, so look at the newest kind first.
        for( size_t i = kinds.size(); i-- > 0; ) {
            if( kinds[i].terrain == terrain && kinds[i].furniture == furniture ) {
                tiles[tile] = static_cast<int>( i );
                return;
            }
        }
        tiles[tile] = static_cast<int>( kinds.size() );
        kinds.push_back( { terrain, furniture } );
    }
};

// What the client has, by the chunk's north-west corner.
std::map<tripoint_abs_ms, chunk> sent;

chunk read_chunk( const map &here, const avatar &player, const visibility_layer &visibility,
                  const tripoint_abs_ms &corner )
{
    static const std::string none;
    chunk result;
    // Looking a text id up is slow, and neighbours are mostly alike.
    std::string last_known;
    bool last_is_air = false;
    for( int y = 0; y < chunk_size; ++y ) {
        for( int x = 0; x < chunk_size; ++x ) {
            const tripoint_abs_ms p = corner + point( x, y );
            const size_t tile = static_cast<size_t>( y ) * chunk_size + x;
            if( visibility.shows_detail( p ) ) {
                const tripoint_bub_ms local = here.get_bub( p );
                const furn_id furniture = here.furn( local );
                if( !is_open_air( here, local ) ) {
                    result.set( tile, here.ter( local ).id().str(), furniture ? furniture.id().str() : none );
                }
                continue;
            }
            if( visibility.at( p ) == tile_visibility::outline ) {
                result.set( tile, outline_terrain( p ), none );
                continue;
            }
            const memorized_tile &memory = player.get_memorized_tile( p );
            if( memory.get_ter_id().empty() ) {
                continue;
            }
            if( memory.get_ter_id() != last_known ) {
                last_known = memory.get_ter_id();
                const ter_str_id known( last_known );
                last_is_air = known.is_valid() && known->has_flag( ter_furn_flag::TFLAG_NO_FLOOR );
            }
            const std::string furniture = remembered_furniture( memory.get_dec_id() );
            if( !last_is_air || !furniture.empty() ) {
                result.set( tile, memory.get_ter_id(), furniture );
            }
        }
    }
    return result;
}

void send_chunk( const tripoint_abs_ms &corner, const chunk &content )
{
    std::ostringstream text;
    JsonOut out( text );
    out.start_object();
    out.member( "type", "terrain" );
    out.member( "x", corner.x() );
    out.member( "y", corner.y() );
    out.member( "z", corner.z() );
    out.member( "kinds" );
    out.start_array();
    for( const tile_kind &kind : content.kinds ) {
        out.start_object();
        out.member( "terrain", kind.terrain );
        out.member( "class", terrain_class( kind.terrain ) );
        out.member( "terrain_looks_like", looks_like_chain( ter_str_id( kind.terrain ) ) );
        if( !kind.furniture.empty() ) {
            out.member( "furniture", kind.furniture );
            out.member( "furniture_looks_like", looks_like_chain( furn_str_id( kind.furniture ) ) );
        }
        out.end_object();
    }
    out.end_array();
    out.member( "tiles", content.tiles );
    out.end_object();
    send_line( text.str() );
}

int chunk_start( const int coordinate )
{
    const int offset = coordinate % chunk_size;
    return coordinate - ( offset < 0 ? offset + chunk_size : offset );
}

} // namespace

std::string terrain_class( const std::string &id )
{
    const ter_str_id terrain( id );
    if( !terrain.is_valid() ) {
        return "other";
    }
    const ter_t &type = *terrain;
    if( type.has_flag( ter_furn_flag::TFLAG_WINDOW ) ) {
        return "window";
    }
    // Only closed doors have the flag; an open one can be closed.
    if( type.has_flag( ter_furn_flag::TFLAG_DOOR ) || !type.close.is_null() ) {
        return "door";
    }
    if( type.has_flag( ter_furn_flag::TFLAG_TREE ) ) {
        return "tree";
    }
    if( type.has_flag( ter_furn_flag::TFLAG_SHRUB ) || type.has_flag( ter_furn_flag::TFLAG_YOUNG ) ) {
        return "shrub";
    }
    if( type.has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) ) {
        return "water";
    }
    const bool blocks_movement = type.movecost == 0;
    if( type.has_flag( ter_furn_flag::TFLAG_WALL ) || ( blocks_movement && !type.transparent ) ) {
        return "wall";
    }
    // Fences and the like: not a wall, but not plain ground.
    if( blocks_movement || type.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE ) ) {
        return "other";
    }
    return "floor";
}

void memorize_ids( const map &here, const tripoint_bub_ms &p )
{
    if( !here.memory_cache_dec_is_dirty( p ) && !here.memory_cache_ter_is_dirty( p ) ) {
        return;
    }
    avatar &player = get_avatar();
    const tripoint_abs_ms pos = here.get_abs( p );
    player.memorize_terrain( pos, here.ter( p ).id().str(), 0, 0 );
    player.memorize_decoration( pos, decoration_at( here, p ), 0, 0 );
    // A vehicle that moves now may stand at the next look.
    const optional_vpart_position part = here.veh_at( p );
    here.memory_cache_dec_set_dirty( p, part && !is_memorable( here, part->vehicle() ) );
    // The engine forgets the symbol along with changed furniture: memorize it again.
    here.memory_cache_ter_set_dirty( p, true );
}

void send_changed_terrain( const map &here, const avatar &player,
                           const std::vector<visibility_layer> &layers )
{
    // Every layer covers the same square, each on its own level.
    const tripoint_abs_ms &first = layers.front().north_west();
    const tripoint_abs_ms last = first + point( layers.front().size() - 1, layers.front().size() - 1 );
    const point_abs_ms first_chunk( chunk_start( first.x() ), chunk_start( first.y() ) );

    // Chunks that left the layers are forgotten on both sides.
    for( auto it = sent.begin(); it != sent.end(); ) {
        const tripoint_abs_ms &corner = it->first;
        const bool on_a_level = std::any_of( layers.begin(), layers.end(),
        [&corner]( const visibility_layer & layer ) {
            return layer.north_west().z() == corner.z();
        } );
        const bool under_layer = on_a_level &&
                                 corner.x() >= first_chunk.x() && corner.x() <= last.x() &&
                                 corner.y() >= first_chunk.y() && corner.y() <= last.y();
        it = under_layer ? std::next( it ) : sent.erase( it );
    }

    for( const visibility_layer &visibility : layers ) {
        for( int y = first_chunk.y(); y <= last.y(); y += chunk_size ) {
            for( int x = first_chunk.x(); x <= last.x(); x += chunk_size ) {
                const tripoint_abs_ms corner( x, y, visibility.north_west().z() );
                chunk now = read_chunk( here, player, visibility, corner );
                chunk &before = sent[corner]; // a chunk never sent is all unknown
                if( !( now == before ) ) {
                    send_chunk( corner, now );
                    before = std::move( now );
                }
            }
        }
    }
}

void forget_sent_terrain()
{
    sent.clear();
    forget_outlines();
}

} // namespace cdda3d
