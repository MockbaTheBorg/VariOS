// The folder of the user's own files: the card image, the unit's chips, dumps and settings. VARIOS_HOME replaces it.
#pragma once

#include <cstdlib>
#include <string>

namespace vemu {

inline std::string variosHome()
{
    if (const char *v = std::getenv("VARIOS_HOME")) return v;
    const char *home = std::getenv("HOME");
    return std::string(home ? home : ".") + "/.varios";
}

} // namespace vemu
