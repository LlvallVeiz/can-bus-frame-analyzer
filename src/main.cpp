// canalyzer — CAN bus log analyzer (candump logs + DBC signal decoding).
#include <cstdio>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>
#include "can/candump.hpp"
#include "can/dbc.hpp"
#include "can/decode.hpp"
#include "can/json.hpp"
#include "can/stats.hpp"

namespace {

void usage() {
    std::cout <<
        "canalyzer 1.0.0 — CAN bus log analyzer\n\n"
        "Usage:\n"
        "  canalyzer stats   <log> [--bitrate BPS] [--top N] [--json]\n"
        "  canalyzer decode  <log> <dbc> [--limit N] [--json]\n"
        "  canalyzer signals <dbc> [--json]\n"
        "  canalyzer --help | --version\n\n"
        "stats    frame counts, period/jitter per id, DLC distribution,\n"
        "         estimated bus load (worst-case stuff-bit allowance)\n"
        "decode   decode payloads into physical signal values via a DBC file\n"
        "signals  list messages/signals defined in a DBC file\n";
}

struct Options {
    std::vector<std::string> positional;
    bool json = false;
    double bitrate = 500000.0;
    long top = 10;
    long limit = -1;
};

Options parse_options(int argc, char** argv, int start) {
    Options o;
    for (int i = start; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&](const char* flag) -> std::string {
            if (i + 1 >= argc) throw std::runtime_error(std::string("missing value for ") + flag);
            return argv[++i];
        };
        if (a == "--json") o.json = true;
        else if (a == "--bitrate") o.bitrate = std::stod(next("--bitrate"));
        else if (a == "--top") o.top = std::stol(next("--top"));
        else if (a == "--limit") o.limit = std::stol(next("--limit"));
        else if (!a.empty() && a[0] == '-') throw std::runtime_error("unknown option: " + a);
        else o.positional.push_back(a);
    }
    return o;
}

int cmd_stats(const Options& o) {
    if (o.positional.size() != 1) throw std::runtime_error("stats needs exactly one <log>");
    auto frames = can::parse_candump_file(o.positional[0]);
    can::BusStats s = can::compute_stats(frames, o.bitrate);
    if (o.json) {
        std::cout << can::stats_to_json(s);
        return 0;
    }
    std::printf("Frames: %llu (data %llu, RTR %llu, error %llu, extended %llu)\n",
                (unsigned long long)s.total_frames, (unsigned long long)s.data_frames,
                (unsigned long long)s.rtr_frames, (unsigned long long)s.error_frames,
                (unsigned long long)s.extended_frames);
    std::printf("Duration: %.3f s   Payload: %llu bytes\n", s.duration,
                (unsigned long long)s.payload_bytes);
    std::printf("Estimated bus load @ %.0f bit/s: %.2f %% (%llu bits, worst-case stuffing)\n",
                s.bitrate, s.bus_load_percent, (unsigned long long)s.estimated_bits);
    std::printf("DLC distribution:");
    for (const auto& [dlc, n] : s.dlc_distribution) std::printf("  %d:%llu", dlc,
                                                                (unsigned long long)n);
    std::printf("\n\n%-12s %8s %9s %11s %11s %11s\n", "ID", "count", "rate Hz",
                "period ms", "jitter ms", "share %");
    long shown = 0;
    for (const auto& a : s.per_id) {
        if (o.top >= 0 && shown++ >= o.top) break;
        double share = s.total_frames ? 100.0 * a.count / s.total_frames : 0.0;
        std::printf("%-12s %8llu %9.2f %11.3f %11.3f %11.1f\n",
                    can::format_id(a.id, a.extended).c_str(),
                    (unsigned long long)a.count, a.rate_hz, a.period_mean * 1000.0,
                    a.period_jitter * 1000.0, share);
    }
    return 0;
}

int cmd_decode(const Options& o) {
    if (o.positional.size() != 2) throw std::runtime_error("decode needs <log> <dbc>");
    auto frames = can::parse_candump_file(o.positional[0]);
    can::Database db = can::parse_dbc_file(o.positional[1]);
    long emitted = 0;
    if (o.json) std::cout << "[\n";
    bool first = true;
    for (const auto& f : frames) {
        if (f.rtr || f.error) continue;
        const can::Message* msg = db.find(f.id, f.extended);
        if (!msg) continue;
        if (o.limit >= 0 && emitted >= o.limit) break;
        auto values = can::decode_frame(db, f);
        ++emitted;
        if (o.json) {
            std::cout << (first ? "" : ",\n") << can::decoded_frame_to_json(f, msg, values);
            first = false;
        } else {
            std::printf("(%.6f) %s %-14s", f.timestamp, can::format_id(f).c_str(),
                        msg->name.c_str());
            for (const auto& d : values)
                std::printf("  %s=%.4g%s%s", d.signal->name.c_str(), d.physical,
                            d.signal->unit.empty() ? "" : " ", d.signal->unit.c_str());
            std::printf("\n");
        }
    }
    if (o.json) std::cout << "\n]\n";
    return 0;
}

int cmd_signals(const Options& o) {
    if (o.positional.size() != 1) throw std::runtime_error("signals needs exactly one <dbc>");
    can::Database db = can::parse_dbc_file(o.positional[0]);
    if (o.json) {
        std::cout << can::signals_to_json(db);
        return 0;
    }
    for (const auto& m : db.messages) {
        std::printf("%s %-18s DLC %d  sender %s\n", can::format_id(m.id, m.extended).c_str(),
                    m.name.c_str(), m.dlc, m.sender.c_str());
        for (const auto& g : m.signals)
            std::printf("    %-18s %2d|%-2d @%d%c  x%g %+g  [%g|%g] %s\n", g.name.c_str(),
                        g.start_bit, g.length, g.big_endian ? 0 : 1,
                        g.is_signed ? '-' : '+', g.factor, g.offset, g.minimum, g.maximum,
                        g.unit.c_str());
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 2 || std::strcmp(argv[1], "--help") == 0 ||
            std::strcmp(argv[1], "-h") == 0) {
            usage();
            return argc < 2 ? 1 : 0;
        }
        if (std::strcmp(argv[1], "--version") == 0) {
            std::cout << "canalyzer 1.0.0\n";
            return 0;
        }
        std::string cmd = argv[1];
        Options o = parse_options(argc, argv, 2);
        if (cmd == "stats") return cmd_stats(o);
        if (cmd == "decode") return cmd_decode(o);
        if (cmd == "signals") return cmd_signals(o);
        std::cerr << "unknown subcommand: " << cmd << "\n";
        usage();
        return 1;
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << "\n";
        return 1;
    }
}
