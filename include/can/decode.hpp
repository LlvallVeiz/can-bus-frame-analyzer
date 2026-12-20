#pragma once
#include <cstdint>
#include <vector>
#include "can/dbc.hpp"
#include "can/frame.hpp"

namespace can {

struct DecodedSignal {
    const Signal* signal = nullptr;
    std::int64_t raw = 0;     // sign-extended raw integer value
    double physical = 0.0;    // raw * factor + offset
    bool in_range = true;     // physical within DBC [minimum|maximum]
};

// Extract the raw integer of a signal from a payload.
// Intel (@1): start_bit is the LSB; bits ascend through the payload.
// Motorola (@0): start_bit is the MSB in DBC "sawtooth" numbering; the
// sequence descends within a byte, then jumps to the MSB of the next byte.
// Throws std::out_of_range if the signal does not fit in the payload.
std::int64_t extract_raw(const Signal& sig, const std::vector<std::uint8_t>& data);

DecodedSignal decode_signal(const Signal& sig, const std::vector<std::uint8_t>& data);

// Decode every signal of the message matching this frame's id.
// Empty when the frame is RTR/error or its id is not in the database.
std::vector<DecodedSignal> decode_frame(const Database& db, const Frame& frame);

}  // namespace can
