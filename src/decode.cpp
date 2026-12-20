#include "can/decode.hpp"
#include <stdexcept>

namespace can {
namespace {

// DBC bit position p -> payload bit: byte p/8, bit (p % 8) counted from LSB.
// Position 7 is therefore the MSB of byte 0, position 15 the MSB of byte 1.
int payload_bit(const std::vector<std::uint8_t>& data, int pos) {
    if (pos < 0 || pos / 8 >= static_cast<int>(data.size()))
        throw std::out_of_range("signal bit " + std::to_string(pos) +
                                " outside " + std::to_string(data.size()) + "-byte payload");
    return (data[pos / 8] >> (pos % 8)) & 1;
}

}  // namespace

std::int64_t extract_raw(const Signal& sig, const std::vector<std::uint8_t>& data) {
    std::uint64_t value = 0;
    if (!sig.big_endian) {
        // Intel: start_bit is the LSB, following bits ascend.
        for (int i = 0; i < sig.length; ++i)
            value |= static_cast<std::uint64_t>(payload_bit(data, sig.start_bit + i)) << i;
    } else {
        // Motorola: start_bit is the MSB; walk the DBC sawtooth sequence
        // (descend within the byte, then jump +15 to the next byte's MSB),
        // shifting each visited bit in as the next-most-significant bit.
        int pos = sig.start_bit;
        for (int i = 0; i < sig.length; ++i) {
            value = (value << 1) | static_cast<std::uint64_t>(payload_bit(data, pos));
            pos = (pos % 8 == 0) ? pos + 15 : pos - 1;
        }
    }
    if (sig.is_signed && sig.length < 64 &&
        (value & (std::uint64_t{1} << (sig.length - 1))))
        value |= (~std::uint64_t{0} << sig.length);  // sign-extend
    return static_cast<std::int64_t>(value);
}

DecodedSignal decode_signal(const Signal& sig, const std::vector<std::uint8_t>& data) {
    DecodedSignal d;
    d.signal = &sig;
    d.raw = extract_raw(sig, data);
    d.physical = static_cast<double>(d.raw) * sig.factor + sig.offset;
    d.in_range = d.physical >= sig.minimum && d.physical <= sig.maximum;
    return d;
}

std::vector<DecodedSignal> decode_frame(const Database& db, const Frame& frame) {
    std::vector<DecodedSignal> out;
    if (frame.rtr || frame.error) return out;
    const Message* msg = db.find(frame.id, frame.extended);
    if (!msg) return out;
    for (const auto& sig : msg->signals) out.push_back(decode_signal(sig, frame.data));
    return out;
}

}  // namespace can
