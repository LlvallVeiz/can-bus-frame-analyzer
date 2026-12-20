#include "can/frame.hpp"
#include <cstdio>

namespace can {

std::string format_id(std::uint32_t id, bool extended) {
    char buf[16];
    if (extended) std::snprintf(buf, sizeof buf, "0x%08X", id);
    else std::snprintf(buf, sizeof buf, "0x%03X", id);
    return buf;
}
std::string format_id(const Frame& f) { return format_id(f.id, f.extended); }

}  // namespace can
