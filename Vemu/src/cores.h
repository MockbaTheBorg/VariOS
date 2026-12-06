// On a hybrid CPU (Intel P and E cores) the real-time threads belong on the fast cores: on an E core the effects
// chip alone can take more than the 0.7 ms of a block.
#pragma once

#include <sched.h>

#include <cstdio>
#include <cstdlib>

namespace vemu {

inline void useFastCores()
{
    FILE *f = std::fopen("/sys/devices/cpu_core/cpus", "r");       // absent on CPUs with one kind of core
    if (!f) return;
    char text[256] = {};
    const bool read = std::fgets(text, sizeof text, f) != nullptr;
    std::fclose(f);
    if (!read) return;
    cpu_set_t set;
    CPU_ZERO(&set);
    for (char *p = text; *p >= '0' && *p <= '9';) {                 // "0-11" or "0-7,16"
        char *end;
        long a = std::strtol(p, &end, 10), b = a;
        if (*end == '-') b = std::strtol(end + 1, &end, 10);
        for (long c = a; c <= b && c < CPU_SETSIZE; c++) CPU_SET((int)c, &set);
        p = *end == ',' ? end + 1 : end;
    }
    if (CPU_COUNT(&set) > 0) sched_setaffinity(0, sizeof set, &set);       // the calling thread
}

} // namespace vemu
