// DeFallNet V1.0 physical features (C++ port of Phat_hien_te_nga/src/defall_features.py and
// src/defall_v1_features.py). Input: one (500 x 42) 100 Hz dB window.
#ifndef FALL_DEFALL_FEATURES_HPP
#define FALL_DEFALL_FEATURES_HPP

#include <array>
#include <vector>

namespace fall {

constexpr int kFrames = 90;
constexpr int kLags = 24;
constexpr int kRawLags = 16;
constexpr int kSegLen = 51;
constexpr int kScalarDim = 22;

struct FeatureAux {
    std::array<std::array<double, kRawLags>, kLags> acf_interp{};  // (24, 16)
    std::array<std::array<double, 7>, 3> sg_head{};
    std::array<std::array<double, 7>, 3> sg_tail{};
};

struct WindowFeatures {
    std::vector<float> acf_2d;   // 2 * 24 * 90 (channel, lag, frame)
    std::vector<float> kin_1d;   // 5 * 90 (v, a, log_e_rel, acf_depth, log_e_abs)
    std::array<float, 8> w_stats{};
    std::array<float, 12> ctx{};
    float coh_peak = 0.0f;
};

// window: 500 * 42 row-major float (same values as the float32 window in Python)
void extractWindowFeatures(const std::vector<float> &window, const FeatureAux &aux, WindowFeatures &out,
                           double carrier_hz = 5.2e9);

// 10 DTW + morphology scalars for one template set (3 x 51).
std::array<float, 10> base10Features(const std::vector<float> &kin_1d,
                                     const std::array<std::array<float, kSegLen>, 3> &templates);

}  // namespace fall

#endif
