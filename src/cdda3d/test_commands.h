// cdda3d: commands that only automated tests use, to set up a situation.
// They are refused unless the environment variable CDDA3D_TEST is set.
#pragma once
#ifndef CATA_SRC_CDDA3D_TEST_COMMANDS_H
#define CATA_SRC_CDDA3D_TEST_COMMANDS_H

#include <string>

class JsonObject;

namespace cdda3d
{

// Returns false if this is not a test command, or tests are not enabled.
bool handle_test_command( const std::string &type, const JsonObject &command );

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_TEST_COMMANDS_H
