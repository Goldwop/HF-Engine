#include "catalog.h"

#include <functional>
#include <sstream>
#include <string>
#include <vector>

#include "activity_type.h"
#include "effect.h"
#include "field_type.h"
#include "item.h"
#include "item_category.h"
#include "item_factory.h"
#include "itype.h"
#include "json.h"
#include "link.h"
#include "looks_like.h"
#include "mapdata.h"
#include "monster_look.h"
#include "monstergenerator.h"
#include "mtype.h"
#include "output.h"
#include "terrain.h"
#include "veh_type.h"

namespace cdda3d
{
namespace
{

using strings = std::vector<std::string>;

class catalog_writer
{
    public:
        explicit catalog_writer( JsonOut &out ) : out_( out ) {}

        // Groups: what a client can draw instead, most specific first.
        void write( const std::string &id, const std::string &name, const strings &groups,
                    const strings &looks_like ) {
            out_.start_object();
            out_.member( "id", id );
            out_.member( "name", remove_color_tags( name ) );
            out_.member( "groups", groups );
            out_.member( "looks_like", looks_like );
            out_.end_object();
        }

    private:
        JsonOut &out_;
};

void send_kind( const std::string &kind, const std::function<void( catalog_writer & )> &write_all )
{
    std::ostringstream text;
    JsonOut out( text );
    out.start_object();
    out.member( "type", "catalog" );
    out.member( "kind", kind );
    out.member( "entries" );
    out.start_array();
    catalog_writer writer( out );
    write_all( writer );
    out.end_array();
    out.end_object();
    send_line( text.str() );
}

void write_terrain( catalog_writer &writer )
{
    for( size_t i = 0; i < ter_t::count(); ++i ) {
        const ter_str_id id = ter_id( static_cast<int>( i ) ).id();
        writer.write( id.str(), id->name(), { terrain_class( id.str() ) }, looks_like_chain( id ) );
    }
}

void write_furniture( catalog_writer &writer )
{
    for( size_t i = 0; i < furn_t::count(); ++i ) {
        const furn_str_id id = furn_id( static_cast<int>( i ) ).id();
        if( !id.is_null() ) {
            writer.write( id.str(), id->name(), { "furniture" }, looks_like_chain( id ) );
        }
    }
}

void write_monsters( catalog_writer &writer )
{
    for( const mtype &type : MonsterGenerator::generator().get_all_mtypes() ) {
        if( type.id.is_null() ) {
            continue;
        }
        strings groups = species_names( type );
        groups.push_back( size_name( type.size ) );
        writer.write( type.id.str(), type.nname(), groups, looks_like_chain( type.id ) );
    }
}

void write_items( catalog_writer &writer )
{
    for( const itype *type : item_controller->all() ) {
        const item sample( type );
        writer.write( type->get_id().str(), type->nname( 1 ),
        { sample.get_category_shallow().get_id().str() }, looks_like_chain( type->get_id() ) );
    }
}

void write_fields( catalog_writer &writer )
{
    for( const field_type &type : field_types::get_all() ) {
        writer.write( type.id.str(), type.get_name(), {}, looks_like_chain( type.id ) );
    }
}

void write_vehicle_parts( catalog_writer &writer )
{
    for( const vpart_info &part : vehicles::parts::get_all() ) {
        writer.write( part.id.str(), part.name(), {}, looks_like_chain( part.id ) );
    }
}

void write_effects( catalog_writer &writer )
{
    for( const auto &[id, type] : get_effect_types() ) {
        writer.write( id.str(), effect( &type ).disp_name(), {}, {} );
    }
}

void write_activities( catalog_writer &writer )
{
    for( const auto &[id, type] : activity_type::get_all() ) {
        writer.write( id.str(), type.verb().translated(), {}, {} );
    }
}

} // namespace

void send_catalog()
{
    send_kind( "terrain", write_terrain );
    send_kind( "furniture", write_furniture );
    send_kind( "monsters", write_monsters );
    send_kind( "items", write_items );
    send_kind( "fields", write_fields );
    send_kind( "vehicle_parts", write_vehicle_parts );
    send_kind( "effects", write_effects );
    send_kind( "activities", write_activities );
}

} // namespace cdda3d
