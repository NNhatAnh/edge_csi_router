#include "motion.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <numeric>

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr size_t kMotionWindowSize = 21; // Cửa sổ trung vị lẻ (~0.24s @ 85Hz) triệt sạch gai 1-4 gói đơn lẻ
constexpr size_t kStableCandidateSize = 40;
constexpr size_t kHighMotionStreakToTrigger = 4;
constexpr size_t kLowMotionFramesToClear = 25;
constexpr size_t kMaxAgcGlitchFrames = 5;
constexpr int kMaxAllowedAgcStep = 2;
constexpr float kMinimumBaselineDeviation = 2.0e-3f;
constexpr float kMaximumStableMotionScore = 0.35f;
constexpr float kMaximumStableScoreDeviation = 0.035f;
constexpr float kMaximumStableScoreStep = 0.05f;
constexpr size_t kMaxDisruptionStreakToClear = 6;

// Cấu hình Doppler Vĩ mô (STFT |f| trong dải [3..38] Hz, bỏ qua DC và nhịp thở < 2 Hz)
constexpr uint64_t kDopplerWindowMaxNs = 650000000ULL; // 0.65s
constexpr uint64_t kDopplerMinDurNs = 420000000ULL;    // 0.42s tối thiểu
constexpr size_t kDopplerMinSamples = 20;
constexpr size_t kDopplerMaxSamples = 64;
constexpr size_t kDopplerGridLen = 48;
constexpr double kDopplerFsHz = 80.0;
constexpr size_t kDopplerEvalInterval = 5;
constexpr float kWaveLength5GHz = 0.0577f; // ~5.2 GHz

bool isBadAgcFrame(const CSIData &frame) {
    const uint8_t a0 = frame.agc_indices[0];
    const uint8_t a1 = frame.agc_indices[1];
    const uint8_t a2 = frame.agc_indices[2];
    return (a0 == 0 && a1 == 0 && a2 == 0) ||
           (a0 == 64 && a1 == 64 && a2 == 64);
}

int maxAgcDeltaPair01(const uint8_t a[3], const uint8_t b[3]) {
    const int d0 = std::abs(static_cast<int>(a[0]) - static_cast<int>(b[0]));
    const int d1 = std::abs(static_cast<int>(a[1]) - static_cast<int>(b[1]));
    return std::max(d0, d1);
}

bool sameChainGeometry(const std::vector<std::vector<float>> &prev,
                       const CSIData &frame) {
    if (prev.size() != frame.chains.size())
        return false;
    for (size_t ch = 0; ch < frame.chains.size(); ++ch) {
        if (frame.chains[ch].amplitudes.size() != prev[ch].size() ||
            frame.chains[ch].amplitudes.empty()) {
            return false;
        }
    }
    return true;
}

float computeMedianValue(std::vector<float> vals) {
    if (vals.empty())
        return 0.0f;
    const size_t mid = vals.size() / 2;
    std::nth_element(vals.begin(), vals.begin() + mid, vals.end());
    return vals[mid];
}

float computeNormalizedMotionScore(const std::vector<std::vector<float>> &prev_chains,
                                   const CSIData &frame) {
    // Ưu tiên 2 chain mạnh ổn định (0, 1); vẫn hỗ trợ <= 2 chains bình thường
    const size_t active_chains = std::min<size_t>(frame.chains.size(), 2);
    float sum_decorr = 0.0f;
    size_t valid_chains = 0;
    std::vector<float> all_diffs;
    all_diffs.reserve(active_chains * frame.tonesPerChain());

    for (size_t ch = 0; ch < active_chains; ++ch) {
        const auto &curr = frame.chains[ch].amplitudes;
        const auto &prev = prev_chains[ch];
        const size_t n = curr.size();
        if (n == 0)
            continue;

        const float mean_x = std::accumulate(curr.begin(), curr.end(), 0.0f) / static_cast<float>(n);
        const float mean_y = std::accumulate(prev.begin(), prev.end(), 0.0f) / static_cast<float>(n);
        const float safe_mx = std::max(mean_x, 1.0f);
        const float safe_my = std::max(mean_y, 1.0f);

        float num = 0.0f;
        float den_x = 0.0f;
        float den_y = 0.0f;

        for (size_t i = 0; i < n; ++i) {
            const float dx = curr[i] - mean_x;
            const float dy = prev[i] - mean_y;
            num += dx * dy;
            den_x += dx * dx;
            den_y += dy * dy;

            const float xn = curr[i] / safe_mx;
            const float yn = prev[i] / safe_my;
            const float base = std::max({xn, yn, 0.25f});
            const float d = std::abs(xn - yn) / base;
            all_diffs.push_back(std::clamp(d, 0.0f, 1.0f));
        }

        float correlation = 1.0f;
        if (den_x > 1.0e-9f && den_y > 1.0e-9f) {
            correlation = num / std::sqrt(den_x * den_y);
            correlation = std::clamp(correlation, -1.0f, 1.0f);
        }

        const float chain_decorr = std::clamp(1.0f - correlation, 0.0f, 1.0f);
        sum_decorr += chain_decorr;
        ++valid_chains;
    }

    const float avg_decorr =
        (valid_chains > 0) ? (sum_decorr / static_cast<float>(valid_chains)) : 0.0f;

    // Dùng phân vị vi sai 20% thay vì top 10% cực đoan để tránh 1 vài tone rìa gây gai
    float trimmed_diff = 0.0f;
    if (!all_diffs.empty()) {
        const size_t top_k = std::max<size_t>(5, all_diffs.size() / 5);
        std::nth_element(all_diffs.begin(), all_diffs.begin() + top_k,
                         all_diffs.end(), std::greater<float>());
        trimmed_diff = std::accumulate(all_diffs.begin(), all_diffs.begin() + top_k, 0.0f) /
                       static_cast<float>(top_k);
        trimmed_diff = std::clamp(trimmed_diff, 0.0f, 1.0f);
    }

    return std::clamp(0.75f * avg_decorr + 0.25f * trimmed_diff, 0.0f, 1.0f);
}
} // namespace

void MotionDetector::reset() {
    previous_chains_.clear();
    pending_last_chains_.clear();
    has_anchor_agc_ = false;
    pending_agc_frames_ = 0;
    raw_decorr_window_.clear();
    resetCalibration();
    resetDoppler();
}

void MotionDetector::resetDoppler() {
    doppler_window_.clear();
    doppler_median_hist_.clear();
    last_doppler_ts_ns_ = 0;
    doppler_eval_counter_ = 0;
    last_doppler_score_ = 0.0f;
    last_doppler_hz_ = 0.0f;
    last_doppler_vel_ = 0.0f;
}

void MotionDetector::resetCalibration() {
    calibration_candidate_.clear();
    calibration_disruption_streak_ = 0;
    high_motion_streak_ = 0;
    low_motion_frames_ = 0;
    last_motion_score_ = 0.0f;
    motion_threshold_high_ = 0.0f;
    motion_threshold_low_ = 0.0f;
    motion_calibrated_ = false;
    calibration_sample_stable_ = false;
    presence_detected_ = false;
    baseline_mean_ = 0.0f;
    baseline_deviation_ = 0.0f;
    quiet_frames_ = 0;
}

void MotionDetector::syncOutputFlags(CSIData &frame) const {
    frame.motion_window_samples = raw_decorr_window_.size();
    frame.motion_ready = (raw_decorr_window_.size() == kMotionWindowSize);
    frame.motion_score = frame.motion_ready ? last_motion_score_ : 0.0f;
    frame.doppler_score = last_doppler_score_;
    frame.doppler_hz = last_doppler_hz_;
    frame.doppler_velocity_mps = last_doppler_vel_;
    frame.motion_calibrated = motion_calibrated_;
    frame.motion_calibration_frames = motion_calibrated_
                                          ? kStableCandidateSize
                                          : calibration_candidate_.size();
    frame.motion_calibration_stable =
        motion_calibrated_ || calibration_sample_stable_;
    frame.motion_threshold_high = motion_threshold_high_;
    frame.motion_threshold_low = motion_threshold_low_;
    frame.presence_detected = presence_detected_;
}

void MotionDetector::updateDoppler(const CSIData &frame) {
    if (frame.chains.size() < 2)
        return;
    const size_t rt = frame.tonesPerChain();
    if (rt < kDopplerTones ||
        frame.chains[0].i.size() < rt || frame.chains[0].q.size() < rt ||
        frame.chains[1].i.size() < rt || frame.chains[1].q.size() < rt) {
        return;
    }

    const uint64_t ts_ns = frame.timestamp_ns;
    if (last_doppler_ts_ns_ > 0 &&
        (ts_ns <= last_doppler_ts_ns_ || (ts_ns - last_doppler_ts_ns_) > 2000000000ULL)) {
        resetDoppler();
    }
    last_doppler_ts_ns_ = ts_ns;

    // Tính công suất RMS mỗi chuỗi để chuẩn hóa tích liên hợp (kháng nhảy gain & deep fade)
    double sum_sq0 = 0.0;
    double sum_sq1 = 0.0;
    for (size_t t = 0; t < rt; ++t) {
        const double r0 = frame.chains[0].i[t];
        const double j0 = frame.chains[0].q[t];
        const double r1 = frame.chains[1].i[t];
        const double j1 = frame.chains[1].q[t];
        sum_sq0 += r0 * r0 + j0 * j0;
        sum_sq1 += r1 * r1 + j1 * j1;
    }
    const double rms0 = std::max(1.0, std::sqrt(sum_sq0 / static_cast<double>(rt)));
    const double rms1 = std::max(1.0, std::sqrt(sum_sq1 / static_cast<double>(rt)));
    const double denom = rms0 * rms1;

    ConjSample cs;
    cs.timestamp_ns = ts_ns;
    const size_t start_t = rt / 10;
    const size_t span_t = rt - 2 * start_t;
    for (size_t k = 0; k < kDopplerTones; ++k) {
        size_t tn = start_t + (k * span_t) / kDopplerTones;
        if (tn >= rt)
            tn = rt - 1;
        const double i0 = frame.chains[0].i[tn];
        const double q0 = frame.chains[0].q[tn];
        const double i1 = frame.chains[1].i[tn];
        const double q1 = frame.chains[1].q[tn];
        cs.re[k] = static_cast<float>((i0 * i1 + q0 * q1) / denom);
        cs.im[k] = static_cast<float>((q0 * i1 - i0 * q1) / denom);
    }

    doppler_window_.push_back(cs);
    while (doppler_window_.size() > kDopplerMaxSamples ||
           (!doppler_window_.empty() &&
            ts_ns - doppler_window_.front().timestamp_ns > kDopplerWindowMaxNs)) {
        doppler_window_.pop_front();
    }

    if (++doppler_eval_counter_ < kDopplerEvalInterval)
        return;
    doppler_eval_counter_ = 0;

    if (doppler_window_.size() < kDopplerMinSamples)
        return;
    const uint64_t t_start = doppler_window_.front().timestamp_ns;
    const uint64_t t_end = doppler_window_.back().timestamp_ns;
    if (t_end <= t_start || (t_end - t_start) < kDopplerMinDurNs)
        return;

    const size_t n_orig = doppler_window_.size();
    const double dur_s = static_cast<double>(t_end - t_start) * 1.0e-9;
    std::vector<double> t_orig(n_orig);
    for (size_t i = 0; i < n_orig; ++i) {
        t_orig[i] = static_cast<double>(doppler_window_[i].timestamp_ns - t_start) * 1.0e-9;
    }

    std::array<size_t, kDopplerGridLen> idx0{};
    std::array<size_t, kDopplerGridLen> idx1{};
    std::array<double, kDopplerGridLen> wgt{};
    size_t cur = 0;
    for (size_t g = 0; g < kDopplerGridLen; ++g) {
        const double tg = (static_cast<double>(g) * dur_s) / static_cast<double>(kDopplerGridLen - 1);
        while (cur + 1 < n_orig && t_orig[cur + 1] < tg)
            ++cur;
        idx0[g] = cur;
        idx1[g] = std::min(cur + 1, n_orig - 1);
        const double dt = t_orig[idx1[g]] - t_orig[idx0[g]];
        wgt[g] = (idx1[g] > idx0[g] && dt > 1.0e-9)
                     ? std::clamp((tg - t_orig[idx0[g]]) / dt, 0.0, 1.0)
                     : 0.0;
    }

    // Dải tần Doppler có dấu: -38..-4 Hz và +4..+38 Hz bước 2 Hz (36 bin)
    static const std::array<float, 36> kDopplerBins = {
        -38.0f, -36.0f, -34.0f, -32.0f, -30.0f, -28.0f, -26.0f, -24.0f, -22.0f,
        -20.0f, -18.0f, -16.0f, -14.0f, -12.0f, -10.0f, -8.0f, -6.0f, -4.0f,
        4.0f, 6.0f, 8.0f, 10.0f, 12.0f, 14.0f, 16.0f, 18.0f, 20.0f,
        22.0f, 24.0f, 26.0f, 28.0f, 30.0f, 32.0f, 34.0f, 36.0f, 38.0f};

    std::array<double, 36> bin_power_sum{};
    double energy_sum = 0.0;
    size_t tones_used = 0;
    const double grid_sq = static_cast<double>(kDopplerGridLen * kDopplerGridLen);

    for (size_t k = 0; k < kDopplerTones; k += 2) {
        double mean_re = 0.0;
        double mean_im = 0.0;
        std::array<double, kDopplerGridLen> rg{};
        std::array<double, kDopplerGridLen> ig{};
        for (size_t g = 0; g < kDopplerGridLen; ++g) {
            const size_t a = idx0[g];
            const size_t b = idx1[g];
            const double w = wgt[g];
            rg[g] = (1.0 - w) * doppler_window_[a].re[k] + w * doppler_window_[b].re[k];
            ig[g] = (1.0 - w) * doppler_window_[a].im[k] + w * doppler_window_[b].im[k];
            mean_re += rg[g];
            mean_im += ig[g];
        }
        mean_re /= static_cast<double>(kDopplerGridLen);
        mean_im /= static_cast<double>(kDopplerGridLen);
        for (size_t g = 0; g < kDopplerGridLen; ++g) {
            rg[g] -= mean_re;
            ig[g] -= mean_im;
        }

        double hi_pow = 0.0;
        for (size_t f = 0; f < kDopplerBins.size(); ++f) {
            const double w = 2.0 * static_cast<double>(kPi) * static_cast<double>(kDopplerBins[f]) / kDopplerFsHz;
            double sr = 0.0;
            double si = 0.0;
            for (size_t g = 0; g < kDopplerGridLen; ++g) {
                const double cs = std::cos(w * static_cast<double>(g));
                const double sn = std::sin(w * static_cast<double>(g));
                sr += rg[g] * cs + ig[g] * sn;
                si += ig[g] * cs - rg[g] * sn;
            }
            const double p = (sr * sr + si * si) / grid_sq;
            bin_power_sum[f] += p;
            hi_pow += p;
        }
        energy_sum += hi_pow;
        ++tones_used;
    }

    const float raw_dfs = tones_used > 0
                              ? static_cast<float>(std::sqrt(energy_sum / static_cast<double>(tones_used)))
                              : 0.0f;

    // Bộ lọc trung vị 5 cửa sổ chống gai tức thời cho Doppler
    doppler_median_hist_.push_back(raw_dfs);
    if (doppler_median_hist_.size() > 5)
        doppler_median_hist_.pop_front();
    std::vector<float> med_vec(doppler_median_hist_.begin(), doppler_median_hist_.end());
    last_doppler_score_ = computeMedianValue(med_vec);

    if (last_doppler_score_ >= 0.12f) {
        size_t best_bin = 0;
        double best_pow = -1.0;
        for (size_t f = 0; f < kDopplerBins.size(); ++f) {
            if (bin_power_sum[f] > best_pow) {
                best_pow = bin_power_sum[f];
                best_bin = f;
            }
        }
        last_doppler_hz_ = kDopplerBins[best_bin];
        last_doppler_vel_ = std::abs(last_doppler_hz_) * kWaveLength5GHz * 0.5f;
    } else {
        last_doppler_hz_ = 0.0f;
        last_doppler_vel_ = 0.0f;
    }
}

void MotionDetector::update(CSIData &frame) {
    if (frame.chains.empty()) {
        frame.motion_ready = false;
        frame.motion_score = 0.0f;
        frame.presence_detected = false;
        return;
    }

    // Lọc bỏ ngay gói khuyết subband (cfr_header[54] != 0x0f / lệch SNR) và gói lỗi AGC (0,0,0)/(64,64,64)
    if (frame.is_partial_bw || isBadAgcFrame(frame)) {
        syncOutputFlags(frame);
        return;
    }

    if (!sameChainGeometry(previous_chains_, frame)) {
        previous_chains_.resize(frame.chains.size());
        for (size_t ch = 0; ch < frame.chains.size(); ++ch) {
            previous_chains_[ch] = frame.chains[ch].amplitudes;
        }
        has_anchor_agc_ = true;
        for (int i = 0; i < 3; ++i)
            anchor_agc_[i] = frame.agc_indices[i];
        pending_last_chains_.clear();
        pending_agc_frames_ = 0;
        raw_decorr_window_.clear();
        resetCalibration();
        resetDoppler();
        syncOutputFlags(frame);
        return;
    }

    if (!has_anchor_agc_) {
        for (size_t ch = 0; ch < frame.chains.size(); ++ch) {
            previous_chains_[ch] = frame.chains[ch].amplitudes;
        }
        for (int i = 0; i < 3; ++i)
            anchor_agc_[i] = frame.agc_indices[i];
        has_anchor_agc_ = true;
        pending_agc_frames_ = 0;
        pending_last_chains_.clear();
        syncOutputFlags(frame);
        return;
    }

    // Cập nhật Doppler tích liên hợp chuẩn hóa RMS (miễn nhiễm nhảy gain từng chuỗi)
    updateDoppler(frame);

    // Kiểm tra nhảy AGC trên 2 chain ổn định (0, 1); bỏ qua xung nhiễu 1-4 frame
    const int agc_jump = maxAgcDeltaPair01(frame.agc_indices, anchor_agc_);
    if (agc_jump > kMaxAllowedAgcStep) {
        ++pending_agc_frames_;
        if (pending_agc_frames_ < kMaxAgcGlitchFrames ||
            !sameChainGeometry(pending_last_chains_, frame)) {
            pending_last_chains_.resize(frame.chains.size());
            for (size_t ch = 0; ch < frame.chains.size(); ++ch) {
                pending_last_chains_[ch] = frame.chains[ch].amplitudes;
            }
            for (int i = 0; i < 3; ++i)
                pending_last_agc_[i] = frame.agc_indices[i];
            syncOutputFlags(frame);
            return;
        }

        for (size_t ch = 0; ch < frame.chains.size(); ++ch) {
            previous_chains_[ch] = frame.chains[ch].amplitudes;
        }
        for (int i = 0; i < 3; ++i)
            anchor_agc_[i] = frame.agc_indices[i];
        pending_agc_frames_ = 0;
        pending_last_chains_.clear();
        syncOutputFlags(frame);
        return;
    }

    pending_agc_frames_ = 0;
    pending_last_chains_.clear();
    for (int i = 0; i < 3; ++i)
        anchor_agc_[i] = frame.agc_indices[i];

    const float raw_decorr = computeNormalizedMotionScore(previous_chains_, frame);
    raw_decorr_window_.push_back(raw_decorr);
    if (raw_decorr_window_.size() > kMotionWindowSize)
        raw_decorr_window_.pop_front();

    for (size_t ch = 0; ch < frame.chains.size(); ++ch) {
        previous_chains_[ch] = frame.chains[ch].amplitudes;
    }

    if (raw_decorr_window_.size() == kMotionWindowSize) {
        // Dùng trung vị (Median) thay vì trung bình cộng -> loại bỏ hoàn toàn các phát nhọn đơn lẻ
        std::vector<float> win_copy(raw_decorr_window_.begin(), raw_decorr_window_.end());
        const float med_decorr = computeMedianValue(std::move(win_copy));

        // Hợp nhất với năng lượng Doppler dải [4..38 Hz] để phát hiện chuyển động vĩ mô bền vững
        const float doppler_norm = std::clamp(0.85f * last_doppler_score_, 0.0f, 1.0f);
        last_motion_score_ = std::clamp(std::max(med_decorr, doppler_norm), 0.0f, 1.0f);

        if (!motion_calibrated_) {
            calibration_sample_stable_ = false;
            const bool high_motion = last_motion_score_ > kMaximumStableMotionScore;
            const bool step_too_big =
                !calibration_candidate_.empty() &&
                std::abs(last_motion_score_ - calibration_candidate_.back()) >
                    kMaximumStableScoreStep;

            if (high_motion || step_too_big) {
                if (++calibration_disruption_streak_ >= kMaxDisruptionStreakToClear) {
                    calibration_candidate_.clear();
                    calibration_disruption_streak_ = 0;
                }
            } else {
                calibration_disruption_streak_ = 0;
                calibration_candidate_.push_back(last_motion_score_);
                if (calibration_candidate_.size() > kStableCandidateSize)
                    calibration_candidate_.pop_front();

                if (calibration_candidate_.size() == kStableCandidateSize) {
                    const float candidate_mean =
                        std::accumulate(calibration_candidate_.begin(),
                                        calibration_candidate_.end(), 0.0f) /
                        static_cast<float>(kStableCandidateSize);
                    float variance = 0.0f;
                    for (float s : calibration_candidate_)
                        variance += (s - candidate_mean) * (s - candidate_mean);
                    const float standard_deviation =
                        std::sqrt(variance / static_cast<float>(kStableCandidateSize));

                    if (standard_deviation <= kMaximumStableScoreDeviation) {
                        calibration_sample_stable_ = true;
                        baseline_deviation_ =
                            std::max(standard_deviation, kMinimumBaselineDeviation);
                        baseline_mean_ = candidate_mean;
                        motion_threshold_high_ = std::clamp(
                            std::max(baseline_mean_ + 3.0f * baseline_deviation_,
                                     baseline_mean_ + 0.11f),
                            0.18f, 0.55f);
                        motion_threshold_low_ = std::clamp(
                            std::max(baseline_mean_ + 1.5f * baseline_deviation_,
                                     baseline_mean_ + 0.055f),
                            0.10f, 0.35f);
                        motion_calibrated_ = true;
                        quiet_frames_ = 0;
                    }
                }
            }
        } else {
            float window_var = 0.0f;
            for (float s : raw_decorr_window_)
                window_var += (s - med_decorr) * (s - med_decorr);
            const float window_std =
                std::sqrt(window_var / static_cast<float>(raw_decorr_window_.size()));

            const bool is_doppler_moving = (last_doppler_score_ >= 0.16f);
            if (last_motion_score_ >= motion_threshold_high_ || is_doppler_moving) {
                low_motion_frames_ = 0;
                quiet_frames_ = 0;
                if (++high_motion_streak_ >= kHighMotionStreakToTrigger) {
                    presence_detected_ = true;
                    high_motion_streak_ = kHighMotionStreakToTrigger;
                }
            } else if (last_motion_score_ <= motion_threshold_low_ && !is_doppler_moving) {
                high_motion_streak_ = 0;
                if (++low_motion_frames_ >= kLowMotionFramesToClear) {
                    presence_detected_ = false;
                    low_motion_frames_ = kLowMotionFramesToClear;
                }
                ++quiet_frames_;
            } else {
                high_motion_streak_ = 0;
                if (window_std < 0.025f && !is_doppler_moving) {
                    if (++low_motion_frames_ >= (kLowMotionFramesToClear + 5)) {
                        presence_detected_ = false;
                        low_motion_frames_ = kLowMotionFramesToClear + 5;
                    }
                    ++quiet_frames_;
                } else {
                    low_motion_frames_ = 0;
                }
            }

            if (!presence_detected_ && quiet_frames_ >= 50 && window_std < 0.020f) {
                constexpr float alpha = 0.008f;
                baseline_mean_ =
                    (1.0f - alpha) * baseline_mean_ + alpha * last_motion_score_;
                baseline_deviation_ =
                    (1.0f - alpha) * baseline_deviation_ +
                    alpha * std::max(window_std, kMinimumBaselineDeviation);

                motion_threshold_high_ = std::clamp(
                    std::max(baseline_mean_ + 3.0f * baseline_deviation_,
                             baseline_mean_ + 0.11f),
                    0.18f, 0.55f);
                motion_threshold_low_ = std::clamp(
                    std::max(baseline_mean_ + 1.5f * baseline_deviation_,
                             baseline_mean_ + 0.055f),
                    0.10f, 0.35f);
            }
        }
    }

    syncOutputFlags(frame);
}
