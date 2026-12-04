#ifndef BREATH_HPP
#define BREATH_HPP

#include "csi_parser.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

// Bộ lọc Bandpass thời gian thực IIR (0.10 Hz - 0.55 Hz) chạy liên tục trên từng frame
class BreathBandpassFilter {
  public:
    BreathBandpassFilter();
    void reset();
    float process(float input, float dt_s);

  private:
    float prev_x_ = 0.0f;
    float y_hp_ = 0.0f;
    float y_lp1_ = 0.0f;
    float y_lp2_ = 0.0f;
    bool initialized_ = false;
};

class BreathDetector {
  public:
    static constexpr size_t kNumTones = 16;
    static constexpr size_t kMaxPairs = 3;

    explicit BreathDetector(size_t max_samples = 2400);
    void update(CSIData &frame);
    void reset();

  private:
    struct PairSample {
        uint64_t timestamp_ns = 0;
        std::array<float, kNumTones> re{};
        std::array<float, kNumTones> im{};
    };

    // Mỗi cặp ăng-ten tự giữ bộ đệm & cổng AGC độc lập (Chain 2 nhiễu không xóa oan Pair 0-1)
    struct PairState {
        std::deque<PairSample> window;
        bool has_prev_agc = false;
        uint8_t prev_agc[2]{};
        size_t pending_agc_frames = 0;
        uint64_t last_accepted_ts_ns = 0;
    };

    size_t max_samples_;
    size_t raw_tones_ = 0;
    size_t num_chains_ = 0;
    size_t active_pairs_ = 0;
    std::array<size_t, kMaxPairs> pair_c1_{{0, 0, 1}};
    std::array<size_t, kMaxPairs> pair_c2_{{1, 2, 2}};
    std::array<size_t, kNumTones> tone_indices_{};

    std::array<PairState, kMaxPairs> pair_states_{};
    uint64_t last_frame_ts_ns_ = 0;
    uint64_t settling_until_ns_ = 0;
    size_t estimate_counter_ = 0;

    BreathBandpassFilter real_time_filter_;
    std::deque<float> wave_hampel_hist_;
    size_t best_pair_idx_ = 0;
    size_t best_tone_idx_ = kNumTones / 2;
    float best_proj_cos_ = 1.0f;
    float best_proj_sin_ = 0.0f;
    float best_series_mean_re_ = 0.0f;
    float best_series_mean_im_ = 0.0f;
    float best_series_norm_ = 1.0f;
    bool has_best_projection_ = false;

    // Regime & state outputs
    bool was_in_macro_ = false;
    float presence_confidence_ = 0.0f;
    size_t sleep_qualify_counter_ = 0;

    float current_bpm_ = 0.0f;
    float current_wave_ = 0.0f;
    float current_bnr_ = 0.0f;
    float current_mod_power_ = 0.0f;
    float current_prominence_ = 0.0f;
    float current_coherence_ = 0.0f;
    float current_regularity_ = 0.0f;
    bool current_breath_valid_ = false;
    bool is_human_presence_ = false;
    bool is_sleeping_ = false;
    std::string presence_status_ = "empty_room";
    std::string sensing_regime_ = "calibrating";

    void setupGeometry(const CSIData &frame);
    void clearAllPairWindows();
    bool extractPairSample(const CSIData &frame, size_t pair_idx, PairSample &out) const;
    void runFarSenseEstimate(CSIData &frame);
    void syncOutput(CSIData &frame) const;
};

#endif
