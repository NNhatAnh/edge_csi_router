#include "pet_human_classifier.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace {
float clamp01(float v) {
    return std::max(0.0f, std::min(1.0f, v));
}

float effectiveRssiDb(const CSIData &frame) {
    if (frame.smoothed_rssi_db < -5.0f && frame.smoothed_rssi_db > -110.0f)
        return frame.smoothed_rssi_db;
    if (frame.rssi_comb_db < 0 && frame.rssi_comb_db > -110)
        return static_cast<float>(frame.rssi_comb_db);
    return -55.0f;
}

bool isDcOrNullTone(size_t total_tones, size_t idx) {
    if (total_tones == 212)
        return (idx % 53) == 26;
    if (total_tones == 54)
        return idx == 26 || idx == 53;
    return false;
}
} // namespace

PetHumanClassifier::PetHumanClassifier() {
    reset();
}

void PetHumanClassifier::reset() {
    has_time_origin_ = false;
    origin_ns_ = 0;

    quiet_initialized_ = false;
    quiet_rssi_ema_ = -50.0f;
    quiet_los_ema_ = 0.5f;
    quiet_scatter_ema_ = 0.03f;
    quiet_streak_ = 0;
    quiet_norm_amps_.clear();

    ratio_win_.clear();
    metric_win_.clear();

    was_moving_ = false;
    motion_start_t_ = 0.0;
    ema_human_prob_ = 0.5f;
    has_ema_prob_ = false;
    active_class_ = "none";

    last_scatter_ = 0.0f;
    last_affected_ratio_ = 0.0f;
    last_rssi_drop_ = 0.0f;
    last_los_drop_ = 0.0f;
}

void PetHumanClassifier::collectActiveTones(const CSIData &frame, std::vector<size_t> &indices) {
    indices.clear();
    if (frame.chains.empty())
        return;
    const auto &amps = frame.chains[0].amplitudes;
    const size_t n = amps.size();
    indices.reserve(n);
    for (size_t k = 0; k < n; ++k) {
        if (!isDcOrNullTone(n, k) && amps[k] > 1.0f) {
            indices.push_back(k);
        }
    }
}

float PetHumanClassifier::computeCsiRatioScatter(const CSIData &frame, double t_sec,
                                                 const std::vector<size_t> &active_idx) {
    if (frame.chains.size() < 2 || active_idx.size() < 8)
        return 0.0f;
    const auto &c0 = frame.chains[0];
    const auto &c1 = frame.chains[1];
    if (c0.i.size() != c0.q.size() || c1.i.size() != c1.q.size() ||
        c0.i.size() < frame.tonesPerChain() || c1.i.size() < frame.tonesPerChain()) {
        return 0.0f;
    }

    double sum_p1 = 0.0;
    for (size_t idx : active_idx) {
        const double i1 = static_cast<double>(c1.i[idx]);
        const double q1 = static_cast<double>(c1.q[idx]);
        sum_p1 += i1 * i1 + q1 * q1;
    }
    const double mean_p1 = sum_p1 / static_cast<double>(active_idx.size());
    const double min_p1 = std::max(4.0, 0.05 * mean_p1);

    RatioSample sample;
    sample.t_sec = t_sec;
    const size_t n_tones = std::min(kRatioTones, active_idx.size());
    for (size_t s = 0; s < n_tones; ++s) {
        const size_t idx = active_idx[(s * active_idx.size()) / n_tones];
        const double i0 = static_cast<double>(c0.i[idx]);
        const double q0 = static_cast<double>(c0.q[idx]);
        const double i1 = static_cast<double>(c1.i[idx]);
        const double q1 = static_cast<double>(c1.q[idx]);
        const double p1 = i1 * i1 + q1 * q1;
        if (p1 < min_p1) {
            sample.valid[s] = 0;
            continue;
        }
        // H0 / H1 removes common AGC and phase offset while preserving |Hd|/|Hs| scattering radius
        sample.re[s] = static_cast<float>((i0 * i1 + q0 * q1) / p1);
        sample.im[s] = static_cast<float>((q0 * i1 - i0 * q1) / p1);
        sample.valid[s] = 1;
    }

    ratio_win_.push_back(sample);
    while (ratio_win_.size() > kRatioWindow ||
           (!ratio_win_.empty() && (t_sec - ratio_win_.front().t_sec > kPeakHoldSec))) {
        ratio_win_.pop_front();
    }
    if (ratio_win_.size() < 8)
        return 0.0f;

    std::vector<float> tone_scatters;
    tone_scatters.reserve(n_tones);
    for (size_t s = 0; s < n_tones; ++s) {
        double sr = 0.0, si = 0.0;
        size_t cnt = 0;
        for (const auto &rs : ratio_win_) {
            if (!rs.valid[s])
                continue;
            sr += rs.re[s];
            si += rs.im[s];
            ++cnt;
        }
        if (cnt < 6)
            continue;
        const double mr = sr / static_cast<double>(cnt);
        const double mi = si / static_cast<double>(cnt);
        const double center_mag = std::hypot(mr, mi);
        if (center_mag < 1.0e-3)
            continue;

        double var_sum = 0.0;
        for (const auto &rs : ratio_win_) {
            if (!rs.valid[s])
                continue;
            const double dr = rs.re[s] - mr;
            const double di = rs.im[s] - mi;
            var_sum += dr * dr + di * di;
        }
        const double radius_rms = std::sqrt(var_sum / static_cast<double>(cnt));
        tone_scatters.push_back(static_cast<float>(std::min(2.0, radius_rms / center_mag)));
    }
    if (tone_scatters.empty())
        return 0.0f;

    const size_t mid = tone_scatters.size() / 2;
    std::nth_element(tone_scatters.begin(), tone_scatters.begin() + mid, tone_scatters.end());
    return tone_scatters[mid];
}

float PetHumanClassifier::computeAffectedToneRatio(const CSIData &frame,
                                                   const std::vector<size_t> &active_idx,
                                                   bool update_quiet) {
    if (frame.chains.empty() || active_idx.empty())
        return 0.0f;
    const auto &amps = frame.chains[0].amplitudes;
    const size_t total = amps.size();
    if (quiet_norm_amps_.size() != total) {
        quiet_norm_amps_.assign(total, 0.0f);
    }

    double sum_amp = 0.0;
    for (size_t k : active_idx)
        sum_amp += amps[k];
    const double mean_amp = sum_amp / static_cast<double>(active_idx.size());
    if (mean_amp <= 1.0)
        return 0.0f;

    size_t affected = 0;
    size_t compared = 0;
    for (size_t k : active_idx) {
        const float u = static_cast<float>(amps[k] / mean_amp);
        if (quiet_norm_amps_[k] <= 0.01f) {
            quiet_norm_amps_[k] = u;
            continue;
        }
        const float rel_dev = std::abs(u - quiet_norm_amps_[k]) / (quiet_norm_amps_[k] + 0.05f);
        if (rel_dev > 0.18f)
            ++affected;
        ++compared;
        if (update_quiet) {
            quiet_norm_amps_[k] = 0.98f * quiet_norm_amps_[k] + 0.02f * u;
        }
    }
    if (compared == 0)
        return 0.0f;
    return static_cast<float>(affected) / static_cast<float>(compared);
}

void PetHumanClassifier::syncQuietOutputs(CSIData &frame, float spectral_spread) const {
    frame.target_class = "none";
    frame.human_confidence = 0.0f;
    frame.pet_confidence = 0.0f;
    frame.csi_ratio_scatter = last_scatter_;
    frame.affected_tone_ratio = last_affected_ratio_;
    frame.rssi_drop_db = 0.0f;
    frame.los_drop = 0.0f;
    frame.doppler_spectral_spread = spectral_spread;
}

void PetHumanClassifier::update(CSIData &frame, float spectral_spread) {
    if (frame.chains.empty() || frame.is_partial_bw) {
        frame.doppler_spectral_spread = spectral_spread;
        return;
    }

    const uint64_t ts_ns = (frame.timestamp_ns > 0) ? frame.timestamp_ns : (frame.chip_tsf_us * 1000ULL);
    if (!has_time_origin_) {
        has_time_origin_ = true;
        origin_ns_ = ts_ns;
    }
    const double t_sec = (ts_ns >= origin_ns_) ? static_cast<double>(ts_ns - origin_ns_) * 1.0e-9 : 0.0;

    std::vector<size_t> active_idx;
    collectActiveTones(frame, active_idx);

    const float rssi_now = effectiveRssiDb(frame);
    const float los_now = (frame.csi_los_ratio > 0.0f) ? frame.csi_los_ratio : 0.5f;
    const bool is_moving = frame.motion_calibrated && frame.presence_detected;

    const float inst_scatter = computeCsiRatioScatter(frame, t_sec, active_idx);
    const bool calm_for_quiet = frame.motion_calibrated && !is_moving && (frame.doppler_energy_db <= 2.5f);
    const float inst_affected = computeAffectedToneRatio(frame, active_idx, calm_for_quiet);

    last_scatter_ = inst_scatter;
    last_affected_ratio_ = inst_affected;

    if (!quiet_initialized_) {
        quiet_rssi_ema_ = rssi_now;
        quiet_los_ema_ = los_now;
        quiet_scatter_ema_ = inst_scatter;
        quiet_initialized_ = true;
    }

    if (!is_moving) {
        was_moving_ = false;
        has_ema_prob_ = false;
        active_class_ = "none";
        metric_win_.clear();

        if (calm_for_quiet && ++quiet_streak_ >= 15) {
            quiet_rssi_ema_ = 0.98f * quiet_rssi_ema_ + 0.02f * rssi_now;
            quiet_los_ema_ = 0.98f * quiet_los_ema_ + 0.02f * los_now;
            quiet_scatter_ema_ = 0.98f * quiet_scatter_ema_ + 0.02f * inst_scatter;
        } else if (frame.doppler_energy_db > 3.5f) {
            quiet_streak_ = 0;
        }
        syncQuietOutputs(frame, spectral_spread);
        return;
    }

    quiet_streak_ = 0;
    if (!was_moving_) {
        was_moving_ = true;
        motion_start_t_ = t_sec;
    }
    const double motion_dur_s = std::max(0.0, t_sec - motion_start_t_);

    const float inst_rssi_drop = std::clamp(quiet_rssi_ema_ - rssi_now, 0.0f, 15.0f);
    const float inst_los_drop = std::clamp(quiet_los_ema_ - los_now, 0.0f, 0.8f);
    const float inst_accel_abs = std::abs(frame.doppler_accel_mps2);

    metric_win_.push_back({t_sec, inst_rssi_drop, inst_los_drop, inst_affected, inst_accel_abs});
    while (!metric_win_.empty() && (t_sec - metric_win_.front().t_sec > kPeakHoldSec)) {
        metric_win_.pop_front();
    }

    float peak_rssi_drop = 0.0f;
    float peak_los_drop = 0.0f;
    float peak_affected = 0.0f;
    float peak_accel = 0.0f;
    for (const auto &mp : metric_win_) {
        peak_rssi_drop = std::max(peak_rssi_drop, mp.rssi_drop);
        peak_los_drop = std::max(peak_los_drop, mp.los_drop);
        peak_affected = std::max(peak_affected, mp.affected_ratio);
        peak_accel = std::max(peak_accel, mp.accel_abs);
    }

    const float delta_scatter = std::max(0.0f, inst_scatter - quiet_scatter_ema_);
    last_rssi_drop_ = peak_rssi_drop;
    last_los_drop_ = peak_los_drop;
    last_affected_ratio_ = peak_affected;

    // 1. Body shadowing (Fresnel zone 1 blockage)
    const float shadow_score = clamp01(0.65f * (peak_rssi_drop / 3.5f) + 0.35f * (peak_los_drop / 0.16f));

    // 2. Spatial/spectral scattering extent
    const float extent_score = clamp01(0.55f * (peak_affected / 0.45f) + 0.45f * (delta_scatter / 0.18f));

    // 3. Doppler spectral width & continuity
    const float kinematic_score =
        clamp01(0.65f * (spectral_spread / 0.35f) + 0.35f * static_cast<float>(std::min(1.0, motion_dur_s / 2.0)));

    // Sharp low-shadowing acceleration bursts suggest a fast low-profile pet darting near the link
    const float pet_spike_penalty =
        (peak_rssi_drop < 0.8f && peak_los_drop < 0.04f && peak_affected < 0.25f && peak_accel > 8.0f) ? 0.18f : 0.0f;

    const float raw_evidence = 0.40f * shadow_score + 0.35f * extent_score + 0.25f * kinematic_score - pet_spike_penalty;
    const float inst_human_prob = 1.0f / (1.0f + std::exp(-6.5f * (raw_evidence - 0.46f)));

    if (!has_ema_prob_) {
        ema_human_prob_ = inst_human_prob;
        has_ema_prob_ = true;
    } else {
        ema_human_prob_ = 0.75f * ema_human_prob_ + 0.25f * inst_human_prob;
    }

    if (ema_human_prob_ >= 0.58f) {
        active_class_ = "human";
    } else if (ema_human_prob_ <= 0.42f) {
        active_class_ = "pet";
    } else if (active_class_ == "none") {
        active_class_ = "uncertain";
    }

    frame.target_class = active_class_;
    frame.human_confidence = ema_human_prob_;
    frame.pet_confidence = 1.0f - ema_human_prob_;
    frame.csi_ratio_scatter = delta_scatter;
    frame.affected_tone_ratio = peak_affected;
    frame.rssi_drop_db = peak_rssi_drop;
    frame.los_drop = peak_los_drop;
    frame.doppler_spectral_spread = spectral_spread;
}

PetHumanClassifier::MultiTxResult PetHumanClassifier::fuseMultiTx(const std::vector<MultiTxInput> &inputs) {
    MultiTxResult res;
    std::vector<const MultiTxInput *> active_links;
    for (const auto &in : inputs) {
        if (in.live && in.motion_calibrated)
            active_links.push_back(&in);
    }
    if (active_links.empty())
        return res;

    bool any_moving = false;
    float max_e = 0.0f;
    float min_e = 1e9f;
    double weighted_h = 0.0;
    double weight_sum = 0.0;
    const MultiTxInput *high_link = nullptr;
    const MultiTxInput *low_link = nullptr;

    for (const auto *in : active_links) {
        if (in->moving)
            any_moving = true;
        max_e = std::max(max_e, in->energy_db);
        min_e = std::min(min_e, in->energy_db);
        if (in->role == "high")
            high_link = in;
        else if (in->role == "low")
            low_link = in;

        const double w = std::max(0.5, static_cast<double>(in->energy_db));
        if (in->moving) {
            weighted_h += w * static_cast<double>(in->human_confidence);
            weight_sum += w;
        }
    }

    if (!any_moving) {
        res.target_class = "none";
        return res;
    }

    float base_h = (weight_sum > 0.0) ? static_cast<float>(weighted_h / weight_sum) : 0.5f;

    if (high_link && low_link) {
        const float e_hi = std::max(0.0f, high_link->energy_db);
        const float e_lo = std::max(0.0f, low_link->energy_db);
        res.high_low_ratio = (e_lo > 0.25f) ? std::min(4.0f, e_hi / e_lo) : (e_hi > 1.0f ? 4.0f : 1.0f);
        // Human excites both high and low elevation links; pet primarily excites the low floor link
        if (e_hi >= 3.5f && e_lo >= 3.5f && res.high_low_ratio >= 0.35f) {
            base_h = clamp01(base_h + 0.28f);
        } else if (e_lo >= 5.5f && e_hi < 2.8f && res.high_low_ratio < 0.30f) {
            base_h = clamp01(base_h - 0.30f);
        }
    } else if (active_links.size() >= 2) {
        const float sym_ratio = (max_e > 0.5f) ? (min_e / max_e) : 0.0f;
        res.high_low_ratio = sym_ratio;
        if (min_e >= 3.5f && sym_ratio >= 0.35f) {
            base_h = clamp01(base_h + 0.18f);
        } else if (max_e >= 5.5f && sym_ratio < 0.25f && base_h < 0.55f) {
            base_h = clamp01(base_h - 0.15f);
        }
    }

    res.human_confidence = base_h;
    res.pet_confidence = 1.0f - base_h;
    if (base_h >= 0.55f) {
        res.target_class = "human";
    } else if (base_h <= 0.45f) {
        res.target_class = "pet";
    } else {
        res.target_class = "uncertain";
    }
    return res;
}
