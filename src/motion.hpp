#ifndef MOTION_HPP
#define MOTION_HPP

#include "csi_parser.hpp"
#include <array>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

class MotionDetector {
  public:
    static constexpr size_t kNumDopplerBins = 27;   // 3.125 .. 43.75 Hz
    static constexpr size_t kFlatToneCount = 42;
    static constexpr size_t kStftNperseg = 64;
    static constexpr size_t kTraceCapacity = 220;   // ~17.6 s @ 0.08 s/col

    MotionDetector();
    void update(CSIData &frame);
    void reset();
    void setSharedOrigin(uint64_t tsf_origin_us, uint64_t host_origin_ns);
    std::string getDopplerSnapshotJson(bool compact = false) const;
    uint64_t getDopplerVersion() const { return doppler_version_; }

  private:
    struct Packet42 {
        double t_sec = 0.0;
        std::array<std::array<float, 212>, 3> amp{};
    };

    struct ToneCoord {
        int chain = 0;
        int tone = 0;
        int block = 2; // 2 or 3
        int b23_idx = 0;
    };

    struct DopplerCol {
        double t = 0.0;
        std::array<float, kNumDopplerBins> db{};
        float f90_hz = 0.0f;
        float energy_db = 0.0f;
        float rms_db = 0.0f;
        float velocity_mps = 0.0f;
        float accel_mps2 = 0.0f;
    };

    // Precomputed STFT DFT basis & B23 mapping
    bool basis_ready_ = false;
    std::array<double, kNumDopplerBins> doppler_freqs_{};
    std::array<std::array<double, kStftNperseg>, kNumDopplerBins> cos_dft_{};
    std::array<std::array<double, kStftNperseg>, kNumDopplerBins> sin_dft_{};
    double spec_scale_sq_ = 1.0;

    // Timestamp unwrapping
    bool has_shared_origin_ = false;
    uint64_t shared_tsf_origin_us_ = 0;
    uint64_t shared_host_origin_ns_ = 0;
    bool has_time_origin_ = false;
    uint64_t tsf_origin_us_ = 0;
    uint64_t last_tsf_us_ = 0;
    uint64_t last_host_ns_ = 0;
    double time_shift_s_ = 0.0;
    double latest_t_s_ = 0.0;
    double next_start_s_ = 0.0;
    bool has_next_start_ = false;
    double last_col_t_s_ = -1.0e18;

    // Packet buffer & calibration for 42 adaptive flat tones
    std::deque<Packet42> packets_;
    std::deque<Packet42> cal_packets_;
    bool tones_calibrated_ = false;
    bool floor_calibrated_ = false;
    double quiet_floor_db_ = -38.0;
    std::array<ToneCoord, kFlatToneCount> flat_42_{};
    std::array<int, 42> flat_pos_in_b23_{};

    // Rolling 17.6s trace buffer (for 10s heatmap + line plot + 10s peak KPIs)
    std::deque<DopplerCol> trace_cols_;
    uint64_t doppler_version_ = 0;
    size_t macro_enter_cols_ = 0;
    size_t macro_quiet_cols_ = 0;

    // Output states
    bool motion_calibrated_ = false;
    bool calibration_sample_stable_ = false;
    bool presence_detected_ = false;
    bool doppler_ready_ = false;
    size_t motion_window_samples_ = 0;
    float last_motion_score_ = 0.0f;
    float last_doppler_score_ = 0.0f;
    float last_energy_db_ = 0.0f;
    float last_f90_hz_ = 0.0f;
    float last_velocity_mps_ = 0.0f;
    float last_accel_mps2_ = 0.0f;
    float last_rms_db_ = 0.0f;
    float motion_threshold_high_ = 0.22f; // tương ứng 5.5 dB / 25.0 dB
    float motion_threshold_low_ = 0.12f;  // tương ứng 3.0 dB / 25.0 dB

    // Fallback (khi client không ở 80 MHz / 3 chains / 212 tone)
    std::vector<std::vector<float>> fb_prev_chains_;
    std::deque<float> fb_decorr_win_;
    std::deque<float> fb_cal_win_;
    uint8_t fb_anchor_agc_[3]{};
    bool fb_has_agc_ = false;
    size_t fb_high_streak_ = 0;
    size_t fb_low_streak_ = 0;

    void initBasis();
    void calibrateTop42Tones();
    bool stepDopplerWindow();
    void updateAccelTrace();
    void updateFallback(CSIData &frame);
    void syncOutputFlags(CSIData &frame) const;
};

#endif
