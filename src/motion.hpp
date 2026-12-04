#ifndef MOTION_HPP
#define MOTION_HPP

#include "csi_parser.hpp"
#include <array>
#include <cstdint>
#include <deque>
#include <vector>

class MotionDetector {
  public:
    static constexpr size_t kDopplerTones = 16;

    void update(CSIData &frame);
    void reset();

  private:
    struct ConjSample {
        uint64_t timestamp_ns = 0;
        std::array<float, kDopplerTones> re{};
        std::array<float, kDopplerTones> im{};
    };

    std::vector<std::vector<float>> previous_chains_;
    std::vector<std::vector<float>> pending_last_chains_;
    uint8_t anchor_agc_[3]{};
    uint8_t pending_last_agc_[3]{};
    bool has_anchor_agc_ = false;
    size_t pending_agc_frames_ = 0;

    // Cửa sổ làm mượt phi tuyến (Median + Hampel anti-spike)
    std::deque<float> raw_decorr_window_;
    std::deque<float> calibration_candidate_;
    size_t high_motion_streak_ = 0;
    size_t low_motion_frames_ = 0;
    float last_motion_score_ = 0.0f;
    float motion_threshold_high_ = 0.0f;
    float motion_threshold_low_ = 0.0f;
    bool motion_calibrated_ = false;
    bool calibration_sample_stable_ = false;
    bool presence_detected_ = false;
    size_t calibration_disruption_streak_ = 0;

    // Dynamic Leaky Baseline Tracking
    float baseline_mean_ = 0.0f;
    float baseline_deviation_ = 0.0f;
    size_t quiet_frames_ = 0;

    // Nhánh Vĩ mô dùng dịch chuyển Doppler (STFT trên tích liên hợp chuẩn hóa RMS của Pair 0-1)
    std::deque<ConjSample> doppler_window_;
    std::deque<float> doppler_median_hist_;
    uint64_t last_doppler_ts_ns_ = 0;
    size_t doppler_eval_counter_ = 0;
    float last_doppler_score_ = 0.0f;
    float last_doppler_hz_ = 0.0f;
    float last_doppler_vel_ = 0.0f;

    void resetCalibration();
    void resetDoppler();
    void updateDoppler(const CSIData &frame);
    void syncOutputFlags(CSIData &frame) const;
};

#endif
