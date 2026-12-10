#include "motion.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <numeric>
#include <sstream>

namespace {
constexpr double kFs = 100.0;
constexpr double kHalfLambda = 0.5 * (3.0e8 / 5.22e9); // 0.0287356 m ở 5.22 GHz
constexpr size_t kNoverlap = 56;
constexpr size_t kHopSamples = MotionDetector::kStftNperseg - kNoverlap; // 8 -> 0.08 s
constexpr size_t kWinSamples = 160;                                     // 1.6 s @ 100 Hz
constexpr double kWinS = 1.6;
constexpr double kStepS = 0.25;
constexpr double kLeftCtx = 0.20;
constexpr double kLookahead = 0.05;
constexpr double kUsableMarginS = 0.12;
constexpr double kMaxGapS = 0.45;
constexpr double kSegmentBreakS = 1.0;
constexpr size_t kMinPacketsInWin = 32;
constexpr double kGlitchDropDb = 10.0;
constexpr double kPi = 3.14159265358979323846;

constexpr size_t kCalTargetPackets = 160; // ~1.8 - 2.5s @ 85 Hz
constexpr size_t kCalMaxPackets = 260;

// Ngưỡng chuyển nhánh Vĩ mô trên thang năng lượng Doppler 42 sóng (0..35 dB)
constexpr float kEnterMacroEnergyDb = 6.5f;
constexpr float kEnterMacroSoftDb = 5.5f;
constexpr float kEnterMacroSoftF90 = 2.0f;
constexpr float kExitMacroEnergyDb = 3.2f;
constexpr size_t kMacroEnterCols = 3;
constexpr size_t kMacroExitCols = 6;

const std::array<int, 4> kBlockOrder = {0, 1, 3, 2};

// Butterworth Thông cao bậc 4 (fc = 2.0 Hz @ 100 Hz)
const std::array<std::array<double, 6>, 2> kSosHp2 = {{
    {0.9211271874851805, -1.842254374970361, 0.9211271874851805, 1.0, -1.8934156010225003, 0.9084644129492953},
    {0.9211271874851805, -1.842254374970361, 0.9211271874851805, 1.0, -1.7783134881394351, 0.7924474718329471}
}};

// Butterworth Thông dải bậc 4 (2.0 - 25.0 Hz @ 100 Hz)
const std::array<std::array<double, 6>, 4> kSosBp = {{
    {0.5185973319084708, 0.0, -0.5185973319084708, 1.0, -1.9010770239721422, 0.9166483995980822},
    {0.5185973319084708, 0.0, -0.5185973319084708, 1.0, -0.022338233168739296, 0.4905112603903249},
    {0.5185973319084708, 0.0, -0.5185973319084708, 1.0, -1.7581297267256453, 0.775717749070452},
    {0.5185973319084708, 0.0, -0.5185973319084708, 1.0, -0.12041208909055363, 0.05609974748408158}
}};

template <size_t NSec>
std::vector<double> sosfiltfilt(const std::array<std::array<double, 6>, NSec> &sos,
                                const std::vector<double> &x) {
    const size_t n = x.size();
    if (n < 6)
        return x;

    const size_t pad = std::min(n - 1, static_cast<size_t>(15));
    std::vector<double> work(n + 2 * pad);
    for (size_t i = 0; i < pad; ++i)
        work[i] = 2.0 * x[0] - x[pad - i];
    for (size_t i = 0; i < n; ++i)
        work[pad + i] = x[i];
    for (size_t i = 0; i < pad; ++i)
        work[pad + n + i] = 2.0 * x[n - 1] - x[n - 2 - i];

    auto runSos = [&](std::vector<double> &sig) {
        for (size_t s = 0; s < NSec; ++s) {
            const double b0 = sos[s][0], b1 = sos[s][1], b2 = sos[s][2];
            const double a1 = sos[s][4], a2 = sos[s][5];
            double z1 = 0.0, z2 = 0.0;
            for (size_t i = 0; i < sig.size(); ++i) {
                const double xi = sig[i];
                const double yi = b0 * xi + z1;
                z1 = b1 * xi - a1 * yi + z2;
                z2 = b2 * xi - a2 * yi;
                sig[i] = yi;
            }
        }
    };

    runSos(work);
    std::reverse(work.begin(), work.end());
    runSos(work);
    std::reverse(work.begin(), work.end());
    return std::vector<double>(work.begin() + pad, work.begin() + pad + n);
}

bool hasValidCsiSamples(const CSIData &frame) {
    if (frame.chains.empty()) return false;
    const size_t nch = std::min<size_t>(frame.chains.size(), 2);
    for (size_t c = 0; c < nch; ++c) {
        const auto &amps = frame.chains[c].amplitudes;
        if (amps.empty()) return false;
        float max_amp = 0.0f;
        for (size_t i = 0; i < amps.size(); i += 8) {
            if (amps[i] > max_amp) max_amp = amps[i];
        }
        if (max_amp <= 1.0f) return false;
    }
    return true;
}

/** Trích xuất vector hình dạng kênh chuẩn hóa trên Block 2-3 (2 chain x 104 tone ngoài DC). */
bool extractBlock23Shape(const std::array<std::array<float, 212>, 3> &amp, std::array<float, 208> &out) {
    size_t k = 0;
    double sq_sum = 0.0;
    for (int c = 0; c < 2; ++c) {
        double mean_c = 0.0;
        std::array<float, 104> tmp{};
        size_t j = 0;
        for (int t = 106; t < 212; ++t) {
            if (t % 53 == 26) continue;
            const float v = std::log1pf(std::max(0.0f, amp[c][t]));
            tmp[j++] = v;
            mean_c += v;
        }
        mean_c /= 104.0;
        for (size_t i = 0; i < 104; ++i) {
            const float d = tmp[i] - static_cast<float>(mean_c);
            out[k++] = d;
            sq_sum += static_cast<double>(d) * static_cast<double>(d);
        }
    }
    if (sq_sum <= 1.0e-8) return false;
    const float inv = static_cast<float>(1.0 / std::sqrt(sq_sum));
    for (float &v : out) v *= inv;
    return true;
}

float dot208(const std::array<float, 208> &a, const std::array<float, 208> &b) {
    double s = 0.0;
    for (size_t i = 0; i < 208; ++i) {
        s += static_cast<double>(a[i]) * static_cast<double>(b[i]);
    }
    return static_cast<float>(s);
}

/** Sandwich Outlier Guard: đánh dấu các xung tráo MAC cô lập 1-2 gói mà vẫn bảo toàn chuyển động thật. */
void applySandwichOutlierGuard(const std::vector<std::array<float, 208>> &shapes,
                               const std::vector<uint8_t> &shape_ok,
                               std::vector<uint8_t> &valid_3x4) {
    const size_t M = shapes.size();
    if (M < 3 || shape_ok.size() != M || valid_3x4.size() < M * 12) return;

    constexpr float kNeighborMatchMin = 0.80f;
    constexpr float kMidDivergeMax = 0.74f;
    constexpr float kMarginMin = 0.16f;

    std::vector<uint8_t> is_outlier(M, 0);

    // Chặng 1: xung cô lập 1 gói (A - B - A)
    for (size_t mi = 1; mi + 1 < M; ++mi) {
        if (!shape_ok[mi - 1] || !shape_ok[mi] || !shape_ok[mi + 1]) continue;
        if (is_outlier[mi - 1] || is_outlier[mi] || is_outlier[mi + 1]) continue;
        const float c_lr = dot208(shapes[mi - 1], shapes[mi + 1]);
        if (c_lr < kNeighborMatchMin) continue;
        const float c_max = std::max(dot208(shapes[mi - 1], shapes[mi]), dot208(shapes[mi], shapes[mi + 1]));
        if (c_max < kMidDivergeMax && (c_lr - c_max) >= kMarginMin) {
            is_outlier[mi] = 1;
        }
    }

    // Chặng 2: xung cô lập 2 gói liên tiếp (A - B - B - A)
    for (size_t mi = 1; mi + 2 < M; ++mi) {
        if (!shape_ok[mi - 1] || !shape_ok[mi] || !shape_ok[mi + 1] || !shape_ok[mi + 2]) continue;
        if (is_outlier[mi - 1] || is_outlier[mi] || is_outlier[mi + 1] || is_outlier[mi + 2]) continue;
        const float c_lr = dot208(shapes[mi - 1], shapes[mi + 2]);
        if (c_lr < kNeighborMatchMin) continue;
        const float max_m1 = std::max(dot208(shapes[mi - 1], shapes[mi]), dot208(shapes[mi], shapes[mi + 2]));
        const float max_m2 = std::max(dot208(shapes[mi - 1], shapes[mi + 1]), dot208(shapes[mi + 1], shapes[mi + 2]));
        const float worst_mid = std::max(max_m1, max_m2);
        if (worst_mid < kMidDivergeMax && (c_lr - worst_mid) >= kMarginMin) {
            is_outlier[mi] = 1;
            is_outlier[mi + 1] = 1;
        }
    }

    size_t valid_ok = 0;
    size_t masked = 0;
    for (size_t mi = 0; mi < M; ++mi) {
        if (shape_ok[mi] && !is_outlier[mi]) ++valid_ok;
        if (is_outlier[mi]) ++masked;
    }
    // Không bao giờ che vượt quá ngưỡng an toàn để tránh làm rỗng nội suy
    if (masked == 0 || valid_ok < std::max<size_t>(16, M / 3)) return;

    for (size_t mi = 0; mi < M; ++mi) {
        if (!is_outlier[mi]) continue;
        for (int g = 0; g < 12; ++g) {
            valid_3x4[mi * 12 + g] = 0;
        }
    }
}

double medianVal(std::vector<double> v) {
    if (v.empty())
        return 0.0;
    const size_t m = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + m, v.end());
    return v[m];
}

float medianFloat(std::vector<float> v) {
    if (v.empty())
        return 0.0f;
    const size_t m = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + m, v.end());
    return v[m];
}

float safeVal(float v) {
    return std::isfinite(v) ? v : 0.0f;
}
} // namespace

MotionDetector::MotionDetector() {
    initBasis();
    reset();
}

void MotionDetector::initBasis() {
    if (basis_ready_)
        return;

    std::array<double, kStftNperseg> hann{};
    double win_sum = 0.0;
    for (size_t i = 0; i < kStftNperseg; ++i) {
        hann[i] = 0.5 * (1.0 - std::cos(2.0 * kPi * static_cast<double>(i) / static_cast<double>(kStftNperseg)));
        win_sum += hann[i];
    }
    spec_scale_sq_ = 1.0 / (win_sum * win_sum);

    // 27 Doppler bins: 2.5 <= f <= 45.0 Hz (k = 2..28, df = 100/64 = 1.5625 Hz)
    size_t bi = 0;
    for (int k = 0; k <= 32 && bi < kNumDopplerBins; ++k) {
        const double f = static_cast<double>(k) * (kFs / static_cast<double>(kStftNperseg));
        if (f >= 2.5 && f <= 45.0) {
            doppler_freqs_[bi] = f;
            for (size_t m = 0; m < kStftNperseg; ++m) {
                const double ang = 2.0 * kPi * static_cast<double>(k * m) / static_cast<double>(kStftNperseg);
                cos_dft_[bi][m] = hann[m] * std::cos(ang);
                sin_dft_[bi][m] = hann[m] * std::sin(ang);
            }
            ++bi;
        }
    }
    basis_ready_ = true;
}

void MotionDetector::setSharedOrigin(uint64_t tsf_origin_us, uint64_t host_origin_ns) {
    if (has_shared_origin_) return;
    has_shared_origin_ = true;
    shared_tsf_origin_us_ = tsf_origin_us;
    shared_host_origin_ns_ = host_origin_ns;
}

void MotionDetector::reset() {
    has_shared_origin_ = false;
    shared_tsf_origin_us_ = 0;
    shared_host_origin_ns_ = 0;
    has_time_origin_ = false;
    tsf_origin_us_ = 0;
    last_tsf_us_ = 0;
    last_host_ns_ = 0;
    time_shift_s_ = 0.0;
    latest_t_s_ = 0.0;
    next_start_s_ = 0.0;
    has_next_start_ = false;
    last_col_t_s_ = -1.0e18;

    packets_.clear();
    cal_packets_.clear();
    tones_calibrated_ = false;
    floor_calibrated_ = false;
    quiet_floor_db_ = -38.0;
    flat_pos_in_b23_.fill(0);

    trace_cols_.clear();
    ++doppler_version_;
    macro_enter_cols_ = 0;
    macro_quiet_cols_ = 0;

    motion_calibrated_ = false;
    calibration_sample_stable_ = false;
    presence_detected_ = false;
    doppler_ready_ = false;
    motion_window_samples_ = 0;
    last_motion_score_ = 0.0f;
    last_doppler_score_ = 0.0f;
    last_energy_db_ = 0.0f;
    last_f90_hz_ = 0.0f;
    last_velocity_mps_ = 0.0f;
    last_accel_mps2_ = 0.0f;
    last_rms_db_ = 0.0f;
    motion_threshold_high_ = kEnterMacroEnergyDb / 25.0f;
    motion_threshold_low_ = kExitMacroEnergyDb / 25.0f;

    fb_prev_chains_.clear();
    fb_decorr_win_.clear();
    fb_cal_win_.clear();
    fb_has_agc_ = false;
    fb_high_streak_ = 0;
    fb_low_streak_ = 0;
}

void MotionDetector::syncOutputFlags(CSIData &frame) const {
    frame.motion_window_samples = motion_window_samples_;
    frame.motion_ready = doppler_ready_ || !fb_decorr_win_.empty();
    frame.motion_score = last_motion_score_;
    frame.doppler_score = last_doppler_score_;
    frame.doppler_energy_db = last_energy_db_;
    frame.doppler_hz = last_f90_hz_;
    frame.doppler_velocity_mps = last_velocity_mps_;
    frame.doppler_accel_mps2 = last_accel_mps2_;
    frame.doppler_rms_db = last_rms_db_;
    frame.doppler_quiet_floor_db = static_cast<float>(quiet_floor_db_);
    frame.doppler_ready = doppler_ready_;
    frame.motion_calibrated = motion_calibrated_;
    frame.motion_calibration_frames =
        motion_calibrated_
            ? 40
            : std::min<size_t>(40, (cal_packets_.size() * 40) / kCalTargetPackets);
    frame.motion_calibration_stable = motion_calibrated_ || calibration_sample_stable_;
    frame.motion_threshold_high = motion_threshold_high_;
    frame.motion_threshold_low = motion_threshold_low_;
    frame.presence_detected = presence_detected_;
}

void MotionDetector::calibrateTop42Tones() {
    const size_t n = cal_packets_.size();
    if (n < 40)
        return;

    struct Cand {
        int chain = 0;
        int tone = 0;
        int block = 2;
        double std_db = 0.0;
    };
    std::vector<Cand> cands;
    cands.reserve(208);

    // Đánh giá độ phẳng từng subcarrier thuộc Block 2-3 trên 2 ăng-ten chính (Chain 0, Chain 1)
    for (int c : {0, 1}) {
        for (int t = 106; t < 212; ++t) {
            if (t % 53 == 26)
                continue;
            const int blk = t / 53;
            std::vector<double> vals(n);
            for (size_t i = 0; i < n; ++i) {
                double s = 0.0;
                int cnt = 0;
                for (int k = blk * 53; k < (blk + 1) * 53; ++k) {
                    if (k % 53 != 26) {
                        s += 20.0 * std::log10(std::max(static_cast<double>(cal_packets_[i].amp[c][k]), 1.0));
                        ++cnt;
                    }
                }
                const double mu = s / std::max(1, cnt);
                vals[i] = 20.0 * std::log10(std::max(static_cast<double>(cal_packets_[i].amp[c][t]), 1.0)) - mu;
            }
            const double mean = std::accumulate(vals.begin(), vals.end(), 0.0) / static_cast<double>(n);
            double var = 0.0;
            for (double v : vals)
                var += (v - mean) * (v - mean);
            cands.push_back({c, t, blk, std::sqrt(var / static_cast<double>(n))});
        }
    }

    std::sort(cands.begin(), cands.end(),
              [](const Cand &a, const Cand &b) { return a.std_db < b.std_db; });

    // Nếu môi trường đang yên tĩnh (med_std <= 0.60 dB) hoặc đã đợi quá kCalMaxPackets -> chốt 42 sóng
    const double check_std = cands.size() >= kFlatToneCount ? cands[kFlatToneCount / 2].std_db : 0.5;
    if (check_std <= 0.60 || n >= kCalMaxPackets) {
        std::vector<int> tones_no_dc;
        tones_no_dc.reserve(208);
        for (int b : kBlockOrder) {
            for (int t = b * 53; t < (b + 1) * 53; ++t) {
                if (t % 53 != 26)
                    tones_no_dc.push_back(t);
            }
        }

        // Xây ánh xạ vị trí trong Block 2-3 (312 cột = 3 chains x 104 tones)
        for (size_t f = 0; f < kFlatToneCount; ++f) {
            const Cand &cd = cands[std::min(f, cands.size() - 1)];
            flat_42_[f].chain = cd.chain;
            flat_42_[f].tone = cd.tone;
            flat_42_[f].block = cd.block;

            int b23_idx = 0;
            int found = 0;
            for (int c = 0; c < 3; ++c) {
                for (int tn : tones_no_dc) {
                    if (tn / 53 >= 2) {
                        if (c == cd.chain && tn == cd.tone) {
                            found = b23_idx;
                        }
                        ++b23_idx;
                    }
                }
            }
            flat_42_[f].b23_idx = found;
            flat_pos_in_b23_[f] = found;
        }
        tones_calibrated_ = true;
        calibration_sample_stable_ = true;
        if (check_std > 0.60) {
            // Đã quá thời gian chờ khi người vẫn đi lại -> dùng sàn mặc định -38 dB và mở khóa ngay
            floor_calibrated_ = true;
            quiet_floor_db_ = -38.0;
            motion_calibrated_ = true;
        }
    }
}

bool MotionDetector::stepDopplerWindow() {
    if (!has_next_start_)
        return false;

    if (latest_t_s_ - (next_start_s_ + kWinS + kLookahead) > kStepS) {
        const double skips = std::floor((latest_t_s_ - kLookahead - kWinS - next_start_s_) / kStepS);
        if (skips > 0.0)
            next_start_s_ += skips * kStepS;
    }

    const double start = next_start_s_;
    const double end = start + kWinS;
    if (latest_t_s_ < end + kLookahead)
        return false;

    std::vector<const Packet42 *> sel;
    std::vector<double> t_in;
    for (const auto &p : packets_) {
        if (p.t_sec >= start - kLeftCtx && p.t_sec <= end + kLookahead) {
            sel.push_back(&p);
            if (p.t_sec >= start - 1.0e-9 && p.t_sec <= end + 1.0e-9) {
                t_in.push_back(p.t_sec);
            }
        }
    }
    next_start_s_ = start + kStepS;

    if (t_in.size() < kMinPacketsInWin)
        return false;

    double max_gap = std::max(t_in.front() - start, end - t_in.back());
    for (size_t i = 1; i < t_in.size(); ++i)
        max_gap = std::max(max_gap, t_in[i] - t_in[i - 1]);
    if (max_gap > kMaxGapS + 1.0e-9)
        return false;

    const size_t M = sel.size();

    // Bước 4.2: group_validity (3 chains x 4 blocks, median trượt k = 9, drop = -10 dB)
    std::vector<double> levels(M * 12, 0.0);
    for (size_t mi = 0; mi < M; ++mi) {
        const Packet42 *p = sel[mi];
        for (int c = 0; c < 3; ++c) {
            for (int b = 0; b < 4; ++b) {
                std::array<double, 52> vals{};
                size_t vi = 0;
                for (int t = b * 53; t < (b + 1) * 53; ++t) {
                    if (t % 53 != 26 && vi < 52) {
                        vals[vi++] = 20.0 * std::log10(std::max(static_cast<double>(p->amp[c][t]), 1.0e-12));
                    }
                }
                std::nth_element(vals.begin(), vals.begin() + 26, vals.end());
                levels[mi * 12 + c * 4 + b] = vals[26];
            }
        }
    }

    std::vector<uint8_t> valid_3x4(M * 12, 1);
    for (int g = 0; g < 12; ++g) {
        for (size_t mi = 0; mi < M; ++mi) {
            std::vector<double> w9;
            w9.reserve(9);
            for (int d = -4; d <= 4; ++d) {
                const size_t idx = static_cast<size_t>(std::clamp(static_cast<int>(mi) + d, 0, static_cast<int>(M) - 1));
                w9.push_back(levels[idx * 12 + g]);
            }
            const double ref = medianVal(std::move(w9));
            valid_3x4[mi * 12 + g] = ((levels[mi * 12 + g] - ref) > -kGlitchDropDb) ? 1 : 0;
        }
    }

    // Sandwich Outlier Guard: lọc xung tráo MAC cô lập 1-2 nhịp để Bước 4.5 nội suy mượt mà
    std::vector<std::array<float, 208>> shapes(M);
    std::vector<uint8_t> shape_ok(M, 0);
    for (size_t mi = 0; mi < M; ++mi) {
        const bool chain01_b23_valid = valid_3x4[mi * 12 + 2] && valid_3x4[mi * 12 + 3] &&
                                       valid_3x4[mi * 12 + 6] && valid_3x4[mi * 12 + 7];
        if (chain01_b23_valid && extractBlock23Shape(sel[mi]->amp, shapes[mi])) {
            shape_ok[mi] = 1;
        }
    }
    applySandwichOutlierGuard(shapes, shape_ok, valid_3x4);

    // Bước 4.3 & 4.4: Tính trung bình AGC theo từng nhóm trên ĐỦ Block 2-3 (312 cột) trước khi trích 42 sóng
    // Cụ thể: 6 nhóm (c in {0,1,2}, b in {2,3}) -> chỉ trừ mu trên đúng các cột của 42 sóng thuộc nhóm đó,
    // nhưng giá trị mu vẫn tính chuẩn trên toàn bộ 52 tone ngoài DC của mỗi (c, b).
    std::vector<double> grp_mu(M * 12, 0.0);
    for (size_t mi = 0; mi < M; ++mi) {
        const Packet42 *p = sel[mi];
        for (int c = 0; c < 3; ++c) {
            for (int b : {2, 3}) {
                if (!valid_3x4[mi * 12 + c * 4 + b])
                    continue;
                double sum = 0.0;
                int cnt = 0;
                for (int t = b * 53; t < (b + 1) * 53; ++t) {
                    if (t % 53 != 26) {
                        sum += 20.0 * std::log10(std::max(static_cast<double>(p->amp[c][t]), 1.0e-12));
                        ++cnt;
                    }
                }
                grp_mu[mi * 12 + c * 4 + b] = (cnt > 0) ? (sum / static_cast<double>(cnt)) : 0.0;
            }
        }
    }

    // Bước 4.5 - 4.7 trên 42 sóng phẳng: fill_invalid -> Hampel(7, 3.0) -> nội suy lưới 100 Hz (160 điểm)
    std::vector<std::vector<double>> a42(kFlatToneCount, std::vector<double>(kWinSamples, 0.0));
    for (size_t f = 0; f < kFlatToneCount; ++f) {
        const int c = flat_42_[f].chain;
        const int t = flat_42_[f].tone;
        const int b = flat_42_[f].block;
        const int g = c * 4 + b;

        std::vector<double> t_ok, v_ok;
        t_ok.reserve(M);
        v_ok.reserve(M);
        for (size_t mi = 0; mi < M; ++mi) {
            if (valid_3x4[mi * 12 + g]) {
                const double db_val = 20.0 * std::log10(std::max(static_cast<double>(sel[mi]->amp[c][t]), 1.0e-12));
                t_ok.push_back(sel[mi]->t_sec);
                v_ok.push_back(db_val - grp_mu[mi * 12 + g]);
            }
        }
        if (v_ok.size() < 2)
            continue;

        std::vector<double> col_filled(M, 0.0);
        size_t cur = 0;
        for (size_t mi = 0; mi < M; ++mi) {
            const double tm = sel[mi]->t_sec;
            while (cur + 1 < t_ok.size() && t_ok[cur + 1] < tm)
                ++cur;
            if (tm <= t_ok.front())
                col_filled[mi] = v_ok.front();
            else if (tm >= t_ok.back())
                col_filled[mi] = v_ok.back();
            else {
                const double w = (tm - t_ok[cur]) / std::max(1.0e-9, t_ok[cur + 1] - t_ok[cur]);
                col_filled[mi] = (1.0 - w) * v_ok[cur] + w * v_ok[cur + 1];
            }
        }

        // Hampel(k=7, t=3.0)
        std::vector<double> col_hampel = col_filled;
        for (size_t mi = 0; mi < M; ++mi) {
            std::vector<double> w7(7);
            for (int d = -3; d <= 3; ++d) {
                const size_t idx = static_cast<size_t>(std::clamp(static_cast<int>(mi) + d, 0, static_cast<int>(M) - 1));
                w7[d + 3] = col_filled[idx];
            }
            const double med = medianVal(w7);
            for (double &val : w7)
                val = std::abs(val - med);
            const double mad = medianVal(w7);
            if (std::abs(col_filled[mi] - med) > 3.0 * (1.4826 * mad + 1.0e-9))
                col_hampel[mi] = med;
        }

        // Nội suy tuyến tính lên lưới đều 100 Hz
        cur = 0;
        for (size_t gi = 0; gi < kWinSamples; ++gi) {
            const double tg = start + static_cast<double>(gi) / kFs;
            while (cur + 1 < M && sel[cur + 1]->t_sec < tg)
                ++cur;
            const double t0 = sel[cur]->t_sec;
            const size_t c1 = std::min(cur + 1, M - 1);
            const double t1 = sel[c1]->t_sec;
            const double w = (c1 > cur && t1 > t0) ? std::clamp((tg - t0) / (t1 - t0), 0.0, 1.0) : 0.0;
            a42[f][gi] = (1.0 - w) * col_hampel[cur] + w * col_hampel[c1];
        }
    }

    // Bước 5.1 & 5.2: Butterworth HP 2 Hz + BP 2-25 Hz + STFT (21 khung, mỗi khung 27 bin)
    constexpr size_t n_frames = (kWinSamples / kHopSamples) + 1; // 21
    std::vector<double> pb(kNumDopplerBins * n_frames, 0.0);
    std::vector<double> rms_bp_sq(kWinSamples, 0.0);

    for (size_t f = 0; f < kFlatToneCount; ++f) {
        const std::vector<double> hp = sosfiltfilt(kSosHp2, a42[f]);
        const std::vector<double> bp = sosfiltfilt(kSosBp, a42[f]);
        for (size_t gi = 0; gi < kWinSamples; ++gi)
            rms_bp_sq[gi] += bp[gi] * bp[gi];

        for (size_t ti = 0; ti < n_frames; ++ti) {
            const int center = static_cast<int>(ti * kHopSamples);
            const int seg_start = center - static_cast<int>(kStftNperseg / 2);
            for (size_t bi = 0; bi < kNumDopplerBins; ++bi) {
                double sr = 0.0, si = 0.0;
                for (size_t m = 0; m < kStftNperseg; ++m) {
                    const int src = seg_start + static_cast<int>(m);
                    const double xv = (src >= 0 && src < static_cast<int>(kWinSamples)) ? hp[src] : 0.0;
                    sr += xv * cos_dft_[bi][m];
                    si -= xv * sin_dft_[bi][m];
                }
                pb[bi * n_frames + ti] += (sr * sr + si * si) * spec_scale_sq_;
            }
        }
    }
    for (double &v : pb)
        v /= static_cast<double>(kFlatToneCount);

    // Tự hiệu chuẩn sàn nhiễu tĩnh trên cửa sổ STFT sạch đầu tiên (kẹp an toàn trong [-38.5, -28.0] dB)
    if (!floor_calibrated_) {
        std::vector<double> raw_dbs;
        raw_dbs.reserve(n_frames);
        for (size_t ti = 0; ti < n_frames; ++ti) {
            double tot_p = 0.0;
            for (size_t bi = 0; bi < kNumDopplerBins; ++bi)
                tot_p += pb[bi * n_frames + ti];
            raw_dbs.push_back(10.0 * std::log10(tot_p / static_cast<double>(kNumDopplerBins) + 1.0e-12));
        }
        const double med_raw = medianVal(std::move(raw_dbs));
        quiet_floor_db_ = std::clamp(med_raw, -38.5, -28.0);
        floor_calibrated_ = true;
        motion_calibrated_ = true;
    }

    // Bước 5.3 & 5.4: spec_db, energy_db, gate, f90, v(t), rms_db
    std::vector<double> v_raw(n_frames, 0.0);
    std::vector<double> f90_gated(n_frames, 0.0);
    std::vector<double> e_db(n_frames, 0.0);
    std::vector<std::array<float, kNumDopplerBins>> spec_cols(n_frames);

    for (size_t ti = 0; ti < n_frames; ++ti) {
        double tot_p = 0.0;
        for (size_t bi = 0; bi < kNumDopplerBins; ++bi) {
            const double pv = pb[bi * n_frames + ti];
            tot_p += pv;
            const double cell_db = std::clamp(10.0 * std::log10(pv + 1.0e-12) - quiet_floor_db_, 0.0, 35.0);
            spec_cols[ti][bi] = static_cast<float>(cell_db);
        }
        const double mean_p = tot_p / static_cast<double>(kNumDopplerBins);
        e_db[ti] = std::clamp(10.0 * std::log10(mean_p + 1.0e-12) - quiet_floor_db_, 0.0, 35.0);

        const double e_lin = std::max(0.0, e_db[ti] - 2.0);
        const double gate = (e_lin * e_lin) / (e_lin * e_lin + 16.0);
        const double safe_tot = std::max(tot_p, 1.0e-12);
        double csum = 0.0;
        double f90_raw = doppler_freqs_.back();
        bool found90 = false;
        double f_cent = 0.0;
        for (size_t bi = 0; bi < kNumDopplerBins; ++bi) {
            const double pv = pb[bi * n_frames + ti];
            csum += pv;
            if (!found90 && csum >= 0.90 * safe_tot) {
                f90_raw = doppler_freqs_[bi];
                found90 = true;
            }
            f_cent += doppler_freqs_[bi] * pv;
        }
        f_cent /= safe_tot;
        f90_gated[ti] = f90_raw * gate;
        v_raw[ti] = std::clamp(kHalfLambda * (0.65 * f_cent + 0.35 * f90_raw) * gate, 0.0, 4.5);
    }

    // Savitzky-Golay (5, 2): [-3, 12, 17, 12, -3]/35
    std::vector<double> v_smooth = v_raw;
    for (size_t ti = 2; ti + 2 < n_frames; ++ti) {
        v_smooth[ti] = std::clamp((-3.0 * v_raw[ti - 2] + 12.0 * v_raw[ti - 1] + 17.0 * v_raw[ti] +
                                   12.0 * v_raw[ti + 1] - 3.0 * v_raw[ti + 2]) / 35.0,
                                  0.0, 4.5);
    }

    // Bước 6: Cắt bỏ 0.12 s mép zero-pad và nối cột mới sạch vào trace_cols_
    bool pushed = false;
    const double usable_end = end - kUsableMarginS;
    for (size_t ti = 0; ti < n_frames; ++ti) {
        const double tj = start + static_cast<double>(ti * kHopSamples) / kFs;
        if (tj > last_col_t_s_ + 1.0e-6 && tj <= usable_end + 1.0e-6) {
            last_col_t_s_ = tj;
            DopplerCol col;
            col.t = tj;
            col.db = spec_cols[ti];
            col.f90_hz = static_cast<float>(f90_gated[ti]);
            col.energy_db = static_cast<float>(e_db[ti]);
            col.velocity_mps = static_cast<float>(v_smooth[ti]);
            const size_t gi = std::min(ti * kHopSamples, kWinSamples - 1);
            col.rms_db = static_cast<float>(std::sqrt(rms_bp_sq[gi] / static_cast<double>(kFlatToneCount)));
            trace_cols_.push_back(std::move(col));
            while (trace_cols_.size() > kTraceCapacity)
                trace_cols_.pop_front();
            pushed = true;

            // Cập nhật trạng thái chuyển nhánh Vĩ mô trên từng cột sạch 0.08 s
            const bool is_active =
                (col.energy_db >= kEnterMacroEnergyDb) ||
                (col.energy_db >= kEnterMacroSoftDb && col.f90_hz >= kEnterMacroSoftF90);
            if (is_active) {
                macro_quiet_cols_ = 0;
                if (++macro_enter_cols_ >= kMacroEnterCols) {
                    presence_detected_ = true;
                    macro_enter_cols_ = kMacroEnterCols;
                }
            } else if (col.energy_db <= kExitMacroEnergyDb) {
                macro_enter_cols_ = 0;
                if (++macro_quiet_cols_ >= kMacroExitCols) {
                    presence_detected_ = false;
                    macro_quiet_cols_ = kMacroExitCols;
                }
            } else {
                macro_enter_cols_ = 0;
            }
        }
    }

    if (pushed && !trace_cols_.empty()) {
        updateAccelTrace();
        ++doppler_version_;
        const auto &bk = trace_cols_.back();
        doppler_ready_ = true;
        last_energy_db_ = bk.energy_db;
        last_f90_hz_ = bk.f90_hz;
        last_velocity_mps_ = bk.velocity_mps;
        last_accel_mps2_ = bk.accel_mps2;
        last_rms_db_ = bk.rms_db;
        last_doppler_score_ = std::clamp(bk.energy_db / 25.0f, 0.0f, 1.0f);
        last_motion_score_ = last_doppler_score_;
    }
    return pushed;
}

void MotionDetector::updateAccelTrace() {
    const size_t n = trace_cols_.size();
    if (n < 3)
        return;

    std::vector<double> vv(n);
    for (size_t i = 0; i < n; ++i)
        vv[i] = trace_cols_[i].velocity_mps;

    std::vector<double> vvs = vv;
    if (n >= 5) {
        for (size_t i = 2; i + 2 < n; ++i) {
            vvs[i] = (-3.0 * vv[i - 2] + 12.0 * vv[i - 1] + 17.0 * vv[i] +
                      12.0 * vv[i + 1] - 3.0 * vv[i + 2]) /
                     35.0;
        }
    }

    for (size_t i = 0; i < n; ++i) {
        double dv = 0.0;
        double dt = 0.08;
        if (i == 0) {
            dv = vvs[1] - vvs[0];
            dt = trace_cols_[1].t - trace_cols_[0].t;
        } else if (i + 1 == n) {
            dv = vvs[n - 1] - vvs[n - 2];
            dt = trace_cols_[n - 1].t - trace_cols_[n - 2].t;
        } else {
            dv = vvs[i + 1] - vvs[i - 1];
            dt = trace_cols_[i + 1].t - trace_cols_[i - 1].t;
        }
        if (std::abs(dt) < 1.0e-3)
            dt = 0.08;
        trace_cols_[i].accel_mps2 = static_cast<float>(std::clamp(dv / dt, -25.0, 25.0));
    }
}

void MotionDetector::updateFallback(CSIData &frame) {
    if (fb_prev_chains_.size() != frame.chains.size()) {
        fb_prev_chains_.resize(frame.chains.size());
        for (size_t c = 0; c < frame.chains.size(); ++c)
            fb_prev_chains_[c] = frame.chains[c].amplitudes;
        for (int i = 0; i < 3; ++i)
            fb_anchor_agc_[i] = frame.agc_indices[i];
        fb_has_agc_ = true;
        fb_decorr_win_.clear();
        fb_cal_win_.clear();
        syncOutputFlags(frame);
        return;
    }

    const int d0 = std::abs(static_cast<int>(frame.agc_indices[0]) - static_cast<int>(fb_anchor_agc_[0]));
    const int d1 = (frame.chains.size() >= 2) ? std::abs(static_cast<int>(frame.agc_indices[1]) - static_cast<int>(fb_anchor_agc_[1])) : 0;
    if (fb_has_agc_ && std::max(d0, d1) > 2) {
        for (size_t c = 0; c < frame.chains.size(); ++c)
            fb_prev_chains_[c] = frame.chains[c].amplitudes;
        for (int i = 0; i < 3; ++i)
            fb_anchor_agc_[i] = frame.agc_indices[i];
        syncOutputFlags(frame);
        return;
    }
    for (int i = 0; i < 3; ++i)
        fb_anchor_agc_[i] = frame.agc_indices[i];

    const size_t chs = std::min<size_t>(frame.chains.size(), 2);
    float sum_decorr = 0.0f;
    size_t cnt = 0;
    for (size_t c = 0; c < chs; ++c) {
        const auto &curr = frame.chains[c].amplitudes;
        const auto &prev = fb_prev_chains_[c];
        if (curr.size() != prev.size() || curr.empty())
            continue;
        const float mx = std::accumulate(curr.begin(), curr.end(), 0.0f) / curr.size();
        const float my = std::accumulate(prev.begin(), prev.end(), 0.0f) / prev.size();
        float num = 0.0f, dx2 = 0.0f, dy2 = 0.0f;
        for (size_t i = 0; i < curr.size(); ++i) {
            const float dx = curr[i] - mx;
            const float dy = prev[i] - my;
            num += dx * dy;
            dx2 += dx * dx;
            dy2 += dy * dy;
        }
        const float corr = (dx2 > 1e-9f && dy2 > 1e-9f) ? std::clamp(num / std::sqrt(dx2 * dy2), -1.0f, 1.0f) : 1.0f;
        sum_decorr += std::clamp(1.0f - corr, 0.0f, 1.0f);
        ++cnt;
    }
    for (size_t c = 0; c < frame.chains.size(); ++c)
        fb_prev_chains_[c] = frame.chains[c].amplitudes;

    const float dec = cnt > 0 ? (sum_decorr / cnt) : 0.0f;
    fb_decorr_win_.push_back(dec);
    if (fb_decorr_win_.size() > 21)
        fb_decorr_win_.pop_front();
    motion_window_samples_ = fb_decorr_win_.size();

    if (fb_decorr_win_.size() == 21) {
        std::vector<float> tmp(fb_decorr_win_.begin(), fb_decorr_win_.end());
        last_motion_score_ = medianFloat(std::move(tmp));
        if (!motion_calibrated_) {
            fb_cal_win_.push_back(last_motion_score_);
            if (fb_cal_win_.size() >= 40) {
                const float bm = std::accumulate(fb_cal_win_.begin(), fb_cal_win_.end(), 0.0f) / fb_cal_win_.size();
                motion_threshold_high_ = std::clamp(bm + 0.12f, 0.18f, 0.55f);
                motion_threshold_low_ = std::clamp(bm + 0.06f, 0.10f, 0.35f);
                motion_calibrated_ = true;
            }
        } else {
            if (last_motion_score_ >= motion_threshold_high_) {
                fb_low_streak_ = 0;
                if (++fb_high_streak_ >= 4) presence_detected_ = true;
            } else if (last_motion_score_ <= motion_threshold_low_) {
                fb_high_streak_ = 0;
                if (++fb_low_streak_ >= 20) presence_detected_ = false;
            }
        }
    }
    syncOutputFlags(frame);
}

void MotionDetector::update(CSIData &frame) {
    if (frame.chains.empty()) {
        frame.motion_ready = false;
        frame.motion_score = 0.0f;
        frame.presence_detected = false;
        return;
    }

    // Lọc bỏ gói khuyết subband hoặc khung IQ toàn 0 (giữ cả gói AGC 0/64 có CSI hợp lệ)
    if (frame.is_partial_bw || !hasValidCsiSamples(frame)) {
        syncOutputFlags(frame);
        return;
    }

    // Nếu không phải 80 MHz / 3 chains / 212 tone -> fallback mượt
    if (frame.chains.size() < 3 || frame.tonesPerChain() != 212) {
        updateFallback(frame);
        return;
    }

    // Quy đổi thời gian t_sec (ưu tiên chip_tsf_us, chống reset/wrap đồng hồ)
    const uint64_t tsf = frame.chip_tsf_us > 0 ? frame.chip_tsf_us : (frame.timestamp_ns / 1000ULL);
    const uint64_t host_ns = frame.timestamp_ns;

    if (!has_time_origin_) {
        has_time_origin_ = true;
        last_tsf_us_ = tsf;
        last_host_ns_ = host_ns;
        if (has_shared_origin_) {
            if (shared_tsf_origin_us_ > 0 && tsf >= shared_tsf_origin_us_) {
                tsf_origin_us_ = shared_tsf_origin_us_;
                time_shift_s_ = 0.0;
            } else {
                tsf_origin_us_ = tsf;
                time_shift_s_ = (host_ns > shared_host_origin_ns_)
                                    ? static_cast<double>(host_ns - shared_host_origin_ns_) * 1.0e-9
                                    : 0.0;
            }
        } else {
            tsf_origin_us_ = tsf;
            time_shift_s_ = 0.0;
        }
    } else if (tsf <= last_tsf_us_) {
        if (tsf == last_tsf_us_) {
            syncOutputFlags(frame);
            return;
        }
        // Xử lý quấn vòng / reset TSF: bám theo đồng hồ đơn điệu chung của phiên thu
        double host_t = latest_t_s_ + 0.011;
        if (has_shared_origin_ && host_ns > shared_host_origin_ns_) {
            host_t = static_cast<double>(host_ns - shared_host_origin_ns_) * 1.0e-9;
        } else if (last_host_ns_ > 0 && host_ns > last_host_ns_) {
            host_t = latest_t_s_ + static_cast<double>(host_ns - last_host_ns_) * 1.0e-9;
        }
        time_shift_s_ = std::max(latest_t_s_ + 0.005, host_t);
        tsf_origin_us_ = tsf;
    }
    const double t_sec = time_shift_s_ + static_cast<double>(tsf - tsf_origin_us_) * 1.0e-6;
    last_tsf_us_ = tsf;
    last_host_ns_ = host_ns;

    if (has_next_start_ && (t_sec - latest_t_s_ > kSegmentBreakS)) {
        packets_.clear();
        next_start_s_ = t_sec;
    }

    Packet42 pkt;
    pkt.t_sec = t_sec;
    for (size_t c = 0; c < 3; ++c) {
        const auto &amps = frame.chains[c].amplitudes;
        if (amps.size() != 212) {
            syncOutputFlags(frame);
            return;
        }
        std::copy(amps.begin(), amps.end(), pkt.amp[c].begin());
    }

    latest_t_s_ = t_sec;
    if (!has_next_start_) {
        next_start_s_ = t_sec;
        has_next_start_ = true;
    }

    packets_.push_back(pkt);
    while (packets_.size() > 600 || (!packets_.empty() && (t_sec - packets_.front().t_sec > 4.0))) {
        packets_.pop_front();
    }
    motion_window_samples_ = packets_.size();

    if (!tones_calibrated_) {
        cal_packets_.push_back(pkt);
        if (cal_packets_.size() >= kCalTargetPackets) {
            calibrateTop42Tones();
        }
        if (!tones_calibrated_) {
            syncOutputFlags(frame);
            return;
        }
    }

    // Thực thi cửa sổ trượt Doppler 1,6 s / 0,25 s
    while (stepDopplerWindow()) {
    }

    syncOutputFlags(frame);
}

std::string MotionDetector::getDopplerSnapshotJson(bool compact) const {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2);

    const double end_t = trace_cols_.empty() ? 0.0 : trace_cols_.back().t;
    const double cutoff = end_t - 10.0 - 0.15;

    std::vector<const DopplerCol *> slice;
    slice.reserve(trace_cols_.size());
    for (const auto &col : trace_cols_) {
        if (col.t >= cutoff)
            slice.push_back(&col);
    }

    oss << "{\"span_s\":10.0,\"end_t\":" << end_t
        << ",\"ready\":" << (doppler_ready_ ? "true" : "false")
        << ",\"quiet_floor_db\":" << quiet_floor_db_
        << ",\"freqs_hz\":[";
    for (size_t i = 0; i < kNumDopplerBins; ++i) {
        if (i) oss << ',';
        oss << doppler_freqs_[i];
    }
    oss << "],\"doppler_t\":[";
    for (size_t j = 0; j < slice.size(); ++j) {
        if (j) oss << ',';
        oss << slice[j]->t;
    }
    oss << "],\"doppler_db\":[";
    oss << std::setprecision(compact ? 1 : 2);
    for (size_t j = 0; j < slice.size(); ++j) {
        if (j) oss << ',';
        oss << '[';
        for (size_t i = 0; i < kNumDopplerBins; ++i) {
            if (i) oss << ',';
            oss << safeVal(slice[j]->db[i]);
        }
        oss << ']';
    }
    oss << std::setprecision(2) << "],\"doppler_f90\":[";
    for (size_t j = 0; j < slice.size(); ++j) {
        if (j) oss << ',';
        oss << '[' << slice[j]->t << ',' << safeVal(slice[j]->f90_hz) << ']';
    }
    oss << "],\"energy_db\":[";
    for (size_t j = 0; j < slice.size(); ++j) {
        if (j) oss << ',';
        oss << '[' << slice[j]->t << ',' << safeVal(slice[j]->energy_db) << ']';
    }
    if (!compact) {
        oss << "],\"rms_db\":[";
        for (size_t j = 0; j < slice.size(); ++j) {
            if (j) oss << ',';
            oss << std::setprecision(3) << '[' << slice[j]->t << ',' << safeVal(slice[j]->rms_db) << ']';
        }
        oss << "],\"velocity_mps\":[";
        for (size_t j = 0; j < slice.size(); ++j) {
            if (j) oss << ',';
            oss << std::setprecision(3) << '[' << slice[j]->t << ',' << safeVal(slice[j]->velocity_mps) << ']';
        }
        oss << "],\"accel_mps2\":[";
        for (size_t j = 0; j < slice.size(); ++j) {
            if (j) oss << ',';
            oss << std::setprecision(2) << '[' << slice[j]->t << ',' << safeVal(slice[j]->accel_mps2) << ']';
        }
    }

    float pk_f90 = 0.0f, pk_e = 0.0f, pk_v = 0.0f, pk_a = 0.0f, pk_rms = 0.0f;
    for (const DopplerCol *c : slice) {
        if (c->t >= end_t - 10.0) {
            pk_f90 = std::max(pk_f90, c->f90_hz);
            pk_e = std::max(pk_e, c->energy_db);
            pk_v = std::max(pk_v, c->velocity_mps);
            pk_a = std::max(pk_a, std::abs(c->accel_mps2));
            pk_rms = std::max(pk_rms, c->rms_db);
        }
    }

    oss << std::setprecision(2)
        << "],\"metrics\":{\"t\":" << end_t
        << ",\"doppler_f90_hz\":" << safeVal(last_f90_hz_)
        << ",\"doppler_f90_peak_hz\":" << safeVal(pk_f90)
        << ",\"energy_db\":" << safeVal(last_energy_db_)
        << ",\"energy_peak_db\":" << safeVal(pk_e)
        << ",\"velocity_mps\":" << std::setprecision(3) << safeVal(last_velocity_mps_)
        << ",\"velocity_peak_mps\":" << safeVal(pk_v)
        << ",\"accel_mps2\":" << std::setprecision(2) << safeVal(last_accel_mps2_)
        << ",\"accel_peak_mps2\":" << safeVal(pk_a)
        << ",\"rms_db\":" << std::setprecision(3) << safeVal(last_rms_db_)
        << ",\"rms_peak_db\":" << safeVal(pk_rms)
        << "}}";
    return oss.str();
}
