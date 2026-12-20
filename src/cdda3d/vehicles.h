// cdda3d: the vehicles the player sees or remembers. Each one is sent whole, with its parts at
// their own mount points, so that the client can turn it as one thing.
#pragma once
#ifndef CATA_SRC_CDDA3D_VEHICLES_H
#define CATA_SRC_CDDA3D_VEHICLES_H

#include <vector>

class JsonOut;
class avatar;
class map;
class vehicle;

namespace cdda3d
{

class visibility_layer;

// Sends a "vehicle" message for each vehicle of which what the player knows changed: its
// parts on tiles shown in detail, and as last seen on tiles that the player remembers.
// Call it before the world message of the turn.
void send_changed_vehicles( const map &here, const avatar &player,
                            const std::vector<visibility_layer> &layers );

// Writes the "vehicles" member of the world message: where each vehicle of the last
// send_changed_vehicles() stands and how it moves.
void write_vehicles( JsonOut &out );

// The id the client knows a vehicle by, or 0.
int sent_vehicle_id( const vehicle &car );
bool is_player_in( const vehicle &car );

// The client starts over: everything is sent again.
void forget_sent_vehicles();

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_VEHICLES_H
