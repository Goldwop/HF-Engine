#include "carried_items.h"

#include <algorithm>
#include <list>
#include <sstream>
#include <utility>
#include <vector>

#include "avatar.h"
#include "body_part_set.h"
#include "inventory_ui.h"
#include "item.h"
#include "item_factory.h"
#include "item_location.h"
#include "item_tname.h"
#include "itype.h"
#include "json.h"
#include "link.h"
#include "math_parser_diag_value.h"
#include "messages.h"
#include "output.h"
#include "protocol.h"
#include "ret_val.h"
#include "units.h"

namespace cdda3d
{
namespace
{

constexpr int slot_count = 9;

const std::string eat = "eat";
const std::string wield = "wield";
const std::string read = "read";
const std::string apply = "apply";
const std::string wear = "wear";
const std::string take_off = "take_off";
const std::string drop = "drop";

// Alike items in the same place, as one line of an inventory.
struct carried {
    std::vector<item_location> all;
    int parent = -1; // the container, in the same list

    const item_location &first() const {
        return all.front();
    }
    int count() const {
        return first()->count_by_charges() ? first()->charges : static_cast<int>( all.size() );
    }
};

// What a quickbar slot points at: any item of the type, best the one with the letter. So it follows
// an item from pocket to pocket, and goes on with the next one when one is used up.
struct slot_target {
    char letter = 0;
    itype_id type;
};

struct request {
    int revision = 0;
    int index = -1;
    int slot = -1; // instead of an item
    std::string action;
};

std::vector<carried> items; // of the last message
int revision = 0;
std::string last_sent;
std::optional<request> requested;
bool wakeup = false;
std::optional<item_location> chosen;
std::string taken; // the caller keeps a pointer to it

void add_item( std::vector<carried> &found, const item_location &place, const int parent,
               const size_t first_sibling )
{
    for( size_t index = first_sibling; index < found.size(); ++index ) {
        carried &other = found[index];
        // Containers are listed one by one, to show what is in each.
        if( other.parent == parent && !place->count_by_charges() && place->empty_container() &&
            other.first()->typeId() == place->typeId() && other.first()->display_stacked_with( *place ) ) {
            other.all.push_back( place );
            return;
        }
    }
    const int index = static_cast<int>( found.size() );
    found.push_back( { { place }, parent } );
    const size_t first_child = found.size();
    item_location container = place;
    for( item *content : container->all_items_container_top() ) {
        add_item( found, item_location( container, content ), index, first_child );
    }
}

std::vector<carried> find_items( avatar &player )
{
    std::vector<carried> found;
    if( const item_location wielded = player.get_wielded_item() ) {
        add_item( found, wielded, -1, 0 );
    }
    for( const item_location &worn : player.top_items_loc() ) {
        add_item( found, worn, -1, found.size() );
    }
    return found;
}

// Frozen food too: the engine then says why it can't be eaten.
bool is_consumable( const item &it )
{
    return it.is_medical_tool() || it.is_comestible();
}

// The item itself, or the only thing in it, such as the water in a bottle. Empty if it is no food.
item_location consumable_in( const item_location &place )
{
    if( is_consumable( *place ) ) {
        return place;
    }
    item_location container = place;
    const std::list<item *> contents = container->all_items_container_top();
    if( !container->is_armor() && contents.size() == 1 && is_consumable( *contents.front() ) ) {
        return item_location( container, contents.front() );
    }
    return item_location();
}

// What the player can do with an item, the most likely first. The engine's menus have the last word.
std::vector<std::string> actions_for( const avatar &player, const item_location &place )
{
    const item &it = *place;
    const bool is_wielded = player.is_wielding( it );
    const bool is_worn = player.is_worn( it );
    const bool is_weapon = it.is_gun() || it.is_melee();
    std::vector<std::string> actions;
    if( consumable_in( place ) ) {
        actions.push_back( eat );
    }
    if( is_weapon && !is_wielded && !is_worn ) {
        actions.push_back( wield );
    }
    if( it.is_book() ) {
        actions.push_back( read );
    }
    if( it.type->has_use() ) {
        actions.push_back( apply );
    }
    if( is_worn ) {
        actions.push_back( take_off );
    } else if( it.is_armor() ) {
        actions.push_back( wear );
    }
    if( !is_weapon && !is_wielded && !is_worn ) {
        actions.push_back( wield );
    }
    if( !is_worn ) {
        actions.push_back( drop );
    }
    return actions;
}

// Pressing a key must never throw something away.
std::string main_action( const avatar &player, const item_location &place )
{
    const std::string first = actions_for( player, place ).front();
    return first == drop || first == take_off ? std::string() : first;
}

std::string slot_key( const int slot )
{
    return "cdda3d_slot_" + std::to_string( slot );
}

std::optional<slot_target> read_slot( const avatar &player, const int slot )
{
    const diag_value *saved = player.maybe_get_value( slot_key( slot ) );
    if( !saved || !saved->is_str() || saved->str().size() < 2 ) {
        return std::nullopt;
    }
    const std::string &text = saved->str(); // the letter, or a space, then the type
    const itype_id type = item_controller->migrate_id( itype_id( text.substr( 1 ) ) );
    if( !type.is_valid() ) {
        return std::nullopt;
    }
    return slot_target{ text[0] == ' ' ? '\0' : text[0], type };
}

// The best item for a slot in the list, or -1.
int find_target( const avatar &player, const std::vector<carried> &found, const slot_target &target )
{
    int best = -1;
    int best_score = -1;
    for( size_t index = 0; index < found.size(); ++index ) {
        const item &it = *found[index].first();
        if( it.typeId() != target.type ) {
            continue;
        }
        const bool has_letter = target.letter != 0 && it.invlet == target.letter;
        const int score = ( has_letter ? 2 : 0 ) + ( player.is_wielding( it ) ? 1 : 0 );
        if( score > best_score ) {
            best = static_cast<int>( index );
            best_score = score;
        }
    }
    return best;
}

// Without the marks of CDDA's lists. What is inside has its own lines.
std::string name_of( const item &it, const int count )
{
    static const tname::segment_bitset shown( tname::default_tname_bits & ~tname::tname_prefix_bits &
            ~tname::tname_contents_bits & ~( 1ULL << static_cast<size_t>( tname::segments::SEALED ) ) );
    return remove_color_tags( it.tname( count, shown ) );
}

void write_loaded( JsonOut &out, const item &it )
{
    const bool is_counted = ( it.is_gun() || it.is_tool() ) && !it.ammo_types().empty();
    const int most = is_counted ? it.ammo_capacity( *it.ammo_types().begin() ) : 0;
    if( most > 0 ) {
        out.member( "ammo", it.ammo_remaining() );
        out.member( "ammo_max", most );
    }
}

// The body parts that worn clothing covers.
void write_covers( JsonOut &out, const item &it )
{
    out.member( "covers" );
    out.start_array();
    for( const bodypart_str_id &part : it.get_covered_body_parts() ) {
        out.write( part.str() );
    }
    out.end_array();
}

void write_item( JsonOut &out, const avatar &player, const carried &entry )
{
    const item &it = *entry.first();
    out.start_object();
    out.member( "id", it.typeId().str() );
    out.member( "name", name_of( it, entry.count() ) );
    out.member( "count", entry.count() );
    out.member( "parent", entry.parent );
    if( it.invlet > 32 ) {
        out.member( "letter", std::string( 1, it.invlet ) );
    }
    if( entry.parent < 0 ) {
        const bool is_wielded = player.is_wielding( it );
        out.member( "held", is_wielded ? "wielded" : "worn" );
        if( !is_wielded ) {
            write_covers( out, it );
        }
    }
    write_loaded( out, it );
    out.member( "actions", actions_for( player, entry.first() ) );
    out.end_object();
}

void write_slot( JsonOut &out, const avatar &player, const std::vector<carried> &found, const int slot )
{
    const std::optional<slot_target> target = read_slot( player, slot );
    if( !target ) {
        out.write_null();
        return;
    }
    const int index = find_target( player, found, *target );
    int count = 0;
    for( const carried &entry : found ) {
        count += entry.first()->typeId() == target->type ? entry.count() : 0;
    }
    out.start_object();
    out.member( "id", target->type.str() );
    out.member( "name", item::nname( target->type ) );
    out.member( "item", index );
    out.member( "count", count );
    if( index >= 0 ) {
        const item_location &place = found[index].first();
        out.member( "action", main_action( player, place ) );
        out.member( "wielded", player.is_wielding( *place ) );
        write_loaded( out, *place );
    }
    out.end_object();
}

std::string items_message( const avatar &player, const std::vector<carried> &found )
{
    std::ostringstream text;
    JsonOut out( text );
    out.member( "weight", units::to_gram( player.weight_carried() ) );
    out.member( "weight_max", units::to_gram( player.weight_capacity() ) );
    out.member( "volume", units::to_milliliter( player.volume_carried() ) );
    out.member( "volume_max", units::to_milliliter( player.volume_capacity() ) );
    out.member( "items" );
    out.start_array();
    for( const carried &entry : found ) {
        write_item( out, player, entry );
    }
    out.end_array();
    out.member( "quickbar" );
    out.start_array();
    for( int slot = 0; slot < slot_count; ++slot ) {
        write_slot( out, player, found, slot );
    }
    out.end_array();
    return text.str();
}

// The item that a request is about, or an empty place.
item_location place_of( avatar &player, const request &wanted )
{
    if( wanted.slot < 0 ) {
        const bool is_current = wanted.revision == revision && wanted.index >= 0 &&
                                wanted.index < static_cast<int>( items.size() );
        return is_current ? items[wanted.index].first() : item_location();
    }
    const std::optional<slot_target> target = read_slot( player, wanted.slot );
    if( !target ) {
        return item_location();
    }
    const std::vector<carried> found = find_items( player );
    const int index = find_target( player, found, *target );
    return index >= 0 ? found[index].first() : item_location();
}

} // namespace

void send_changed_items( avatar &player )
{
    std::vector<carried> found = find_items( player );
    std::string message = items_message( player, found );
    if( message != last_sent ) {
        ++revision;
        send_line( R"({"type":"inventory","revision":)" + std::to_string( revision ) + "," + message + "}" );
        last_sent = std::move( message );
    }
    items = std::move( found );
}

void forget_sent_items()
{
    items.clear();
    last_sent.clear();
    requested.reset();
    chosen.reset();
}

void request_item_action( const int of_revision, const int index, const std::string &action )
{
    requested = request{ of_revision, index, -1, action };
    wakeup = true;
}

void request_slot( const int slot )
{
    requested = request{ 0, -1, slot, std::string() };
    wakeup = true;
}

void set_slot( avatar &player, const int slot, const int of_revision, const int index )
{
    if( slot < 0 || slot >= slot_count ) {
        return;
    }
    if( index < 0 ) {
        player.remove_value( slot_key( slot ) );
    } else if( const item_location place = place_of( player, request{ of_revision, index, -1, std::string() } ) ) {
        // A bottle of water is for drinking: what counts is the water.
        const item_location food = consumable_in( place );
        const item &it = food ? *food : *place;
        const char letter = it.invlet > 32 ? it.invlet : ' ';
        player.set_value( slot_key( slot ), std::string( 1, letter ) + it.typeId().str() );
    }
    send_changed_items( player );
}

bool take_item_wakeup()
{
    return std::exchange( wakeup, false );
}

const std::string *take_item_action( const std::string &input_category )
{
    const std::optional<request> wanted = std::exchange( requested, std::nullopt );
    if( input_category != gameplay_category ) {
        return nullptr;
    }
    chosen.reset(); // the last action never asked
    avatar &player = get_avatar();
    if( !wanted || player.activity ) {
        return nullptr;
    }
    const item_location place = place_of( player, *wanted );
    if( !place ) {
        return nullptr;
    }
    const std::vector<std::string> offered = actions_for( player, place );
    taken = wanted->slot < 0 ? wanted->action : main_action( player, place );
    if( std::find( offered.begin(), offered.end(), taken ) == offered.end() ) {
        return nullptr;
    }
    chosen = taken == eat ? consumable_in( place ) : place;
    return &taken;
}

bool has_chosen_item()
{
    return chosen.has_value();
}

std::optional<item_location> chosen_item( const inventory_selector_preset &menu )
{
    const std::optional<item_location> choice = std::exchange( chosen, std::nullopt );
    if( !choice || !*choice ) {
        return choice;
    }
    const std::string denial = menu.get_denial( *choice );
    if( menu.is_shown( *choice ) && denial.empty() ) {
        return choice;
    }
    if( !denial.empty() ) {
        add_msg( m_info, remove_color_tags( denial ) );
    }
    return item_location();
}

} // namespace cdda3d
