// cdda3d: facts about the bridge protocol that both directions share.
// docs/PROTOCOL.md describes every message.
#pragma once
#ifndef CATA_SRC_CDDA3D_PROTOCOL_H
#define CATA_SRC_CDDA3D_PROTOCOL_H

#include <string>

namespace cdda3d
{

// Raised whenever a message changes in a way an older client cannot read.
constexpr int protocol_version = 18;

// The input category of the main gameplay screen.
inline const std::string gameplay_category = "DEFAULTMODE";

// The first line the engine sends on every connection.
std::string hello_message();

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_PROTOCOL_H
