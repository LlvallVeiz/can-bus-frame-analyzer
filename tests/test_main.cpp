// Hand-checkable unit tests: every expected value below can be verified
// with pencil and paper from the bytes shown next to it.
#include <cmath>
#include <cstdio>
#include <sstream>
#include <stdexcept>
#include <string>
#include "can/candump.hpp"
#include "can/dbc.hpp"
#include "can/decode.hpp"
#include "can/json.hpp"
#include "can/stats.hpp"

static int g_checks = 0, g_failures = 0;
#define CHECK(cond)                                                        \
    do {                                                                   \
        ++g_checks;                                                        \
        if (!(cond)) {                                                     \
            ++g_failures;                                                  \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);    \
        }                                                                  \
    } while (0)
#define CHECK_NEAR(a, b, eps) CHECK(std::fabs((a) - (b)) < (eps))
#define CHECK_THROWS(expr)                                                 \
    do {                                                                   \
        ++g_checks;                                                        \
        bool threw_ = false;                                               \
        try { expr; } catch (const std::exception&) { threw_ = true; }     \
        if (!threw_) {                                                     \
            ++g_failures;                                                  \
            std::printf("FAIL %s:%d  expected throw: %s\n", __FILE__,      \
                        __LINE__, #expr);                                  \
        }                                                                  \
    } while (0)

using namespace can;

static void test_candump() {
    Frame f;
    CHECK(parse_candump_line("(1700000000.123456) can0 100#DEADBEEF", f));
    CHECK_NEAR(f.timestamp, 1700000000.123456, 1e-6);
    CHECK(f.interface == "can0" && f.id == 0x100 && !f.extended && !f.rtr);
    CHECK(f.data.size() == 4 && f.data[0] == 0xDE && f.data[3] == 0xEF);

    CHECK(parse_candump_line("(1.0) can1 18FEF100#0102", f));  // extended
    CHECK(f.extended && f.id == 0x18FEF100u && f.data.size() == 2);

    CHECK(parse_candump_line("(1.0) can0 123#R", f));          // RTR, no DLC
    CHECK(f.rtr && f.rtr_dlc == 0 && f.data.empty());
    CHECK(parse_candump_line("(1.0) can0 123#R8", f));         // RTR with DLC
    CHECK(f.rtr && f.rtr_dlc == 8);

    CHECK(parse_candump_line("(1.0) can0 20000080#0000000000000000", f));
    CHECK(f.error && f.id == 0x80u);

    CHECK(parse_candump_line("can0 7FF#", f));                  // no ts, empty data
    CHECK(f.id == 0x7FF && f.data.empty() && f.timestamp == 0.0);

    CHECK(!parse_candump_line("", f));                         // blank
    CHECK(!parse_candump_line("# comment", f));                // comment

    CHECK_THROWS(parse_candump_line("(1.0) can0 100#XYZ", f));       // bad hex
    CHECK_THROWS(parse_candump_line("(1.0) can0 100#ABC", f));       // odd hex
    CHECK_THROWS(parse_candump_line("(1.0) can0 100#001122334455667788", f));  // 9 B
    CHECK_THROWS(parse_candump_line("(1.0) can0 800#00", f));  // std id > 0x7FF
    CHECK_THROWS(parse_candump_line("(1.0) can0 100", f));          // no '#'
    CHECK_THROWS(parse_candump_line("(abc) can0 100#00", f));        // bad ts

    std::istringstream log("(0.0) can0 100#00\n\n# c\n(0.1) can0 100#01\n");
    auto frames = parse_candump(log);
    CHECK(frames.size() == 2);
    std::istringstream bad("(0.0) can0 100#00\nbogus line here\n");
    CHECK_THROWS(parse_candump(bad));
}

static const char* kDbc = R"(
VERSION ""
BU_: ECU CLUSTER
BO_ 256 EngineData: 8 ECU
 SG_ EngineSpeed : 0|16@1+ (0.25,0) [0|8000] "rpm" CLUSTER
 SG_ EngineTemp : 16|8@1+ (1,-40) [-40|215] "degC" CLUSTER
 SG_ IntakeTemp : 24|8@1- (1,0) [-40|80] "degC" CLUSTER
BO_ 512 VehicleDynamics: 8 ECU
 SG_ SteeringAngle : 23|16@0- (0.1,0) [-540|540] "deg" CLUSTER
 SG_ Raw12 : 7|12@0+ (1,0) [0|4095] "" CLUSTER
BO_ 2566844672 DiagStatus: 8 ECU
 SG_ Uptime : 0|16@1+ (1,0) [0|65535] "s" CLUSTER
VAL_ 256 Gear 0 "P" 1 "D" ;
)";

static void test_dbc() {
    std::istringstream in(kDbc);
    Database db = parse_dbc(in);
    CHECK(db.messages.size() == 3);
    const Message* eng = db.find(0x100, false);
    CHECK(eng && eng->name == "EngineData" && eng->dlc == 8 && eng->sender == "ECU");
    CHECK(eng && eng->signals.size() == 3);
    const Signal& rpm = eng->signals[0];
    CHECK(rpm.start_bit == 0 && rpm.length == 16 && !rpm.big_endian && !rpm.is_signed);
    CHECK_NEAR(rpm.factor, 0.25, 1e-12);
    CHECK(rpm.unit == "rpm");
    const Message* diag = db.find(0x18FEF100u, true);  // 0x80000000 flag stripped
    CHECK(diag && diag->extended && diag->name == "DiagStatus");
    CHECK(db.find(0x999, false) == nullptr);

    std::istringstream bad1("SG_ X : 0|8@1+ (1,0) [0|255] \"\" ECU\n");
    CHECK_THROWS(parse_dbc(bad1));  // SG_ before BO_
    std::istringstream bad2("BO_ 1 M: 8 ECU\n SG_ X : nope\n");
    CHECK_THROWS(parse_dbc(bad2));  // malformed SG_
}

static void test_decode() {
    std::istringstream in(kDbc);
    Database db = parse_dbc(in);
    const Message* eng = db.find(0x100, false);

    // Intel 16-bit: bytes 40 1F -> raw 0x1F40 = 8000 -> 8000*0.25 = 2000 rpm.
    // EngineTemp byte 0x82 = 130 -> 130-40 = 90 degC.
    // IntakeTemp byte 0xF6 = -10 signed -> -10 degC.
    std::vector<std::uint8_t> payload = {0x40, 0x1F, 0x82, 0xF6, 0, 0, 0, 0};
    auto rpm = decode_signal(eng->signals[0], payload);
    CHECK(rpm.raw == 8000);
    CHECK_NEAR(rpm.physical, 2000.0, 1e-9);
    CHECK(rpm.in_range);
    CHECK_NEAR(decode_signal(eng->signals[1], payload).physical, 90.0, 1e-9);
    auto intake = decode_signal(eng->signals[2], payload);
    CHECK(intake.raw == -10);
    CHECK_NEAR(intake.physical, -10.0, 1e-9);

    // Out-of-range flag: raw 0xFFFF*0.25 = 16383.75 rpm > 8000 max.
    std::vector<std::uint8_t> hot = {0xFF, 0xFF, 0, 0, 0, 0, 0, 0};
    CHECK(!decode_signal(eng->signals[0], hot).in_range);

    const Message* dyn = db.find(0x200, false);
    // Motorola signed 16-bit at 23|16: bytes 2..3 = FF 9C -> raw 0xFF9C
    // = -100 -> -100*0.1 = -10.0 deg.
    std::vector<std::uint8_t> steer = {0, 0, 0xFF, 0x9C, 0, 0, 0, 0};
    auto sa = decode_signal(dyn->signals[0], steer);
    CHECK(sa.raw == -100);
    CHECK_NEAR(sa.physical, -10.0, 1e-9);
    // Motorola 12-bit at 7|12: bytes AB C0 -> 0xABC = 2748.
    std::vector<std::uint8_t> raw12 = {0xAB, 0xC0, 0, 0, 0, 0, 0, 0};
    CHECK(extract_raw(dyn->signals[1], raw12) == 0xABC);

    // Signal that does not fit the payload must throw, not read past it.
    std::vector<std::uint8_t> shorty = {0x40};
    CHECK_THROWS(extract_raw(eng->signals[0], shorty));

    // decode_frame: unknown id / RTR decode to nothing.
    Frame f; f.id = 0x100; f.data = payload;
    CHECK(decode_frame(db, f).size() == 3);
    f.id = 0x777;
    CHECK(decode_frame(db, f).empty());
    f.id = 0x100; f.rtr = true;
    CHECK(decode_frame(db, f).empty());
}

static Frame mk(double t, std::uint32_t id, int dlc, bool ext = false) {
    Frame f; f.timestamp = t; f.id = id; f.extended = ext;
    f.data.assign(dlc, 0xAA);
    return f;
}

static void test_stats() {
    // Hand-computed frame bit counts (base + worst-case stuff allowance):
    // std 8B: 47+64=111, stuff floor((34+64-1)/4)=24 -> 135
    CHECK(frame_bits(mk(0, 0x100, 8)) == 135);
    // std 0B: 47, stuff floor(33/4)=8 -> 55
    CHECK(frame_bits(mk(0, 0x100, 0)) == 55);
    // ext 8B: 67+64=131, stuff floor((54+64-1)/4)=29 -> 160
    CHECK(frame_bits(mk(0, 0x18FEF100u, 8, true)) == 160);
    Frame rtr = mk(0, 0x100, 0); rtr.rtr = true; rtr.rtr_dlc = 8;
    CHECK(frame_bits(rtr) == 55);  // RTR has no data field
    Frame err = mk(0, 0x80, 8); err.error = true;
    CHECK(frame_bits(err) == 0);

    // Known log: id 0x100 at t=0, 0.1, 0.3 (periods 0.1, 0.2 ->
    // mean 0.15, population jitter 0.05); id 0x200 once at t=0.3.
    std::vector<Frame> frames = {mk(0.0, 0x100, 8), mk(0.1, 0x100, 8),
                                 mk(0.3, 0x100, 4), mk(0.3, 0x200, 8)};
    BusStats s = compute_stats(frames, 500000.0);
    CHECK(s.total_frames == 4 && s.data_frames == 4);
    CHECK_NEAR(s.duration, 0.3, 1e-12);
    CHECK(s.payload_bytes == 28);
    CHECK(s.dlc_distribution[8] == 3 && s.dlc_distribution[4] == 1);
    CHECK(s.per_id.size() == 2 && s.per_id[0].id == 0x100);  // top talker first
    CHECK(s.per_id[0].count == 3);
    CHECK_NEAR(s.per_id[0].period_mean, 0.15, 1e-12);
    CHECK_NEAR(s.per_id[0].period_jitter, 0.05, 1e-12);
    CHECK_NEAR(s.per_id[0].period_min, 0.1, 1e-12);
    CHECK_NEAR(s.per_id[0].period_max, 0.2, 1e-12);
    CHECK_NEAR(s.per_id[0].rate_hz, 10.0, 1e-9);  // 3 frames / 0.3 s
    // bits: 135 + 135 + (47+32 + floor(65/4)=16 -> 95) + 135 = 500
    CHECK(s.estimated_bits == 500);
    // load = 500 / (0.3 * 500000) = 0.3333...%
    CHECK_NEAR(s.bus_load_percent, 100.0 * 500.0 / 150000.0, 1e-9);
    CHECK(s.timeline.size() == 20);

    BusStats empty = compute_stats({}, 500000.0);
    CHECK(empty.total_frames == 0 && empty.bus_load_percent == 0.0);
}

static void test_json() {
    CHECK(json_escape("a\"b\\c") == "a\\\"b\\\\c");
    std::vector<Frame> frames = {mk(0.0, 0x100, 8), mk(1.0, 0x100, 8)};
    std::string j = stats_to_json(compute_stats(frames, 500000.0));
    CHECK(j.find("\"total_frames\": 2") != std::string::npos);
    CHECK(j.find("\"id\": \"0x100\"") != std::string::npos);
    std::istringstream in(kDbc);
    std::string sj = signals_to_json(parse_dbc(in));
    CHECK(sj.find("\"name\": \"EngineSpeed\"") != std::string::npos);
    CHECK(sj.find("\"byte_order\": \"motorola\"") != std::string::npos);
}

int main() {
    test_candump();
    test_dbc();
    test_decode();
    test_stats();
    test_json();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
