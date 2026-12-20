#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace can {

// One classic-CAN frame as recorded by candump (CAN FD is out of scope).
struct Frame {
    double timestamp = 0.0;          // seconds, as printed by candump -t a
    std::string interface;           // e.g. "can0"
    std::uint32_t id = 0;            // 11-bit standard or 29-bit extended id
    bool extended = false;           // 29-bit identifier
    bool rtr = false;                // remote-transmission-request frame
    bool error = false;              // linux-can error frame (CAN_ERR_FLAG)
    std::vector<std::uint8_t> data;  // 0..8 payload bytes (empty for RTR)
    int rtr_dlc = 0;                 // requested DLC for RTR frames
    int dlc() const { return rtr ? rtr_dlc : static_cast<int>(data.size()); }
};

// "0x100" for standard ids, "0x18FEF100" (zero-padded) for extended ids.
std::string format_id(const Frame& f);
std::string format_id(std::uint32_t id, bool extended);

}  // namespace can
