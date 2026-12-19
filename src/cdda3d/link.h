// cdda3d: the TCP connection to the client.
//
// The engine connects to 127.0.0.1 on the port in the CDDA3D_PORT environment
// variable the first time either function is used, and sends the hello
// message straight away. Traffic is one message per line in both directions.
// If the client goes away, the engine exits: there is nobody left to play.
#pragma once
#ifndef CATA_SRC_CDDA3D_LINK_H
#define CATA_SRC_CDDA3D_LINK_H

#include <optional>
#include <string>

namespace cdda3d
{

// Sends one line. The text must not contain a newline.
void send_line( const std::string &text );

// Returns the next complete line from the client. Waits at most timeout_ms
// milliseconds (forever if negative, not at all if zero).
std::optional<std::string> receive_line( int timeout_ms );

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_LINK_H
