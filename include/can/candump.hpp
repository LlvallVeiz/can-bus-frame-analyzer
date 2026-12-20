#pragma once
#include <istream>
#include <string>
#include <vector>
#include "can/frame.hpp"

namespace can {

// Parse one candump line: "(1700000000.123456) can0 100#DEADBEEF".
// Also accepts a missing "(timestamp)" prefix (timestamp = 0), RTR frames
// ("123#R" / "123#R8") and linux-can error frames (id with CAN_ERR_FLAG,
// printed as e.g. "20000080#0000000000000000").
// Returns false for blank lines and '#' comments; throws std::runtime_error
// with a human-readable reason for malformed lines.
bool parse_candump_line(const std::string& line, Frame& out);

// Parse a whole stream. Malformed lines throw with their 1-based line number.
std::vector<Frame> parse_candump(std::istream& in);
std::vector<Frame> parse_candump_file(const std::string& path);

}  // namespace can
