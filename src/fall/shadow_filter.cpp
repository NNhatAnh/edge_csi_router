#include "fall/shadow_filter.hpp"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <vector>

namespace fall {
namespace {

constexpr size_t kIfftSize = 256;
constexpr float kPi = 3.14159265358979323846f;

float clamp01(float v) {
    return std::max(0.0f, std::min(1.0f, v));
}

bool isDcOrNullTone(size_t total_tones, size_t idx) {
    if (total_tones == 212)
        return (idx % 53) == 26;
    if (total_tones == 54)
        return idx == 26 || idx == 53;
    return false;
}

uint8_t bitReverse8(uint8_t x) {
    x = static_cast<uint8_t>(((x & 0x55u) << 1) | ((x & 0xAAu) >> 1));
    x = static_cast<uint8_t>(((x & 0x33u) << 2) | ((x & 0xCCu) >> 2));
    x = static_cast<uint8_t>(((x & 0x0Fu) << 4) | ((x & 0xF0u) >> 4));
    return x;
}

void radix2Ifft256(std::array<std::complex<float>, kIfftSize> &data) {
    for (size_t i = 0; i < kIfftSize; ++i) {
        const size_t j = bitReverse8(static_cast<uint8_t>(i));
        if (i < j)
            std::swap(data[i], data[j]);
    }
    for (size_t len = 2; len <= kIfftSize; len <<= 1) {
        const float angle = 2.0f * kPi / static_cast<float>(len);
        const std::complex<float> wlen(std::cos(angle), std::sin(angle));
        for (size_t i = 0; i < kIfftSize; i += len) {
            std::complex<float> w(1.0f, 0.0f);
            for (size_t j = 0; j < len / 2; ++j) {
                const std::complex<float> u = data[i + j];
                const std::complex<float> v = data[i + j + len / 2] * w;
                data[i + j] = u + v;
                data[i + j + len / 2] = u - v;
                w *= wlen;
            }
        }
    }
    const float inv_n = 1.0f / static_cast<float>(kIfftSize);
    for (auto &c : data)
        c *= inv_n;
}

} // namespace

void ShadowTracker::reset() {
    std::lock_guard<std::mutex> lk(mtx_);
    has_last_ = false;
    last_t_ = 0.0;
    last_preview_eval_t_ = -1e9;
    last_preview_score_ = 0.0f;
    last_preview_tone_ = 0.0f;
    has_rssi_ = false;
    smoothed_rssi_ = -55.0f;
    samples_.clear();
}

void ShadowTracker::setElevation(TxElevation role) {
    std::lock_guard<std::mutex> lk(mtx_);
    role_ = role;
    last_preview_eval_t_ = -1e9;
}

TxElevation ShadowTracker::elevation() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return role_;
}

float ShadowTracker::estimateRssiDbm(const CSIData &frame) {
    if (frame.smoothed_rssi_db < -5.0f && frame.smoothed_rssi_db > -110.0f)
        return frame.smoothed_rssi_db;
    if (frame.rssi_comb_db < 0 && frame.rssi_comb_db > -110)
        return static_cast<float>(frame.rssi_comb_db);
    if (frame.rssi_comb_db > 0)
        return static_cast<float>(frame.rssi_comb_db) - 95.0f;
    if (!frame.chains.empty() && !frame.chains[0].amplitudes.empty()) {
        double sum_sq = 0.0;
        const auto &amps = frame.chains[0].amplitudes;
        for (float a : amps)
            sum_sq += static_cast<double>(a) * a;
        const float mean_sq = static_cast<float>(sum_sq / static_cast<double>(amps.size()));
        const float csi_pwr = 10.0f * std::log10(mean_sq + 1.0f);
        const float gain_ratio = static_cast<float>(frame.amplitude_gain_ratio[0]);
        const float gain_comp = 20.0f * std::log10(128.0f / std::max(1.0f, gain_ratio));
        const float agc_comp = 0.85f * static_cast<float>(frame.agc_indices[0]);
        return std::clamp(-95.0f + csi_pwr + gain_comp - agc_comp, -85.0f, -15.0f);
    }
    return -55.0f;
}

float ShadowTracker::computeLoSRatio(const CSIChain &chain) {
    if (chain.i.size() < 16 || chain.i.size() != chain.q.size())
        return 0.5f;
    std::array<std::complex<float>, kIfftSize> freq{};
    const size_t tones = std::min(chain.i.size(), kIfftSize);
    for (size_t k = 0; k < tones; ++k)
        freq[k] = std::complex<float>(static_cast<float>(chain.i[k]), static_cast<float>(chain.q[k]));
    radix2Ifft256(freq);

    float first_peak = 0.0f;
    float total_energy = 0.0f;
    for (size_t t = 0; t < kIfftSize; ++t) {
        const float p = std::norm(freq[t]);
        total_energy += p;
        if (t < 8 && p > first_peak)
            first_peak = p;
    }
    if (total_energy <= 1e-6f)
        return 0.5f;
    const float bw_scale = static_cast<float>(kIfftSize) / static_cast<float>(tones);
    return std::clamp((first_peak / total_energy) * bw_scale, 0.0f, 1.0f);
}

void ShadowTracker::extractNormalizedShape(const CSIData &frame, std::array<float, kShapeTones> &out,
                                           size_t &out_len) {
    out.fill(0.0f);
    out_len = 0;
    if (frame.chains.empty())
        return;

    const auto &amps = frame.chains[0].amplitudes;
    const size_t n = amps.size();
    if (n < 8)
        return;

    std::vector<size_t> active;
    active.reserve(n);
    double sum = 0.0;
    for (size_t k = 0; k < n; ++k) {
        const float a = amps[k];
        if (!std::isfinite(a) || a <= 1.0f || isDcOrNullTone(n, k))
            continue;
        active.push_back(k);
        sum += static_cast<double>(a);
    }
    if (active.size() < 8)
        return;

    const double mean_amp = sum / static_cast<double>(active.size());
    if (mean_amp <= 1.0)
        return;

    out_len = std::min(kShapeTones, active.size());
    for (size_t s = 0; s < out_len; ++s) {
        const size_t idx = active[(s * active.size()) / out_len];
        out[s] = static_cast<float>(amps[idx] / mean_amp);
    }
}

void ShadowTracker::pushFrame(double t_s, const CSIData &frame) {
    if (!std::isfinite(t_s) || frame.chains.empty() || frame.is_partial_bw)
        return;

    const float raw_rssi = estimateRssiDbm(frame);
    const float los_ratio = computeLoSRatio(frame.chains[0]);
    std::array<float, kShapeTones> shape{};
    size_t shape_len = 0;
    extractNormalizedShape(frame, shape, shape_len);
    if (shape_len < 8)
        return;

    std::lock_guard<std::mutex> lk(mtx_);
    if (has_last_) {
        if (t_s < last_t_ - 2.0) {
            samples_.clear();
            has_rssi_ = false;
            last_preview_eval_t_ = -1e9;
            last_preview_score_ = 0.0f;
            last_preview_tone_ = 0.0f;
        } else if (t_s - last_t_ < kMinSampleIntervalS) {
            return;
        }
    }

    if (!has_rssi_) {
        smoothed_rssi_ = raw_rssi;
        has_rssi_ = true;
    } else {
        const float delta = raw_rssi - smoothed_rssi_;
        const float alpha = std::clamp(0.08f + 0.37f * (std::abs(delta) / 1.8f), 0.08f, 0.45f);
        smoothed_rssi_ += alpha * delta;
    }

    ShadowSample rec;
    rec.t_s = t_s;
    rec.rssi_dbm = smoothed_rssi_;
    rec.los_ratio = los_ratio;
    rec.shape_len = shape_len;
    rec.norm_shape = shape;
    samples_.push_back(rec);

    if (t_s - last_preview_eval_t_ >= 0.20) {
        const ShadowInspect prev = inspectLocked(t_s - 4.5, role_, kDefaultThreshold);
        last_preview_eval_t_ = t_s;
        if (prev.metrics.ready) {
            last_preview_score_ = prev.metrics.score;
            last_preview_tone_ = prev.metrics.tone_shift;
        }
    }
    samples_.back().preview_score = last_preview_score_;
    samples_.back().preview_tone_shift = last_preview_tone_;

    has_last_ = true;
    last_t_ = t_s;
    while (!samples_.empty() && samples_.front().t_s < t_s - kHistorySpanS)
        samples_.pop_front();
}

float ShadowTracker::computeDirectionalScore(const ShadowMetrics &m, TxElevation role) {
    if (role == TxElevation::Low) {
        // Low link (~0.3 m): lying on the floor blocks/scatters the low Fresnel zone sustainably.
        // Negative rssi_drop / los_drop (link became clearer) suggests the person stood UP -> penalize.
        const float tone_term = clamp01(m.tone_shift / 0.35f);
        const float rssi_drop_term = clamp01(std::max(0.0f, m.rssi_drop_db) / 3.0f);
        const float los_drop_term = clamp01(std::max(0.0f, m.los_drop) / 0.14f);
        const float rssi_clear_pen = clamp01(std::max(0.0f, -m.rssi_drop_db - 0.8f) / 2.5f);
        const float los_clear_pen = clamp01(std::max(0.0f, -m.los_drop - 0.04f) / 0.12f);
        const float anti_stand_penalty = 0.45f * std::max(rssi_clear_pen, los_clear_pen);
        return clamp01(0.45f * tone_term + 0.35f * rssi_drop_term + 0.20f * los_drop_term - anti_stand_penalty);
    }

    if (role == TxElevation::High) {
        // High link (~1.2 m): standing up blocks the upper beam (+rssi_drop / +los_drop);
        // falling down drops below the beam (tone shift + upper link stays open or clears).
        const float stand_up_evidence = clamp01(
            0.60f * std::max(0.0f, m.rssi_drop_db - 0.8f) / 3.0f +
            0.40f * std::max(0.0f, m.los_drop - 0.03f) / 0.12f);
        const float fall_release_evidence = clamp01(
            0.65f * (m.tone_shift / 0.40f) +
            0.35f * std::max(0.0f, -m.rssi_drop_db) / 2.5f);
        return clamp01(fall_release_evidence * (1.0f - 0.70f * stand_up_evidence));
    }

    // Auto (unknown TX height): avoid symmetric abs() rewards so cleared signals do not inflate score.
    const float tone_term = clamp01(m.tone_shift / 0.38f);
    const float rssi_term = clamp01(std::max(0.0f, m.rssi_drop_db) / 3.5f);
    const float los_term = clamp01(std::max(0.0f, m.los_drop) / 0.14f);
    return clamp01(0.55f * tone_term + 0.25f * rssi_term + 0.20f * los_term);
}

FusedShadowMetrics ShadowTracker::fuseHighLow(const ShadowMetrics &low, const ShadowMetrics &high,
                                              float threshold) {
    FusedShadowMetrics res;
    if (!low.ready || !high.ready)
        return res;
    res.active = true;
    res.low_score = low.score;
    res.high_block = clamp01(
        0.60f * std::max(0.0f, high.rssi_drop_db) / 3.0f +
        0.40f * std::max(0.0f, high.los_drop) / 0.14f);
    res.high_clear = clamp01(std::max(0.0f, -high.rssi_drop_db) / 2.5f);
    res.score = clamp01(0.75f * res.low_score + 0.25f * res.high_clear - 0.50f * res.high_block);
    res.pass = (res.score >= threshold);
    return res;
}

namespace {

template <typename Seq>
ShadowInspect inspectSequence(const Seq &samples, double t_peak_s, TxElevation role, float threshold) {
    ShadowInspect out;
    out.metrics.role = role;
    if (!std::isfinite(t_peak_s))
        return out;

    const double pre_lo = t_peak_s + ShadowTracker::kPreStartOffsetS;
    const double pre_hi = t_peak_s + ShadowTracker::kPreEndOffsetS;
    const double post_lo = t_peak_s + ShadowTracker::kPostStartOffsetS;
    const double post_hi = t_peak_s + ShadowTracker::kPostEndOffsetS;

    double pre_rssi_sum = 0.0, pre_los_sum = 0.0;
    double post_rssi_sum = 0.0, post_los_sum = 0.0;
    std::array<double, ShadowTracker::kShapeTones> pre_shape_sum{}, post_shape_sum{};
    int pre_n = 0, post_n = 0;
    size_t pre_len = 0, post_len = 0;

    for (const auto &s : samples) {
        if (s.t_s >= pre_lo && s.t_s <= pre_hi) {
            if (pre_n == 0)
                pre_len = s.shape_len;
            if (s.shape_len == pre_len) {
                pre_rssi_sum += s.rssi_dbm;
                pre_los_sum += s.los_ratio;
                for (size_t k = 0; k < pre_len; ++k)
                    pre_shape_sum[k] += s.norm_shape[k];
                ++pre_n;
            }
        } else if (s.t_s >= post_lo && s.t_s <= post_hi) {
            if (post_n == 0)
                post_len = s.shape_len;
            if (s.shape_len == post_len) {
                post_rssi_sum += s.rssi_dbm;
                post_los_sum += s.los_ratio;
                for (size_t k = 0; k < post_len; ++k)
                    post_shape_sum[k] += s.norm_shape[k];
                ++post_n;
            }
        }
    }

    ShadowMetrics &m = out.metrics;
    m.pre_samples = pre_n;
    m.post_samples = post_n;
    if (pre_n < ShadowTracker::kMinWindowSamples || post_n < ShadowTracker::kMinWindowSamples ||
        pre_len == 0 || pre_len != post_len)
        return out;

    const float pre_rssi = static_cast<float>(pre_rssi_sum / pre_n);
    const float post_rssi = static_cast<float>(post_rssi_sum / post_n);
    const float pre_los = static_cast<float>(pre_los_sum / pre_n);
    const float post_los = static_cast<float>(post_los_sum / post_n);

    out.pre_rssi_dbm = pre_rssi;
    out.post_rssi_dbm = post_rssi;
    out.pre_los_ratio = pre_los;
    out.post_los_ratio = post_los;
    out.shape_len = pre_len;

    size_t shifted = 0;
    size_t compared = 0;
    for (size_t k = 0; k < pre_len; ++k) {
        const float u_pre = static_cast<float>(pre_shape_sum[k] / pre_n);
        const float u_post = static_cast<float>(post_shape_sum[k] / post_n);
        out.pre_shape[k] = u_pre;
        out.post_shape[k] = u_post;
        if (u_pre <= 0.01f && u_post <= 0.01f)
            continue;
        const float rel_dev = std::abs(u_post - u_pre) / (u_pre + 0.05f);
        if (rel_dev > 0.18f)
            ++shifted;
        ++compared;
    }

    m.ready = (compared >= 8);
    if (!m.ready)
        return out;

    m.rssi_drop_db = std::clamp(pre_rssi - post_rssi, -15.0f, 15.0f);
    m.los_drop = std::clamp(pre_los - post_los, -1.0f, 1.0f);
    m.tone_shift = static_cast<float>(shifted) / static_cast<float>(compared);
    m.score = ShadowTracker::computeDirectionalScore(m, role);
    m.pass = (m.score >= threshold);
    return out;
}

template <typename Seq>
std::vector<ShadowSeriesPoint> buildSeriesSequence(const Seq &samples, double t_now_s,
                                                   double span_s, size_t max_points) {
    std::vector<ShadowSeriesPoint> raw;
    const double cutoff = t_now_s - span_s;
    for (const auto &s : samples) {
        if (s.t_s < cutoff || s.t_s > t_now_s + 1e-6)
            continue;
        raw.push_back(ShadowSeriesPoint{s.t_s, s.rssi_dbm, s.los_ratio, s.preview_score, s.preview_tone_shift});
    }
    if (max_points == 0 || raw.size() <= max_points)
        return raw;
    std::vector<ShadowSeriesPoint> decimated;
    decimated.reserve(max_points);
    for (size_t i = 0; i < max_points; ++i) {
        const size_t idx = (i * (raw.size() - 1)) / std::max<size_t>(1, max_points - 1);
        decimated.push_back(raw[idx]);
    }
    return decimated;
}

} // namespace

ShadowInspect ShadowTracker::inspectLocked(double t_peak_s, TxElevation role, float threshold) const {
    return inspectSequence(samples_, t_peak_s, role, threshold);
}

ShadowInspect ShadowTracker::inspect(double t_peak_s, float threshold) const {
    std::lock_guard<std::mutex> lk(mtx_);
    return inspectLocked(t_peak_s, role_, threshold);
}

ShadowInspect ShadowTracker::latestInspect(double t_now_s, float threshold) const {
    std::lock_guard<std::mutex> lk(mtx_);
    return inspectLocked(t_now_s - 4.5, role_, threshold);
}

ShadowMetrics ShadowTracker::evaluate(double t_peak_s, float threshold) const {
    return inspect(t_peak_s, threshold).metrics;
}

ShadowMetrics ShadowTracker::latestPreview(double t_now_s, float threshold) const {
    return latestInspect(t_now_s, threshold).metrics;
}

std::vector<ShadowSeriesPoint> ShadowTracker::recentSeries(double t_now_s, double span_s, size_t max_points) const {
    std::lock_guard<std::mutex> lk(mtx_);
    return buildSeriesSequence(samples_, t_now_s, span_s, max_points);
}

double ShadowTracker::lastTime() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return has_last_ ? last_t_ : -1.0;
}

std::pair<double, double> ShadowTracker::timeBounds() const {
    std::lock_guard<std::mutex> lk(mtx_);
    if (samples_.empty())
        return {-1.0, -1.0};
    return {samples_.front().t_s, samples_.back().t_s};
}

ShadowArchive ShadowTracker::exportArchive() const {
    std::lock_guard<std::mutex> lk(mtx_);
    ShadowArchive ar;
    ar.role = role_;
    ar.last_t = has_last_ ? last_t_ : -1.0;
    ar.samples.assign(samples_.begin(), samples_.end());
    return ar;
}

ShadowInspect ShadowTracker::inspectArchive(const ShadowArchive &ar, double t_peak_s, float threshold) {
    return inspectSequence(ar.samples, t_peak_s, ar.role, threshold);
}

ShadowMetrics ShadowTracker::evaluateArchive(const ShadowArchive &ar, double t_peak_s, float threshold) {
    return inspectArchive(ar, t_peak_s, threshold).metrics;
}

std::vector<ShadowSeriesPoint> ShadowTracker::archiveSeries(const ShadowArchive &ar, double t_now_s,
                                                            double span_s, size_t max_points) {
    return buildSeriesSequence(ar.samples, t_now_s, span_s, max_points);
}

} // namespace fall
