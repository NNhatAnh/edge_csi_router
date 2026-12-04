#include "breath.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <numeric>

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kMinBreathHz = 0.12f; // 7.2 BPM
constexpr float kMaxBreathHz = 0.55f; // 33.0 BPM
constexpr float kFreqStepHz = 0.01f;
constexpr size_t kNumFreqs = 44;      // 0.12 .. 0.55 Hz
constexpr size_t kNumAngles = 18;     // 0 .. 170 độ bước 10 độ
constexpr double kGridFsHz = 10.0;    // Lưới nội suy 10 Hz
constexpr uint64_t kMinimumWindowNs = 8000000000ULL;      // 8 giây tối thiểu
constexpr uint64_t kMaximumWindowNs = 22000000000ULL;     // Cửa sổ trượt 22 giây
constexpr uint64_t kSettlingAfterMacroNs = 1000000000ULL; // 1 giây ổn định sau chuyển động vĩ mô
constexpr size_t kMinimumSamples = 40;
constexpr size_t kEstimateInterval = 15; // ~5 lần/giây ở 85 Hz

// Theo dõi từng bước AGC liền kề trên từng cặp riêng biệt
constexpr int kMaxAgcStepDelta = 1;
constexpr size_t kMaxAgcGlitchFrames = 5;

constexpr float kGrossMotionScoreFallback = 0.35f;

// Ngưỡng FarSense đã kiểm chứng (sau linear detrend + Hampel + RMS scale)
constexpr float kMinMedBnr = 0.220f;
constexpr float kMinTop3Bnr = 0.270f;
constexpr float kMinPeakModPower = 0.0040f;

bool isBadAgcFrame(const CSIData &frame) {
    const uint8_t a0 = frame.agc_indices[0];
    const uint8_t a1 = frame.agc_indices[1];
    const uint8_t a2 = frame.agc_indices[2];
    return (a0 == 0 && a1 == 0 && a2 == 0) ||
           (a0 == 64 && a1 == 64 && a2 == 64);
}

// Bộ lọc Hampel 5 điểm loại bỏ phát nhọn đơn lẻ (outlier > 4.0 * MAD)
void applyHampelFilter5(std::vector<double> &series) {
    const size_t n = series.size();
    if (n < 5)
        return;

    std::vector<double> orig = series;
    std::array<double, 5> win{};
    std::array<double, 5> devs{};

    for (size_t i = 0; i < n; ++i) {
        for (size_t j = 0; j < 5; ++j) {
            const size_t idx = std::clamp(
                static_cast<int>(i) + static_cast<int>(j) - 2,
                0, static_cast<int>(n) - 1);
            win[j] = orig[idx];
        }
        std::sort(win.begin(), win.end());
        const double med = win[2];
        for (size_t j = 0; j < 5; ++j)
            devs[j] = std::abs(win[j] - med);
        std::sort(devs.begin(), devs.end());
        const double scale = 1.4826 * devs[2];
        if (scale > 1.0e-7 && std::abs(orig[i] - med) > 4.0 * scale) {
            series[i] = med;
        }
    }
}

void detrendLinearZeroMean(std::vector<double> &series) {
    const size_t n = series.size();
    if (n < 3)
        return;

    const double mean_t = 0.5 * static_cast<double>(n - 1);
    double mean_y = 0.0;
    for (double v : series)
        mean_y += v;
    mean_y /= static_cast<double>(n);

    double num = 0.0;
    double den = 0.0;
    for (size_t i = 0; i < n; ++i) {
        const double dt = static_cast<double>(i) - mean_t;
        num += dt * (series[i] - mean_y);
        den += dt * dt;
    }
    const double slope = (den > 1.0e-9) ? (num / den) : 0.0;
    for (size_t i = 0; i < n; ++i) {
        const double trend = mean_y + slope * (static_cast<double>(i) - mean_t);
        series[i] -= trend;
    }
}
} // namespace

// ============================================================================
// BreathBandpassFilter: Bộ lọc Bandpass thời gian thực chạy từng frame
// ============================================================================
BreathBandpassFilter::BreathBandpassFilter() { reset(); }

void BreathBandpassFilter::reset() {
    prev_x_ = 0.0f;
    y_hp_ = 0.0f;
    y_lp1_ = 0.0f;
    y_lp2_ = 0.0f;
    initialized_ = false;
}

float BreathBandpassFilter::process(float input, float dt_s) {
    if (!initialized_) {
        prev_x_ = input;
        y_hp_ = 0.0f;
        y_lp1_ = 0.0f;
        y_lp2_ = 0.0f;
        initialized_ = true;
        return 0.0f;
    }

    if (dt_s <= 0.0001f || dt_s > 1.0f)
        dt_s = 0.015f;

    const float tau_hp = 1.0f / (2.0f * kPi * 0.09f);
    const float alpha_hp = tau_hp / (tau_hp + dt_s);
    y_hp_ = alpha_hp * (y_hp_ + input - prev_x_);
    prev_x_ = input;

    const float tau_lp = 1.0f / (2.0f * kPi * 0.55f);
    const float alpha_lp = dt_s / (tau_lp + dt_s);
    y_lp1_ += alpha_lp * (y_hp_ - y_lp1_);
    y_lp2_ += alpha_lp * (y_lp1_ - y_lp2_);

    return y_lp2_;
}

// ============================================================================
// BreathDetector (Per-Pair FarSense + RMS Scale + Hampel De-Spike + Linear Detrend)
// ============================================================================
BreathDetector::BreathDetector(size_t max_samples)
    : max_samples_(max_samples) {
    reset();
}

void BreathDetector::clearAllPairWindows() {
    for (auto &ps : pair_states_) {
        ps.window.clear();
        ps.has_prev_agc = false;
        ps.pending_agc_frames = 0;
        ps.last_accepted_ts_ns = 0;
    }
}

void BreathDetector::reset() {
    raw_tones_ = 0;
    num_chains_ = 0;
    active_pairs_ = 0;
    clearAllPairWindows();

    last_frame_ts_ns_ = 0;
    settling_until_ns_ = 0;
    estimate_counter_ = 0;

    real_time_filter_.reset();
    wave_hampel_hist_.clear();
    best_pair_idx_ = 0;
    best_tone_idx_ = kNumTones / 2;
    best_proj_cos_ = 1.0f;
    best_proj_sin_ = 0.0f;
    best_series_mean_re_ = 0.0f;
    best_series_mean_im_ = 0.0f;
    best_series_norm_ = 1.0f;
    has_best_projection_ = false;

    was_in_macro_ = false;
    presence_confidence_ = 0.0f;
    sleep_qualify_counter_ = 0;

    current_bpm_ = 0.0f;
    current_wave_ = 0.0f;
    current_bnr_ = 0.0f;
    current_mod_power_ = 0.0f;
    current_prominence_ = 0.0f;
    current_coherence_ = 0.0f;
    current_regularity_ = 0.0f;
    current_breath_valid_ = false;
    is_human_presence_ = false;
    is_sleeping_ = false;
    presence_status_ = "empty_room";
    sensing_regime_ = "calibrating";
}

void BreathDetector::setupGeometry(const CSIData &frame) {
    raw_tones_ = frame.tonesPerChain();
    num_chains_ = frame.chains.size();

    if (num_chains_ >= 3) {
        active_pairs_ = 3;
        pair_c1_ = {0, 0, 1};
        pair_c2_ = {1, 2, 2}; // Pair (0,1) đứng đầu vì ổn định nhất trên IPQ5210
    } else if (num_chains_ == 2) {
        active_pairs_ = 1;
        pair_c1_ = {0, 0, 0};
        pair_c2_ = {1, 0, 0};
    } else {
        active_pairs_ = 0;
    }

    const size_t start_tone = raw_tones_ / 10;
    const size_t end_tone = raw_tones_ - start_tone;
    const size_t span = (end_tone > start_tone) ? (end_tone - start_tone) : raw_tones_;
    for (size_t k = 0; k < kNumTones; ++k) {
        size_t idx = start_tone + (k * span) / kNumTones;
        if (idx >= raw_tones_)
            idx = raw_tones_ - 1;
        tone_indices_[k] = idx;
    }
}

bool BreathDetector::extractPairSample(const CSIData &frame, size_t pair_idx, PairSample &out) const {
    if (pair_idx >= active_pairs_ || raw_tones_ == 0)
        return false;

    const size_t c1 = pair_c1_[pair_idx];
    const size_t c2 = pair_c2_[pair_idx];
    if (c1 >= frame.chains.size() || c2 >= frame.chains.size())
        return false;
    const auto &ch1 = frame.chains[c1];
    const auto &ch2 = frame.chains[c2];
    if (ch1.i.size() < raw_tones_ || ch1.q.size() < raw_tones_ ||
        ch2.i.size() < raw_tones_ || ch2.q.size() < raw_tones_) {
        return false;
    }

    // Chuẩn hóa RMS từng chuỗi để triệt tiêu dao động khuếch đại nhỏ ±1 bước AGC
    double sum_sq1 = 0.0;
    double sum_sq2 = 0.0;
    for (size_t t = 0; t < raw_tones_; ++t) {
        const double r1 = ch1.i[t];
        const double j1 = ch1.q[t];
        const double r2 = ch2.i[t];
        const double j2 = ch2.q[t];
        sum_sq1 += r1 * r1 + j1 * j1;
        sum_sq2 += r2 * r2 + j2 * j2;
    }
    const double rms1 = std::max(1.0, std::sqrt(sum_sq1 / static_cast<double>(raw_tones_)));
    const double rms2 = std::max(1.0, std::sqrt(sum_sq2 / static_cast<double>(raw_tones_)));
    const double scale_ratio = rms2 / rms1;

    for (size_t k = 0; k < kNumTones; ++k) {
        const size_t t = tone_indices_[k];
        const double i1 = static_cast<double>(ch1.i[t]);
        const double q1 = static_cast<double>(ch1.q[t]);
        const double i2 = static_cast<double>(ch2.i[t]);
        const double q2 = static_cast<double>(ch2.q[t]);

        const double denom = std::max(1.0e-3, i2 * i2 + q2 * q2);
        out.re[k] = static_cast<float>(((i1 * i2 + q1 * q2) / denom) * scale_ratio);
        out.im[k] = static_cast<float>(((q1 * i2 - i1 * q2) / denom) * scale_ratio);
    }
    out.timestamp_ns = frame.timestamp_ns;
    return true;
}

void BreathDetector::syncOutput(CSIData &frame) const {
    frame.breath_valid = current_breath_valid_;
    frame.breath_bpm = current_bpm_;
    frame.breath_wave = current_wave_;
    frame.breath_quality = current_bnr_;
    frame.breath_bnr = current_bnr_;
    frame.breath_mod_power = current_mod_power_;
    frame.breath_phase_span = current_mod_power_;
    frame.breath_asymmetry = 0.0f;
    frame.breath_rrv = 0.0f;
    frame.breath_regularity = current_regularity_;
    frame.is_human_presence = is_human_presence_;
    frame.is_sleeping = is_sleeping_;
    frame.presence_status = presence_status_;
    frame.sensing_regime = sensing_regime_;
}

void BreathDetector::runFarSenseEstimate(CSIData &frame) {
    struct PairSummary {
        bool ready = false;
        float med_bnr = 0.0f;
        float top3_bnr = 0.0f;
        float max_bnr = 0.0f;
        float top3_p_rel = 0.0f;
        float max_p_rel = 0.0f;
        float best_prom = 0.0f;
        float best_freq = 0.0f;
        float bpm_consensus = 0.0f;
        size_t best_pair = 0;
        size_t best_tone = 0;
        float best_cos = 1.0f;
        float best_sin = 0.0f;
        float best_mean_re = 0.0f;
        float best_mean_im = 0.0f;
        float best_norm = 1.0f;
        double composite_score = -1.0;
    };

    // Chuẩn bị 18 góc quay FarSense [0, pi)
    std::array<double, kNumAngles> ang_cos{};
    std::array<double, kNumAngles> ang_sin{};
    for (size_t a = 0; a < kNumAngles; ++a) {
        const double th = static_cast<double>(a) * static_cast<double>(kPi) / static_cast<double>(kNumAngles);
        ang_cos[a] = std::cos(th);
        ang_sin[a] = std::sin(th);
    }

    PairSummary overall_best;

    // Chạy độc lập trên từng cặp ăng-ten có đủ >= 8s dữ liệu sạch
    for (size_t p = 0; p < active_pairs_; ++p) {
        const auto &win = pair_states_[p].window;
        if (win.size() < kMinimumSamples)
            continue;

        const uint64_t t_start = win.front().timestamp_ns;
        const uint64_t t_end = win.back().timestamp_ns;
        if (t_end <= t_start || (t_end - t_start) < kMinimumWindowNs)
            continue;

        const double dur_s = static_cast<double>(t_end - t_start) * 1.0e-9;
        const size_t n_orig = win.size();
        const size_t grid_len = std::clamp(
            static_cast<size_t>(std::floor(dur_s * kGridFsHz)),
            static_cast<size_t>(80),
            static_cast<size_t>(220));

        std::vector<double> t_orig(n_orig);
        for (size_t i = 0; i < n_orig; ++i)
            t_orig[i] = static_cast<double>(win[i].timestamp_ns - t_start) * 1.0e-9;

        std::vector<size_t> interp_i0(grid_len);
        std::vector<size_t> interp_i1(grid_len);
        std::vector<double> interp_w(grid_len);
        size_t cursor = 0;
        for (size_t g = 0; g < grid_len; ++g) {
            const double tg = static_cast<double>(g) / kGridFsHz;
            while (cursor + 1 < n_orig && t_orig[cursor + 1] < tg)
                ++cursor;
            const size_t i0 = cursor;
            const size_t i1 = std::min(cursor + 1, n_orig - 1);
            const double dt = t_orig[i1] - t_orig[i0];
            interp_i0[g] = i0;
            interp_i1[g] = i1;
            interp_w[g] = (i1 > i0 && dt > 1.0e-9) ? std::clamp((tg - t_orig[i0]) / dt, 0.0, 1.0) : 0.0;
        }

        std::vector<double> cos_tbl(kNumFreqs * grid_len);
        std::vector<double> sin_tbl(kNumFreqs * grid_len);
        for (size_t f = 0; f < kNumFreqs; ++f) {
            const double freq = static_cast<double>(kMinBreathHz) + static_cast<double>(f) * kFreqStepHz;
            const double w = 2.0 * static_cast<double>(kPi) * freq / kGridFsHz;
            double *c_row = &cos_tbl[f * grid_len];
            double *s_row = &sin_tbl[f * grid_len];
            for (size_t g = 0; g < grid_len; ++g) {
                const double ang = w * static_cast<double>(g);
                c_row[g] = std::cos(ang);
                s_row[g] = std::sin(ang);
            }
        }

        struct ToneResult {
            float bnr = 0.0f;
            float p_rel = 0.0f;
            float prom = 0.0f;
            float freq = 0.0f;
            float cos_th = 1.0f;
            float sin_th = 0.0f;
            float mean_re = 0.0f;
            float mean_im = 0.0f;
            float norm_mag = 1.0f;
            size_t tone_idx = 0;
        };
        std::array<ToneResult, kNumTones> tones{};
        std::vector<double> re_g(grid_len);
        std::vector<double> im_g(grid_len);
        std::array<double, kNumFreqs> c_re{};
        std::array<double, kNumFreqs> s_re{};
        std::array<double, kNumFreqs> c_im{};
        std::array<double, kNumFreqs> s_im{};
        const double grid_sq = static_cast<double>(grid_len) * static_cast<double>(grid_len);

        for (size_t k = 0; k < kNumTones; ++k) {
            double raw_sum_re = 0.0;
            double raw_sum_im = 0.0;
            for (size_t g = 0; g < grid_len; ++g) {
                const size_t i0 = interp_i0[g];
                const size_t i1 = interp_i1[g];
                const double w = interp_w[g];
                re_g[g] = (1.0 - w) * win[i0].re[k] + w * win[i1].re[k];
                im_g[g] = (1.0 - w) * win[i0].im[k] + w * win[i1].im[k];
                raw_sum_re += re_g[g];
                raw_sum_im += im_g[g];
            }

            // Chặn gai đơn lẻ bằng bộ lọc Hampel 5 điểm trước khi tính phổ
            applyHampelFilter5(re_g);
            applyHampelFilter5(im_g);

            const double mean_re = raw_sum_re / static_cast<double>(grid_len);
            const double mean_im = raw_sum_im / static_cast<double>(grid_len);
            const double norm_mag = std::max(1.0e-3, std::hypot(mean_re, mean_im));

            for (size_t g = 0; g < grid_len; ++g) {
                re_g[g] = (re_g[g] - mean_re) / norm_mag;
                im_g[g] = (im_g[g] - mean_im) / norm_mag;
            }

            // Khử xu hướng tuyến tính bậc 1 tránh suy giảm BNR khi trôi pha chậm < 0.12 Hz
            detrendLinearZeroMean(re_g);
            detrendLinearZeroMean(im_g);

            double var_re = 0.0, var_im = 0.0, cov_ri = 0.0;
            for (size_t g = 0; g < grid_len; ++g) {
                var_re += re_g[g] * re_g[g];
                var_im += im_g[g] * im_g[g];
                cov_ri += re_g[g] * im_g[g];
            }
            var_re /= static_cast<double>(grid_len);
            var_im /= static_cast<double>(grid_len);
            cov_ri /= static_cast<double>(grid_len);

            for (size_t f = 0; f < kNumFreqs; ++f) {
                const double *c_row = &cos_tbl[f * grid_len];
                const double *s_row = &sin_tbl[f * grid_len];
                double ar = 0.0, br = 0.0, ai = 0.0, bi = 0.0;
                for (size_t g = 0; g < grid_len; ++g) {
                    const double cs = c_row[g];
                    const double sn = s_row[g];
                    ar += re_g[g] * cs;
                    br += re_g[g] * sn;
                    ai += im_g[g] * cs;
                    bi += im_g[g] * sn;
                }
                c_re[f] = ar;
                s_re[f] = br;
                c_im[f] = ai;
                s_im[f] = bi;
            }

            ToneResult tr;
            tr.tone_idx = k;
            tr.mean_re = static_cast<float>(mean_re);
            tr.mean_im = static_cast<float>(mean_im);
            tr.norm_mag = static_cast<float>(norm_mag);

            for (size_t a = 0; a < kNumAngles; ++a) {
                const double ct = ang_cos[a];
                const double st = ang_sin[a];
                const double vp = ct * ct * var_re + st * st * var_im + 2.0 * ct * st * cov_ri;
                if (vp < 1.0e-12)
                    continue;

                double max_p = 0.0;
                double sum_p = 0.0;
                float best_f = 0.0f;
                for (size_t f = 0; f < kNumFreqs; ++f) {
                    const double pc = ct * c_re[f] + st * c_im[f];
                    const double ps = ct * s_re[f] + st * s_im[f];
                    const double pwr = (pc * pc + ps * ps) / grid_sq;
                    sum_p += pwr;
                    if (pwr > max_p) {
                        max_p = pwr;
                        best_f = kMinBreathHz + static_cast<float>(f) * kFreqStepHz;
                    }
                }
                const float bnr = static_cast<float>(max_p / vp);
                if (bnr > tr.bnr) {
                    tr.bnr = bnr;
                    tr.p_rel = static_cast<float>(max_p);
                    tr.prom = (sum_p > 1.0e-15)
                                  ? static_cast<float>(max_p / (sum_p / static_cast<double>(kNumFreqs)))
                                  : 1.0f;
                    tr.freq = best_f;
                    tr.cos_th = static_cast<float>(ct);
                    tr.sin_th = static_cast<float>(st);
                }
            }
            tones[k] = tr;
        }

        std::array<ToneResult, kNumTones> by_bnr = tones;
        std::sort(by_bnr.begin(), by_bnr.end(),
                  [](const ToneResult &a, const ToneResult &b) { return a.bnr > b.bnr; });

        std::array<float, kNumTones> p_rels{};
        for (size_t k = 0; k < kNumTones; ++k)
            p_rels[k] = tones[k].p_rel;
        std::sort(p_rels.begin(), p_rels.end(), std::greater<float>());

        PairSummary ps;
        ps.ready = true;
        ps.max_bnr = by_bnr[0].bnr;
        ps.top3_bnr = (by_bnr[0].bnr + by_bnr[1].bnr + by_bnr[2].bnr) / 3.0f;
        ps.med_bnr = 0.5f * (by_bnr[kNumTones / 2 - 1].bnr + by_bnr[kNumTones / 2].bnr);

        ps.max_p_rel = p_rels[0];
        ps.top3_p_rel = (p_rels[0] + p_rels[1] + p_rels[2]) / 3.0f;

        ps.best_prom = by_bnr[0].prom;
        ps.best_freq = by_bnr[0].freq;
        ps.best_pair = p;
        ps.best_tone = by_bnr[0].tone_idx;
        ps.best_cos = by_bnr[0].cos_th;
        ps.best_sin = by_bnr[0].sin_th;
        ps.best_mean_re = by_bnr[0].mean_re;
        ps.best_mean_im = by_bnr[0].mean_im;
        ps.best_norm = by_bnr[0].norm_mag;

        size_t agree = 0;
        for (size_t k = 0; k < 6; ++k) {
            if (std::abs(by_bnr[k].freq - ps.best_freq) <= 0.035f)
                ++agree;
        }
        ps.bpm_consensus = static_cast<float>(agree) / 6.0f;
        ps.composite_score = static_cast<double>(ps.med_bnr) +
                             0.5 * static_cast<double>(ps.top3_bnr) +
                             2.0 * std::min(0.05, static_cast<double>(ps.top3_p_rel));

        if (!overall_best.ready || ps.composite_score > overall_best.composite_score) {
            overall_best = ps;
        }
    }

    if (!overall_best.ready) {
        sensing_regime_ = "calibrating";
        presence_status_ = "calibrating";
        syncOutput(frame);
        return;
    }

    best_pair_idx_ = overall_best.best_pair;
    best_tone_idx_ = overall_best.best_tone;
    best_proj_cos_ = overall_best.best_cos;
    best_proj_sin_ = overall_best.best_sin;
    best_series_mean_re_ = overall_best.best_mean_re;
    best_series_mean_im_ = overall_best.best_mean_im;
    best_series_norm_ = overall_best.best_norm;
    has_best_projection_ = true;

    current_bnr_ = overall_best.med_bnr;
    current_mod_power_ = overall_best.max_p_rel;
    current_prominence_ = overall_best.best_prom;
    current_coherence_ = overall_best.bpm_consensus;
    current_regularity_ = std::clamp(overall_best.max_bnr / 0.50f, 0.0f, 1.0f);

    const bool passes_hard_floor =
        (overall_best.med_bnr >= kMinMedBnr) &&
        (overall_best.top3_bnr >= kMinTop3Bnr) &&
        (overall_best.max_p_rel >= kMinPeakModPower);

    const float score_med_bnr = std::clamp((overall_best.med_bnr - 0.19f) / 0.13f, 0.0f, 1.0f);
    const float score_top_bnr = std::clamp((overall_best.top3_bnr - 0.24f) / 0.14f, 0.0f, 1.0f);
    const float score_pwr = std::clamp(
        (std::log10(std::max(1.0e-6f, overall_best.top3_p_rel)) + 2.75f) / 1.15f,
        0.0f, 1.0f);
    const float score_cons = std::clamp((overall_best.bpm_consensus - 0.33f) / 0.50f, 0.0f, 1.0f);
    const float score_prom = std::clamp((overall_best.best_prom - 6.5f) / 3.5f, 0.0f, 1.0f);

    const float evidence = 0.35f * score_med_bnr +
                           0.25f * score_top_bnr +
                           0.20f * score_pwr +
                           0.10f * score_cons +
                           0.10f * score_prom;

    if (passes_hard_floor && evidence >= 0.45f) {
        presence_confidence_ = std::min(1.0f, presence_confidence_ + 0.18f);
    } else {
        presence_confidence_ = std::max(0.0f, presence_confidence_ - 0.10f);
    }

    sensing_regime_ = "micro_farsense";

    if (presence_confidence_ >= 0.50f) {
        is_human_presence_ = true;
        current_breath_valid_ = true;
        presence_status_ = "human_present";

        if (overall_best.best_freq >= kMinBreathHz && overall_best.best_freq <= kMaxBreathHz) {
            const float est_bpm = overall_best.best_freq * 60.0f;
            current_bpm_ = (current_bpm_ == 0.0f) ? est_bpm : (0.80f * current_bpm_ + 0.20f * est_bpm);
        }

        if (current_bpm_ >= 8.0f && current_bpm_ <= 19.0f &&
            overall_best.med_bnr >= 0.20f && overall_best.bpm_consensus >= 0.50f) {
            if (++sleep_qualify_counter_ >= 40)
                is_sleeping_ = true;
        } else {
            sleep_qualify_counter_ = 0;
            is_sleeping_ = false;
        }
    } else if (presence_confidence_ <= 0.20f) {
        is_human_presence_ = false;
        current_breath_valid_ = false;
        is_sleeping_ = false;
        sleep_qualify_counter_ = 0;
        presence_status_ = "empty_room";
    }

    syncOutput(frame);
}

void BreathDetector::update(CSIData &frame) {
    if (frame.chains.size() < 2 || frame.tonesPerChain() < 8) {
        reset();
        sensing_regime_ = "unavailable";
        syncOutput(frame);
        return;
    }

    if (raw_tones_ != frame.tonesPerChain() || num_chains_ != frame.chains.size()) {
        reset();
        setupGeometry(frame);
    }

    const uint64_t timestamp_ns = frame.timestamp_ns;
    if (last_frame_ts_ns_ > 0 &&
        (timestamp_ns <= last_frame_ts_ns_ || timestamp_ns - last_frame_ts_ns_ > 6000000000ULL)) {
        reset();
        setupGeometry(frame);
    }

    float dt_s = 0.015f;
    if (last_frame_ts_ns_ > 0 && timestamp_ns > last_frame_ts_ns_) {
        dt_s = static_cast<float>(timestamp_ns - last_frame_ts_ns_) * 1.0e-9f;
        if (dt_s <= 0.0001f || dt_s > 1.0f)
            dt_s = 0.015f;
    }
    last_frame_ts_ns_ = timestamp_ns;

    // 1. Công tắc chuyển chế độ kép (Vĩ mô Doppler <-> Vi mô FarSense)
    const bool is_macro_disturbed =
        (frame.motion_ready && frame.motion_calibrated && frame.presence_detected) ||
        (frame.motion_ready && frame.motion_score > kGrossMotionScoreFallback);

    if (is_macro_disturbed) {
        was_in_macro_ = true;
        current_breath_valid_ = false;
        current_wave_ = 0.0f;
        is_human_presence_ = true;
        is_sleeping_ = false;
        presence_status_ = "human_moving";
        sensing_regime_ = "macro_motion";
        syncOutput(frame);
        return;
    }

    if (was_in_macro_) {
        was_in_macro_ = false;
        clearAllPairWindows();
        estimate_counter_ = 0;
        real_time_filter_.reset();
        wave_hampel_hist_.clear();
        has_best_projection_ = false;
        presence_confidence_ = 0.0f;
        sleep_qualify_counter_ = 0;
        current_breath_valid_ = false;
        is_human_presence_ = false;
        is_sleeping_ = false;
        current_wave_ = 0.0f;
        current_bnr_ = 0.0f;
        current_mod_power_ = 0.0f;
        presence_status_ = "calibrating";
        sensing_regime_ = "calibrating";
        settling_until_ns_ = timestamp_ns + kSettlingAfterMacroNs;
        syncOutput(frame);
        return;
    }

    if (settling_until_ns_ > 0 && timestamp_ns < settling_until_ns_) {
        sensing_regime_ = "calibrating";
        presence_status_ = "calibrating";
        syncOutput(frame);
        return;
    }

    // 2. Bỏ qua gói khuyết subband & gói AGC lỗi (0,0,0)/(64,64,64) mà không xóa cửa sổ hiện tại
    if (frame.is_partial_bw || isBadAgcFrame(frame)) {
        syncOutput(frame);
        return;
    }

    // 3. Cập nhật độc lập từng cặp ăng-ten với theo dõi bước AGC liền kề
    bool updated_best_pair = false;
    PairSample best_pair_sample;

    for (size_t p = 0; p < active_pairs_; ++p) {
        PairState &ps = pair_states_[p];
        const uint8_t a1 = frame.agc_indices[pair_c1_[p]];
        const uint8_t a2 = frame.agc_indices[pair_c2_[p]];

        if (!ps.has_prev_agc) {
            ps.prev_agc[0] = a1;
            ps.prev_agc[1] = a2;
            ps.has_prev_agc = true;
            ps.pending_agc_frames = 0;
        } else {
            const int d1 = std::abs(static_cast<int>(a1) - static_cast<int>(ps.prev_agc[0]));
            const int d2 = std::abs(static_cast<int>(a2) - static_cast<int>(ps.prev_agc[1]));
            if (std::max(d1, d2) > kMaxAgcStepDelta) {
                if (++ps.pending_agc_frames < kMaxAgcGlitchFrames) {
                    continue; // Bỏ qua nhiễu AGC ngắn chỉ ở riêng cặp p
                }
                // Bước nhảy AGC giữ ổn định >= 5 frame -> reset CHỈ riêng cặp p (không làm mất cặp khác!)
                ps.window.clear();
                ps.prev_agc[0] = a1;
                ps.prev_agc[1] = a2;
                ps.pending_agc_frames = 0;
                ps.last_accepted_ts_ns = 0;
                if (p == best_pair_idx_)
                    has_best_projection_ = false;
            } else {
                // Theo dõi bước dịch nhỏ ±1 từng frame (cho phép trôi mượt mà không tích lũy thành wipe)
                ps.prev_agc[0] = a1;
                ps.prev_agc[1] = a2;
                ps.pending_agc_frames = 0;
            }
        }

        if (ps.last_accepted_ts_ns > 0 && timestamp_ns <= ps.last_accepted_ts_ns)
            continue;

        PairSample sample;
        if (!extractPairSample(frame, p, sample))
            continue;

        ps.last_accepted_ts_ns = timestamp_ns;
        if (p == best_pair_idx_ || (p == 0 && !has_best_projection_)) {
            updated_best_pair = true;
            best_pair_sample = sample;
        }

        ps.window.push_back(std::move(sample));
        while (ps.window.size() > max_samples_ ||
               (!ps.window.empty() &&
                timestamp_ns - ps.window.front().timestamp_ns > kMaximumWindowNs)) {
            ps.window.pop_front();
        }
    }

    // 4. Lọc gai median-3 trước bandpass thời gian thực cho đồ thị Sóng FarSense mượt
    if (updated_best_pair) {
        float raw_proj = best_pair_sample.re[kNumTones / 2];
        if (has_best_projection_ && best_tone_idx_ < kNumTones) {
            const float dr = (best_pair_sample.re[best_tone_idx_] - best_series_mean_re_) / best_series_norm_;
            const float di = (best_pair_sample.im[best_tone_idx_] - best_series_mean_im_) / best_series_norm_;
            raw_proj = best_proj_cos_ * dr + best_proj_sin_ * di;
        }
        wave_hampel_hist_.push_back(raw_proj);
        if (wave_hampel_hist_.size() > 5)
            wave_hampel_hist_.pop_front();

        float despiked_proj = raw_proj;
        if (wave_hampel_hist_.size() >= 3) {
            std::vector<float> tmp(wave_hampel_hist_.begin(), wave_hampel_hist_.end());
            std::sort(tmp.begin(), tmp.end());
            const float med = tmp[tmp.size() / 2];
            if (std::abs(raw_proj - med) > 0.35f)
                despiked_proj = med;
        }
        current_wave_ = real_time_filter_.process(despiked_proj, dt_s);
    }

    // 5. Cập nhật ước lượng phổ định kỳ (~5 lần/giây)
    if (++estimate_counter_ >= kEstimateInterval) {
        estimate_counter_ = 0;
        runFarSenseEstimate(frame);
    } else {
        syncOutput(frame);
    }
}
