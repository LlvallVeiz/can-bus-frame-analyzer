#pragma once
#include <cstdint>
#include <map>
#include <vector>
#include "can/frame.hpp"

namespace can {

// Estimated on-wire bit count of one frame, including interframe space and
// a worst-case stuff-bit allowance (see docs/DESIGN.md). This is an
// approximation: real stuffing depends on the actual bit pattern.
int frame_bits(const Frame& f);

struct IdStats {
    std::uint32_t id = 0;
    bool extended = false;
    std::uint64_t count = 0;
    std::uint64_t rtr_count = 0;
    double first = 0.0, last = 0.0;
    double period_mean = 0.0;    // seconds between consecutive frames
    double period_jitter = 0.0;  // population std-dev of the period
    double period_min = 0.0, period_max = 0.0;
    double rate_hz = 0.0;        // count / capture duration
    std::uint64_t bits = 0;      // estimated on-wire bits (frame_bits sum)
};

struct LoadBin {
    double start = 0.0;      // seconds relative to first frame
    double width = 0.0;
    std::uint64_t frames = 0;
    double load_percent = 0.0;
};

struct BusStats {
    std::uint64_t total_frames = 0;
    std::uint64_t data_frames = 0;
    std::uint64_t rtr_frames = 0;
    std::uint64_t error_frames = 0;
    std::uint64_t extended_frames = 0;
    double duration = 0.0;          // last - first timestamp (s)
    std::uint64_t payload_bytes = 0;
    std::uint64_t estimated_bits = 0;
    double bitrate = 500000.0;
    double bus_load_percent = 0.0;  // estimated_bits / (duration * bitrate)
    std::map<int, std::uint64_t> dlc_distribution;
    std::vector<IdStats> per_id;    // sorted by count desc, then id asc
    std::vector<LoadBin> timeline;  // bus load in equal-width bins
};

BusStats compute_stats(const std::vector<Frame>& frames, double bitrate,
                       int timeline_bins = 20);

}  // namespace can
