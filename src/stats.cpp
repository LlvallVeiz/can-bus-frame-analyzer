#include "can/stats.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

namespace can {

// Classic CAN frame layout (ISO 11898-1), excluding stuff bits:
//   standard data frame: 47 + 8*DLC bits (SOF, arbitration, control, data,
//                        CRC+delimiter, ACK, EOF, interframe space)
//   extended data frame: 67 + 8*DLC bits (extra 18 id bits + SRR + r1)
//   RTR frames carry no data field: 47 / 67 bits.
// Stuff bits can only occur from SOF through the CRC sequence
// (34 + 8*DLC stuffable bits standard, 54 + 8*DLC extended). We add the
// worst-case allowance floor((stuffable - 1) / 4): a stuff bit is forced
// after 5 equal bits, so this bounds the true count. The result is an
// upper-bound estimate, documented as such wherever it is reported.
int frame_bits(const Frame& f) {
    if (f.error) return 0;  // error frames are counted, not load-estimated
    int dlc = f.rtr ? 0 : static_cast<int>(f.data.size());
    int base = (f.extended ? 67 : 47) + 8 * dlc;
    int stuffable = (f.extended ? 54 : 34) + 8 * dlc;
    return base + (stuffable - 1) / 4;
}

BusStats compute_stats(const std::vector<Frame>& frames, double bitrate,
                       int timeline_bins) {
    BusStats s;
    s.bitrate = bitrate;
    s.total_frames = frames.size();
    if (frames.empty()) return s;

    double t0 = frames.front().timestamp, t1 = frames.front().timestamp;
    for (const auto& f : frames) {
        t0 = std::min(t0, f.timestamp);
        t1 = std::max(t1, f.timestamp);
    }
    s.duration = t1 - t0;

    struct Acc {
        IdStats st;
        std::vector<double> periods;
        double prev = 0.0;
        bool have_prev = false;
    };
    std::map<std::pair<std::uint32_t, bool>, Acc> acc;

    for (const auto& f : frames) {
        if (f.error) ++s.error_frames;
        else if (f.rtr) ++s.rtr_frames;
        else ++s.data_frames;
        if (f.extended) ++s.extended_frames;
        s.payload_bytes += f.data.size();
        s.dlc_distribution[f.dlc()]++;
        int bits = frame_bits(f);
        s.estimated_bits += static_cast<std::uint64_t>(bits);

        Acc& a = acc[{f.id, f.extended}];
        a.st.id = f.id;
        a.st.extended = f.extended;
        if (a.st.count == 0) a.st.first = f.timestamp;
        a.st.last = f.timestamp;
        ++a.st.count;
        if (f.rtr) ++a.st.rtr_count;
        a.st.bits += static_cast<std::uint64_t>(bits);
        if (a.have_prev) a.periods.push_back(f.timestamp - a.prev);
        a.prev = f.timestamp;
        a.have_prev = true;
    }

    for (auto& [key, a] : acc) {
        (void)key;
        if (!a.periods.empty()) {
            double sum = 0.0;
            a.st.period_min = a.st.period_max = a.periods.front();
            for (double p : a.periods) {
                sum += p;
                a.st.period_min = std::min(a.st.period_min, p);
                a.st.period_max = std::max(a.st.period_max, p);
            }
            a.st.period_mean = sum / static_cast<double>(a.periods.size());
            double var = 0.0;
            for (double p : a.periods) var += (p - a.st.period_mean) * (p - a.st.period_mean);
            a.st.period_jitter = std::sqrt(var / static_cast<double>(a.periods.size()));
        }
        a.st.rate_hz = s.duration > 0 ? a.st.count / s.duration : 0.0;
        s.per_id.push_back(a.st);
    }
    std::sort(s.per_id.begin(), s.per_id.end(), [](const IdStats& x, const IdStats& y) {
        if (x.count != y.count) return x.count > y.count;
        return x.id < y.id;
    });

    if (s.duration > 0 && bitrate > 0)
        s.bus_load_percent = 100.0 * static_cast<double>(s.estimated_bits) /
                             (s.duration * bitrate);

    if (timeline_bins > 0 && s.duration > 0) {
        double width = s.duration / timeline_bins;
        s.timeline.assign(timeline_bins, LoadBin{});
        std::vector<std::uint64_t> bin_bits(timeline_bins, 0);
        for (int i = 0; i < timeline_bins; ++i) {
            s.timeline[i].start = i * width;
            s.timeline[i].width = width;
        }
        for (const auto& f : frames) {
            int idx = static_cast<int>((f.timestamp - t0) / width);
            idx = std::min(idx, timeline_bins - 1);
            ++s.timeline[idx].frames;
            bin_bits[idx] += static_cast<std::uint64_t>(frame_bits(f));
        }
        for (int i = 0; i < timeline_bins; ++i)
            s.timeline[i].load_percent =
                100.0 * static_cast<double>(bin_bits[i]) / (width * bitrate);
    }
    return s;
}

}  // namespace can
