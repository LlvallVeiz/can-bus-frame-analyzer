#include "can/dbc.hpp"
#include <fstream>
#include <regex>
#include <sstream>
#include <stdexcept>

namespace can {
namespace {

constexpr std::uint32_t kDbcExtendedFlag = 0x80000000u;

std::string trim(const std::string& s) {
    std::size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

}  // namespace

const Message* Database::find(std::uint32_t id, bool extended) const {
    for (const auto& m : messages)
        if (m.id == id && m.extended == extended) return &m;
    return nullptr;
}

Database parse_dbc(std::istream& in) {
    // BO_ 256 EngineData: 8 ECU
    static const std::regex bo_re(R"(^BO_\s+(\d+)\s+([A-Za-z0-9_]+)\s*:\s*(\d+)\s+(\S+))");
    // SG_ EngineSpeed : 0|16@1+ (0.25,0) [0|8000] "rpm" ECU
    static const std::regex sg_re(
        R"(^SG_\s+([A-Za-z0-9_]+)(?:\s+\w+)?\s*:\s*(\d+)\|(\d+)@([01])([+-])\s*)"
        R"DBC(\(([-+0-9.eE]+),([-+0-9.eE]+)\)\s*\[([-+0-9.eE]+)\|([-+0-9.eE]+)\]\s*"([^"]*)")DBC");

    Database db;
    std::string line;
    int lineno = 0;
    while (std::getline(in, line)) {
        ++lineno;
        std::string t = trim(line);
        std::smatch m;
        if (t.rfind("BO_ ", 0) == 0) {
            if (!std::regex_search(t, m, bo_re))
                throw std::runtime_error("DBC line " + std::to_string(lineno) +
                                         ": malformed BO_: " + t);
            Message msg;
            std::uint32_t raw = static_cast<std::uint32_t>(std::stoul(m[1].str()));
            msg.extended = (raw & kDbcExtendedFlag) != 0;
            msg.id = raw & ~kDbcExtendedFlag;
            msg.name = m[2].str();
            msg.dlc = std::stoi(m[3].str());
            msg.sender = m[4].str();
            db.messages.push_back(std::move(msg));
        } else if (t.rfind("SG_ ", 0) == 0) {
            if (db.messages.empty())
                throw std::runtime_error("DBC line " + std::to_string(lineno) +
                                         ": SG_ before any BO_");
            if (!std::regex_search(t, m, sg_re))
                throw std::runtime_error("DBC line " + std::to_string(lineno) +
                                         ": malformed SG_: " + t);
            Signal s;
            s.name = m[1].str();
            s.start_bit = std::stoi(m[2].str());
            s.length = std::stoi(m[3].str());
            s.big_endian = (m[4].str() == "0");
            s.is_signed = (m[5].str() == "-");
            s.factor = std::stod(m[6].str());
            s.offset = std::stod(m[7].str());
            s.minimum = std::stod(m[8].str());
            s.maximum = std::stod(m[9].str());
            s.unit = m[10].str();
            if (s.length < 1 || s.length > 64)
                throw std::runtime_error("DBC line " + std::to_string(lineno) +
                                         ": signal length out of range: " + s.name);
            db.messages.back().signals.push_back(std::move(s));
        }
        // All other DBC sections are intentionally ignored (subset parser).
    }
    return db;
}

Database parse_dbc_file(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open DBC file: " + path);
    return parse_dbc(in);
}

}  // namespace can
