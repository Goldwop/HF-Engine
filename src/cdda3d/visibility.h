// cdda3d: what the player can see, tile by tile, as the engine decides it.
//
// The client never works visibility out for itself. It draws exactly what this
// layer says: full detail for visible tiles, memory for remembered tiles and
// nothing at all for unseen tiles.
#pragma once
#ifndef CATA_SRC_CDDA3D_VISIBILITY_H
#define CATA_SRC_CDDA3D_VISIBILITY_H

#include <cstdint>
#include <string>
#include <vector>

#include "coordinates.h"

class Creature;
class avatar;
class map;

namespace cdda3d
{

// The numbers are part of the protocol (docs/PROTOCOL.md).
enum class tile_visibility : uint8_t {
    unseen = 0,       // nothing known: draw nothing
    remembered = 1,   // not visible now, but in the player's map memory
    visible_dark = 2, // only a glow is visible, no detail (engine: lit_level::BRIGHT_ONLY)
    visible_dim = 3,  // visible in low light (engine: lit_level::LOW)
    visible_lit = 4,  // visible in normal or bright light (engine: LIT or BRIGHT)
    outline = 5,      // never seen, but the outside of a building that is partly known
};

// A square of tiles centred on the player, MAX_VIEW_DISTANCE tiles each way,
// on one z-level.
class visibility_layer
{
    public:
        visibility_layer( const tripoint_abs_ms &north_west, int size );

        const tripoint_abs_ms &north_west() const;
        int size() const;
        tile_visibility at( const tripoint_abs_ms &p ) const;
        void set( int x, int y, tile_visibility visibility );
        // Shows full detail (creatures, items): visible_dim or visible_lit.
        bool shows_detail( const tripoint_abs_ms &p ) const;
        const std::vector<tile_visibility> &tiles() const;

    private:
        tripoint_abs_ms north_west_;
        int size_;
        std::vector<tile_visibility> tiles_; // row by row, from the north-west corner
};

// The terrain of a tile in the outline state: what stood there when the outline
// was first drawn, so that later changes out of sight do not show.
const std::string &outline_terrain( const tripoint_abs_ms &p );
void forget_outlines();

// Reads the layers from the engine's own visibility cache and map memory: the
// player's level first, then the other levels that have something to draw.
std::vector<visibility_layer> read_visibility( map &here, avatar &player );

// A tile with no floor and nothing on it. Nothing is drawn for it.
bool is_open_air( const map &here, const tripoint_bub_ms &p );

// Whether a tile is shown in detail, by the visibility cache as the last
// read_visibility() left it.
bool is_tile_shown( const map &here, const avatar &player, const tripoint_bub_ms &p );

// Whether the player sees a creature, by the engine's own sight check, on a
// tile that is shown in detail. A glow-only tile shows no creatures. Uses the
// visibility cache as the last read_visibility() left it.
bool is_creature_shown( const map &here, const avatar &player, const Creature &creature );

// The "visibility" message: one layer, run-length encoded.
std::string visibility_message( const visibility_layer &layer, long long cost_us );

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_VISIBILITY_H
