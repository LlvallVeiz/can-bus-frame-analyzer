#pragma once
#include <cstdint>
#include <istream>
#include <optional>
#include <string>
#include <vector>

namespace can {

// One SG_ signal definition from a DBC file.
struct Signal {
    std::string name;
    int start_bit = 0;      // DBC start bit (LSB for Intel, MSB for Motorola)
    int length = 0;         // bits
    bool big_endian = false;  // @0 Motorola, @1 Intel
    bool is_signed = false;   // '-' signed, '+' unsigned
    double factor = 1.0;
    double offset = 0.0;
    double minimum = 0.0;
    double maximum = 0.0;
    std::string unit;
};

// One BO_ message definition with its signals.
struct Message {
    std::uint32_t id = 0;    // CAN id (DBC extended flag 0x80000000 removed)
    bool extended = false;
    std::string name;
    int dlc = 0;
    std::string sender;
    std::vector<Signal> signals;
};

struct Database {
    std::vector<Message> messages;
    const Message* find(std::uint32_t id, bool extended) const;
};

// Parse the BO_/SG_ subset of the Vector DBC format. Other DBC sections
// (VERSION, NS_, BU_, VAL_, CM_, BA_, ...) are ignored. Malformed BO_/SG_
// lines throw std::runtime_error with the 1-based line number.
Database parse_dbc(std::istream& in);
Database parse_dbc_file(const std::string& path);

}  // namespace can
