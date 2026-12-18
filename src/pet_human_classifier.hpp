#ifndef PET_HUMAN_CLASSIFIER_HPP
#define PET_HUMAN_CLASSIFIER_HPP

#include "csi_parser.hpp"
#include <array>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

/**
 * Classifies moving targets as "human" vs "pet" using hardware-grounded CSI proxies:
 * 1. Body shadowing (RSSI & LoS ratio drop relative to quiet baseline)
 * 2. Scattering extent (complex CSI-ratio |H_d|/|H_s| radius + affected tone fraction)
 * 3. Doppler kinematics (spectral spread across STFT bins + motion duration + acceleration spikes)
 * 4. Optional Multi-TX elevation fusion (comparing high vs low link excitation)
 */
class PetHumanClassifier {
  public:
    struct MultiTxInput {
        std::string role = "auto"; // "auto" | "high" | "low"
        bool live = false;
        bool motion_calibrated = false;
        bool moving = false;
        float energy_db = 0.0f;
        float human_confidence = 0.0f;
        float rssi_drop_db = 0.0f;
        float affected_tone_ratio = 0.0f;
    };

    struct MultiTxResult {
        std::string target_class = "none"; // "none" | "human" | "pet" | "uncertain"
        float human_confidence = 0.0f;
        float pet_confidence = 0.0f;
        float high_low_ratio = 0.0f;
    };

    PetHumanClassifier();
    void reset();

    /**
     * Extracts scattering/shadowing features and updates target classification on frame.
     * Should be called after MotionDetector, DistanceEstimator, and LinkStabilityEstimator.
     */
    void update(CSIData &frame, float spectral_spread);

    static MultiTxResult fuseMultiTx(const std::vector<MultiTxInput> &inputs);

  private:
    static constexpr size_t kRatioTones = 24;
    static constexpr size_t kRatioWindow = 32;
    static constexpr double kPeakHoldSec = 1.5;

    struct RatioSample {
        double t_sec = 0.0;
        std::array<float, kRatioTones> re{};
        std::array<float, kRatioTones> im{};
        std::array<uint8_t, kRatioTones> valid{};
    };

    struct MetricPoint {
        double t_sec = 0.0;
        float rssi_drop = 0.0f;
        float los_drop = 0.0f;
        float affected_ratio = 0.0f;
        float accel_abs = 0.0f;
    };

    bool has_time_origin_ = false;
    uint64_t origin_ns_ = 0;

    // Quiet baselines (updated slowly only while room is calm)
    bool quiet_initialized_ = false;
    float quiet_rssi_ema_ = -50.0f;
    float quiet_los_ema_ = 0.5f;
    float quiet_scatter_ema_ = 0.03f;
    size_t quiet_streak_ = 0;
    std::vector<float> quiet_norm_amps_;

    // Rolling windows for CSI ratio scatter & shadowing peaks
    std::deque<RatioSample> ratio_win_;
    std::deque<MetricPoint> metric_win_;

    // Motion episode tracking & output smoothing
    bool was_moving_ = false;
    double motion_start_t_ = 0.0;
    float ema_human_prob_ = 0.5f;
    bool has_ema_prob_ = false;
    std::string active_class_ = "none";

    float last_scatter_ = 0.0f;
    float last_affected_ratio_ = 0.0f;
    float last_rssi_drop_ = 0.0f;
    float last_los_drop_ = 0.0f;

    static void collectActiveTones(const CSIData &frame, std::vector<size_t> &indices);
    float computeCsiRatioScatter(const CSIData &frame, double t_sec, const std::vector<size_t> &active_idx);
    float computeAffectedToneRatio(const CSIData &frame, const std::vector<size_t> &active_idx, bool update_quiet);
    void syncQuietOutputs(CSIData &frame, float spectral_spread) const;
};

#endif // PET_HUMAN_CLASSIFIER_HPP
