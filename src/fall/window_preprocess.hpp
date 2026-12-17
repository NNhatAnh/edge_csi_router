// Window-exact DeFallNet V1.0 preprocessing (C++ port of the training/live Python path:
// io_router.group_validity + live_test/defallnet.preprocess_router_42_b23).
// Per-packet work (dB, group medians, AGC) is done once in makePacketRecord(); each 5 s window
// then reruns the cheap per-window steps exactly as Python does, so model inputs match training.
#ifndef FALL_WINDOW_PREPROCESS_HPP
#define FALL_WINDOW_PREPROCESS_HPP

#include "fall/stream_frontend.hpp"

#include <array>
#include <deque>
#include <string>
#include <vector>

namespace fall {

struct PacketRec {
    double t = 0.0;
    std::array<float, kGroups> level{};  // median dB of the 52 non-DC tones, (chain, block 2..3)
    std::array<float, kCols> agc{};      // float32(dB - group mean), 42 ULTRA_FLAT columns
};

void makePacketRecord(double t, const Amp &amp, PacketRec &rec);

// packets: all buffered packets of the current segment, time-ordered.
// Selects [max(segment_start, start-1), end+0.25] for validity and [start-0.15, end+0.15] for the
// window, like DeFallNetV1Engine._process. out: 500 * 42 row-major float32.
bool preprocessWindow(const std::deque<PacketRec> &packets, double segment_start, double start, double end,
                      std::vector<float> &out, std::string &reason);

}  // namespace fall

#endif
