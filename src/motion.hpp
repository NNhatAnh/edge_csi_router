#ifndef MOTION_HPP
#define MOTION_HPP

#include "csi_parser.hpp"
#include <array>
#include <cstdint>
#include <deque>
#include <string>
#include <utility>
#include <vector>

class MotionDetector {
  public:
    static constexpr size_t kMaxDopplerBins = 56;
    static constexpr size_t kFlatToneCount = 42;
    static constexpr size_t kStftNperseg100 = 64;   // 0.64 s @ 100 Hz
    static constexpr size_t kStftNperseg250 = 160;  // 0.64 s @ 250 Hz
    static constexpr size_t kStftNfft100 = 128;     // 0.78125 Hz/bin
    static constexpr size_t kStftNfft250 = 256;     // 0.9765625 Hz/bin
    static constexpr size_t kTraceCapacity = 220;   // ~17.6 s @ 0.08 s/col
    static constexpr size_t kShared100HzCapacity = 600; // 6.0 s @ 100 Hz (cho DeFallNet 5 s)

    struct SharedFrontendFrame {
        double t_sec = 0.0;
        std::array<float, kFlatToneCount> a42{};
    };

    MotionDetector();
    void update(CSIData &frame);
    void reset();
    void setSharedOrigin(uint64_t tsf_origin_us, uint64_t host_origin_ns);
    std::string getDopplerSnapshotJson(bool compact = false) const;
    uint64_t getDopplerVersion() const { return doppler_version_; }

    // Đầu ra tiền xử lý dùng chung 100 Hz (đã lọc chống aliasing 40 Hz khi packet_rate > 110 Hz)
    size_t getShared100HzWindow(double span_s, std::vector<SharedFrontendFrame> &out) const;
    void getEnergyTrace(double since_s, double span_s, std::vector<std::pair<double, float>> &out) const;
    bool isMotionGateOpen(float gate_db = 4.5f, double span_s = 5.0) const;
    double getActiveFsHz() const { return active_fs_hz_; }
    double getRawPacketRateHz() const { return last_raw_rate_hz_; }

  private:
    struct Packet42 {
        double t_sec = 0.0;
        std::array<std::array<float, 212>, 3> amp{};
        std::array<uint8_t, 3> agc{};
        bool has_rxmeta = false;
    };

    struct ToneCoord {
        int chain = 0;
        int tone = 0;
        int block = 2; // 2 or 3
        int b23_idx = 0;
    };

    struct DopplerCol {
        double t = 0.0;
        std::array<float, kMaxDopplerBins> db{};
        float f90_hz = 0.0f;
        float f90_raw_hz = 0.0f;
        float gate = 0.0f;
        float energy_db = 0.0f;
        float rms_db = 0.0f;
        float velocity_mps = 0.0f;
        float accel_mps2 = 0.0f;
    };

    // Precomputed filter SOS & Hann/FFT basis
    bool basis_ready_ = false;
    std::vector<std::array<double, 6>> sos_hp2_100_;
    std::vector<std::array<double, 6>> sos_bp_100_;
    std::vector<std::array<double, 6>> sos_hp2_250_;
    std::vector<std::array<double, 6>> sos_bp_250_;
    std::vector<std::array<double, 6>> sos_lp40_250_;
    std::array<double, kStftNperseg100> hann_100_{};
    std::array<double, kStftNperseg250> hann_250_{};
    double spec_scale_sq_100_ = 1.0;
    double spec_scale_sq_250_ = 1.0;

    // Active input geometry & carrier settings
    size_t input_chains_ = 0;
    size_t input_tones_ = 0;
    bool narrowband_ = false;
    int sticky_20mhz_block_ = -1;
    double half_lambda_ = 0.5 * (3.0e8 / 5.22e9);
    double max_frequency_hz_ = 45.0;
    size_t active_tones_ = kFlatToneCount;
    std::array<uint8_t, 3> last_valid_agc_{};
    bool usableTone(int tone) const {
        return narrowband_ ? (tone != 26 && tone != 53) : (tone % 53 != 26);
    }

    // Active STFT frequency axis (55 bins @ 250 Hz: 2.93..109.4 Hz, or 55 bins @ 100 Hz: 2.34..44.5 Hz)
    double active_fs_hz_ = 100.0;
    size_t active_nfft_ = kStftNfft100;
    size_t active_bins_ = 55;
    double last_raw_rate_hz_ = 0.0;
    std::array<double, kMaxDopplerBins> doppler_freqs_{};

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
    double last_shared_t_s_ = -1.0e18;

    // Packet buffer & calibration for 42 adaptive flat tones
    std::deque<Packet42> packets_;
    std::deque<Packet42> cal_packets_;
    bool tones_calibrated_ = false;
    bool floor_calibrated_ = false;
    double quiet_floor_db_ = -38.0;
    std::array<ToneCoord, kFlatToneCount> flat_42_{};
    std::array<int, 42> flat_pos_in_b23_{};

    // Shared 100 Hz frontend stream (cho DeFallNet / các bài toán chung luồng)
    std::deque<SharedFrontendFrame> shared_100hz_;

    // Rolling 17.6s trace buffer (for 10s heatmap + line plot + 10s peak KPIs)
    std::deque<DopplerCol> trace_cols_;
    std::deque<double> raw_low_hist_;
    uint64_t doppler_version_ = 0;
    size_t macro_enter_cols_ = 0;
    size_t macro_quiet_cols_ = 0;
    size_t floor_adapt_cols_ = 0;
    bool floor_recovery_active_ = false;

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
    float last_f90_raw_hz_ = 0.0f;
    float last_gate_ = 0.0f;
    float last_velocity_mps_ = 0.0f;
    float last_accel_mps2_ = 0.0f;
    float last_rms_db_ = 0.0f;
    size_t last_win_packets_ = 0;
    double last_win_max_gap_ms_ = 0.0;
    uint64_t rejected_windows_ = 0;
    uint64_t gap_skipped_cols_ = 0;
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
    void configureFrequencyAxis(double fs_hz);
    void calibrateTop42Tones();
    bool stepDopplerWindow();
    void updateAccelTrace();
    void updateFallback(CSIData &frame);
    void syncOutputFlags(CSIData &frame) const;
};

#endif
