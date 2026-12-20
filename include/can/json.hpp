#pragma once
#include <string>
#include "can/dbc.hpp"
#include "can/decode.hpp"
#include "can/frame.hpp"
#include "can/stats.hpp"

namespace can {

// Minimal hand-rolled JSON emitters (no third-party dependency).
std::string json_escape(const std::string& s);
std::string stats_to_json(const BusStats& s);
std::string signals_to_json(const Database& db);
std::string decoded_frame_to_json(const Frame& f, const Message* msg,
                                  const std::vector<struct DecodedSignal>& values);

}  // namespace can
