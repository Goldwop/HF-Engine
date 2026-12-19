// cdda3d: the ids a thing may be drawn as, from CDDA's own "looks_like" data.
#pragma once
#ifndef CATA_SRC_CDDA3D_LOOKS_LIKE_H
#define CATA_SRC_CDDA3D_LOOKS_LIKE_H

#include <algorithm>
#include <string>
#include <vector>

#include "string_id.h"

namespace cdda3d
{

inline const std::string &as_text( const std::string &id )
{
    return id;
}

// Items name theirs by a typed id.
template<typename T>
const std::string &as_text( const string_id<T> &id )
{
    return id.str();
}

// Follows looks_like from type to type, nearest first. Ends at an id of
// another kind (which is included) or where the chain would repeat.
template<typename Id>
std::vector<std::string> looks_like_chain( Id id )
{
    std::vector<std::string> chain;
    const std::string start = id.str();
    while( id.is_valid() && !as_text( id->looks_like ).empty() ) {
        const std::string &next = as_text( id->looks_like );
        if( next == start || std::find( chain.begin(), chain.end(), next ) != chain.end() ) {
            break;
        }
        chain.push_back( next );
        id = Id( next );
    }
    return chain;
}

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_LOOKS_LIKE_H
