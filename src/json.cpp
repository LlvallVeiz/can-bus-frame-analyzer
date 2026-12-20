#include "can/json.hpp"
#include <cstdio>
#include <sstream>

namespace can {
namespace {
std::string num(double v) {
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.10g", v);
    return buf;
}
}  // namespace

std::string json_escape(const std::string& s) {
    std::string out;
    for (char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\t': out += "\\t"; break;
            default: out += c;
        }
    }
    return out;
}

std::string stats_to_json(const BusStats& s) {
    std::ostringstream o;
    o << "{\n  \"total_frames\": " << s.total_frames
      << ",\n  \"data_frames\": " << s.data_frames
      << ",\n  \"rtr_frames\": " << s.rtr_frames
      << ",\n  \"error_frames\": " << s.error_frames
      << ",\n  \"extended_frames\": " << s.extended_frames
      << ",\n  \"duration_s\": " << num(s.duration)
      << ",\n  \"payload_bytes\": " << s.payload_bytes
      << ",\n  \"estimated_bits\": " << s.estimated_bits
      << ",\n  \"bitrate\": " << num(s.bitrate)
      << ",\n  \"bus_load_percent\": " << num(s.bus_load_percent)
      << ",\n  \"dlc_distribution\": {";
    bool first = true;
    for (const auto& [dlc, n] : s.dlc_distribution) {
        o << (first ? "" : ", ") << '"' << dlc << "\": " << n;
        first = false;
    }
    o << "},\n  \"per_id\": [";
    for (std::size_t i = 0; i < s.per_id.size(); ++i) {
        const auto& a = s.per_id[i];
        o << (i ? "," : "") << "\n    {\"id\": \"" << format_id(a.id, a.extended)
          << "\", \"extended\": " << (a.extended ? "true" : "false")
          << ", \"count\": " << a.count << ", \"rtr_count\": " << a.rtr_count
          << ", \"rate_hz\": " << num(a.rate_hz)
          << ", \"period_mean_s\": " << num(a.period_mean)
          << ", \"period_jitter_s\": " << num(a.period_jitter)
          << ", \"period_min_s\": " << num(a.period_min)
          << ", \"period_max_s\": " << num(a.period_max)
          << ", \"estimated_bits\": " << a.bits << "}";
    }
    o << "\n  ],\n  \"timeline\": [";
    for (std::size_t i = 0; i < s.timeline.size(); ++i) {
        const auto& b = s.timeline[i];
        o << (i ? "," : "") << "\n    {\"start_s\": " << num(b.start)
          << ", \"width_s\": " << num(b.width) << ", \"frames\": " << b.frames
          << ", \"load_percent\": " << num(b.load_percent) << "}";
    }
    o << "\n  ]\n}\n";
    return o.str();
}

std::string signals_to_json(const Database& db) {
    std::ostringstream o;
    o << "{\n  \"messages\": [";
    for (std::size_t i = 0; i < db.messages.size(); ++i) {
        const auto& m = db.messages[i];
        o << (i ? "," : "") << "\n    {\"id\": \"" << format_id(m.id, m.extended)
          << "\", \"name\": \"" << json_escape(m.name) << "\", \"dlc\": " << m.dlc
          << ", \"sender\": \"" << json_escape(m.sender) << "\", \"signals\": [";
        for (std::size_t j = 0; j < m.signals.size(); ++j) {
            const auto& g = m.signals[j];
            o << (j ? "," : "") << "\n      {\"name\": \"" << json_escape(g.name)
              << "\", \"start_bit\": " << g.start_bit << ", \"length\": " << g.length
              << ", \"byte_order\": \"" << (g.big_endian ? "motorola" : "intel")
              << "\", \"signed\": " << (g.is_signed ? "true" : "false")
              << ", \"factor\": " << num(g.factor) << ", \"offset\": " << num(g.offset)
              << ", \"minimum\": " << num(g.minimum) << ", \"maximum\": " << num(g.maximum)
              << ", \"unit\": \"" << json_escape(g.unit) << "\"}";
        }
        o << "\n    ]}";
    }
    o << "\n  ]\n}\n";
    return o.str();
}

std::string decoded_frame_to_json(const Frame& f, const Message* msg,
                                  const std::vector<DecodedSignal>& values) {
    std::ostringstream o;
    char ts[64]; std::snprintf(ts, sizeof ts, "%.6f", f.timestamp);
    o << "{\"timestamp\": " << ts << ", \"interface\": \""
      << json_escape(f.interface) << "\", \"id\": \"" << format_id(f)
      << "\", \"message\": " << (msg ? "\"" + json_escape(msg->name) + "\"" : "null")
      << ", \"signals\": {";
    for (std::size_t i = 0; i < values.size(); ++i) {
        const auto& d = values[i];
        o << (i ? ", " : "") << '"' << json_escape(d.signal->name)
          << "\": {\"raw\": " << d.raw << ", \"value\": " << num(d.physical)
          << ", \"unit\": \"" << json_escape(d.signal->unit)
          << "\", \"in_range\": " << (d.in_range ? "true" : "false") << "}";
    }
    o << "}}";
    return o.str();
}

}  // namespace can
