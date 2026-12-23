#include "texts.h"

#include <unordered_map>

#include "flexbuffer_json.h"
#include "json_loader.h"
#include "path_info.h"

namespace cdda3d
{
namespace
{

using text_table = std::unordered_map<std::string, replaced_text>;

text_table read_table()
{
    text_table table;
    const JsonObject texts = json_loader::from_path( PATH_INFO::datadir_path() / "cdda3d" /
                             "texts.json" ).get_object();
    for( const JsonMember &member : texts ) {
        replaced_text &entry = table[member.name()];
        if( member.test_array() ) {
            const JsonArray forms = member.get_array();
            entry.text = forms.get_string( 0 );
            entry.plural = forms.get_string( 1 );
        } else {
            entry.text = member.get_string();
        }
    }
    return table;
}

} // namespace

const replaced_text *replacement_of( const std::string &original )
{
    static const text_table table = read_table();
    const auto found = table.find( original );
    return found == table.end() ? nullptr : &found->second;
}

} // namespace cdda3d
