// Pre-vs-Post static shadowing and normalized subcarrier shift tracker for Wi-Fi fall filtering.
#ifndef FALL_SHADOW_FILTER_HPP
#define FALL_SHADOW_FILTER_HPP

#include "csi_parser.hpp"

#include <array>
#include <cstddef>
#include <deque>
#include <mutex>
#include <vector>

namespace fall {

struct ShadowMetrics {
    bool ready = false;
    float score = 0.0f;         // 0..1 combined Pre-vs-Post static shift evidence
    float rssi_drop_db = 0.0f;  // mean(Pre RSSI) - mean(Post RSSI); positive = post is more shadowed
    float los_drop = 0.0f;      // mean(Pre LoS ratio) - mean(Post LoS ratio)
    float tone_shift = 0.0f;    // fraction of subcarriers shifted >18% between Pre and Post means
    bool pass = false;
    int pre_samples = 0;
    int post_samples = 0;
};

struct ShadowInspect {
    ShadowMetrics metrics{};
    float pre_rssi_dbm = -55.0f;
    float post_rssi_dbm = -55.0f;
    float pre_los_ratio = 0.5f;
    float post_los_ratio = 0.5f;
    size_t shape_len = 0;
    std::array<float, 54> pre_shape{};
    std::array<float, 54> post_shape{};
};

struct ShadowSeriesPoint {
    double t_s = 0.0;
    float rssi_dbm = -55.0f;
    float los_ratio = 0.5f;
    float score = 0.0f;
    float tone_shift = 0.0f;
};

class ShadowTracker {
  public:
    static constexpr size_t kShapeTones = 54;
    static constexpr float kDefaultThreshold = 0.32f;
    static constexpr double kMinSampleIntervalS = 0.04; // ~25 Hz max ingest rate
    static constexpr double kHistorySpanS = 22.0;
    static constexpr double kPreStartOffsetS = -4.0;
    static constexpr double kPreEndOffsetS = -1.5;
    static constexpr double kPostStartOffsetS = 1.8;
    static constexpr double kPostEndOffsetS = 4.3;
    static constexpr int kMinWindowSamples = 4;

    void reset();
    void pushFrame(double t_s, const CSIData &frame);

    // Evaluates Pre [t_peak - 4.0, t_peak - 1.5] vs Post [t_peak + 1.8, t_peak + 4.3].
    ShadowMetrics evaluate(double t_peak_s, float threshold = kDefaultThreshold) const;

    // Live rolling preview ending at `t_now_s` (maps synthetic peak to t_now_s - 4.5s).
    ShadowMetrics latestPreview(double t_now_s, float threshold = kDefaultThreshold) const;

    ShadowInspect inspect(double t_peak_s, float threshold = kDefaultThreshold) const;
    ShadowInspect latestInspect(double t_now_s, float threshold = kDefaultThreshold) const;
    std::vector<ShadowSeriesPoint> recentSeries(double t_now_s, double span_s = 18.0, size_t max_points = 120) const;

    double lastTime() const;

  private:
    struct Sample {
        double t_s = 0.0;
        float rssi_dbm = -55.0f;
        float los_ratio = 0.5f;
        float preview_score = 0.0f;
        float preview_tone_shift = 0.0f;
        size_t shape_len = 0;
        std::array<float, kShapeTones> norm_shape{};
    };

    ShadowInspect inspectLocked(double t_peak_s, float threshold) const;
    static float estimateRssiDbm(const CSIData &frame);
    static float computeLoSRatio(const CSIChain &chain);
    static void extractNormalizedShape(const CSIData &frame, std::array<float, kShapeTones> &out, size_t &out_len);

    mutable std::mutex mtx_;
    bool has_last_ = false;
    double last_t_ = 0.0;
    double last_preview_eval_t_ = -1e9;
    float last_preview_score_ = 0.0f;
    float last_preview_tone_ = 0.0f;
    bool has_rssi_ = false;
    float smoothed_rssi_ = -55.0f;
    std::deque<Sample> samples_;
};

} // namespace fall

#endif // FALL_SHADOW_FILTER_HPP
