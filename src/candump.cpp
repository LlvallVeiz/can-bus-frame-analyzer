#include "can/candump.hpp"
#include <cctype>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace can {
namespace {

constexpr std::uint32_t kErrFlag = 0x20000000u;  // linux-can CAN_ERR_FLAG
constexpr std::uint32_t kEffMask = 0x1FFFFFFFu;  // 29-bit extended id mask

[[noreturn]] void fail(const std::string& why) { throw std::runtime_error(why); }

bool is_hex(const std::string& s) {
    for (char c : s) if (!std::isxdigit(static_cast<unsigned char>(c))) return false;
    return !s.empty();
}

std::uint32_t parse_hex(const std::string& s) {
    return static_cast<std::uint32_t>(std::stoul(s, nullptr, 16));
}

std::string trim(const std::string& s) {
    std::size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    std::size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

}  // namespace

bool parse_candump_line(const std::string& raw_line, Frame& out) {
    std::string line = trim(raw_line);
    if (line.empty() || line[0] == '#') return false;

    std::istringstream iss(line);
    std::string tok;
    out = Frame{};

    // Optional "(timestamp)" prefix, candump -t a style.
    if (line[0] == '(') {
        iss >> tok;
        if (tok.size() < 3 || tok.back() != ')') fail("bad timestamp: " + tok);
        try {
            out.timestamp = std::stod(tok.substr(1, tok.size() - 2));
        } catch (...) { fail("bad timestamp: " + tok); }
    }

    std::string iface, frame_tok;
    if (!(iss >> iface)) fail("missing interface");
    if (!(iss >> frame_tok)) fail("missing frame (expected ID#DATA)");
    out.interface = iface;

    std::size_t hash = frame_tok.find('#');
    if (hash == std::string::npos) fail("missing '#' in frame: " + frame_tok);
    std::string id_part = frame_tok.substr(0, hash);
    std::string data_part = frame_tok.substr(hash + 1);
    if (!is_hex(id_part)) fail("bad CAN id: " + id_part);

    std::uint32_t raw_id = parse_hex(id_part);
    if (raw_id & kErrFlag) {  // error frame: class bits live in the id
        out.error = true;
        out.id = raw_id & ~kErrFlag;
    } else if (id_part.size() > 3) {
        // candump prints extended ids zero-padded; a bare 3-digit id above
        // 0x7FF is malformed, not an extended frame.
        out.extended = true;
        out.id = raw_id & kEffMask;
        if (raw_id > kEffMask) fail("extended id out of range: " + id_part);
    } else if (raw_id > 0x7FFu) {
        fail("standard id out of range: " + id_part);
    } else {
        out.id = raw_id;
    }

    if (!data_part.empty() && (data_part[0] == 'R' || data_part[0] == 'r')) {
        out.rtr = true;
        if (data_part.size() == 2 && std::isdigit(static_cast<unsigned char>(data_part[1])))
            out.rtr_dlc = data_part[1] - '0';
        else if (data_part.size() != 1)
            fail("bad RTR frame: " + frame_tok);
        if (out.rtr_dlc > 8) fail("RTR DLC > 8: " + frame_tok);
        return true;
    }

    if (data_part.size() % 2 != 0) fail("odd-length data hex: " + frame_tok);
    if (data_part.size() > 16) fail("classic CAN payload > 8 bytes: " + frame_tok);
    if (!data_part.empty() && !is_hex(data_part)) fail("bad data hex: " + frame_tok);
    for (std::size_t i = 0; i < data_part.size(); i += 2)
        out.data.push_back(static_cast<std::uint8_t>(parse_hex(data_part.substr(i, 2))));
    return true;
}

std::vector<Frame> parse_candump(std::istream& in) {
    std::vector<Frame> frames;
    std::string line;
    int lineno = 0;
    while (std::getline(in, line)) {
        ++lineno;
        Frame f;
        try {
            if (parse_candump_line(line, f)) frames.push_back(std::move(f));
        } catch (const std::exception& e) {
            throw std::runtime_error("line " + std::to_string(lineno) + ": " + e.what());
        }
    }
    return frames;
}

std::vector<Frame> parse_candump_file(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open log file: " + path);
    return parse_candump(in);
}

}  // namespace can
