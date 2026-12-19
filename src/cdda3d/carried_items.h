// cdda3d: what the player carries, the quickbar, and the client's commands to use an item.
// They run the engine's own item actions, and answer its "which item?" for the player.
#pragma once
#ifndef CATA_SRC_CDDA3D_CARRIED_ITEMS_H
#define CATA_SRC_CDDA3D_CARRIED_ITEMS_H

#include <optional>
#include <string>

class avatar;
class inventory_selector_preset;
class item_location;

namespace cdda3d
{

// Sends the "inventory" message if it says something new.
void send_changed_items( avatar &player );

// After another game was loaded the client has to be told everything again.
void forget_sent_items();

// Items are named by their place in the inventory message with this revision. A command about an
// older one is dropped, because the place may mean another item now.

// The next input wait in gameplay does this with the item. Replaces one that has not been made yet.
void request_item_action( int revision, int index, const std::string &action );

// The same for the item of a quickbar slot, with what one does most with it.
void request_slot( int slot );

// Lets a quickbar slot point at an item. An index of -1 empties the slot. Takes no game time.
// The slots are saved with the player.
void set_slot( avatar &player, int slot, int revision, int index );

// True once after each request: an input wait in progress has to end so that the request can be seen.
bool take_item_wakeup();

// The engine action for a request, or nullptr. Dropped if the item is gone.
const std::string *take_item_action( const std::string &input_category );

// For the engine's item menus: the item that the client has chosen already, if the last action was
// one of its requests. It is empty, and the player is told why, if the menu would refuse it.
std::optional<item_location> chosen_item( const inventory_selector_preset &menu );
bool has_chosen_item();

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_CARRIED_ITEMS_H
