#include "motion.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <numeric>
#include <sstream>

namespace {
constexpr double kFs100 = 100.0;
constexpr double kFs250 = 250.0;
constexpr double kHalfLambda = 0.5 * (3.0e8 / 5.22e9); // 0.0287356 m ở 5.22 GHz
constexpr size_t kHopSamples100 = 8;                  // 0.08 s @ 100 Hz
constexpr size_t kHopSamples250 = 20;                 // 0.08 s @ 250 Hz
constexpr size_t kWinSamples100 = 160;                // 1.6 s @ 100 Hz
constexpr size_t kWinSamples250 = 400;                // 1.6 s @ 250 Hz
constexpr double kWinS = 1.6;
constexpr double kStepS = 0.25;
constexpr double kLeftCtx = 0.20;
constexpr double kLookahead = 0.05;
constexpr double kUsableMarginS = 0.12;
constexpr double kMaxGapS = 0.45;
constexpr double kWindowBridgeMaxGapS = 0.95;
constexpr double kSegmentBreakS = 1.0;
constexpr size_t kMinPacketsInWin = 16;
constexpr double kGlitchDropDb = 10.0;
constexpr double kPi = 3.14159265358979323846;

// Hiệu chuẩn & bộ đệm theo thời gian thực để tương thích cả 10 ms (~100 Hz) lẫn 3 ms (~276-333 Hz)
constexpr double kCalTargetDurationS = 1.6;
constexpr double kCalMaxDurationS = 2.6;
constexpr size_t kCalMinPackets = 20;
constexpr size_t kMinColSupportPackets = 3;
constexpr double kColSupportHalfSpanS = 0.40;

thread_local bool g_flush_tail_mode = false;
struct FlushTailScope {
    bool prev;
    explicit FlushTailScope(bool enabled) : prev(g_flush_tail_mode) { g_flush_tail_mode = enabled; }
    ~FlushTailScope() { g_flush_tail_mode = prev; }
};
constexpr double kPacketBufferMaxAgeS = 5.5;
constexpr size_t kPacketBufferMaxCount = 2400;
constexpr double kHighRateThresholdHz = 180.0; // >= 180 Hz (chu kỳ 3-5 ms) -> dùng lưới 250 Hz + 256-pt FFT
constexpr double kAntiAliasRateHz = 110.0;     // > 110 Hz -> lọc LPF 40 Hz trước khi xuống lưới 100 Hz

// Ngưỡng chuyển nhánh Vĩ mô trên thang năng lượng Doppler 42 sóng (0..35 dB)
constexpr float kEnterMacroEnergyDb = 6.5f;
constexpr float kEnterMacroSoftDb = 5.5f;
constexpr float kEnterMacroSoftF90 = 2.0f;
constexpr float kExitMacroEnergyDb = 3.2f;
constexpr size_t kMacroEnterCols = 3;
constexpr size_t kMacroExitCols = 6;

// Phục hồi Adaptive Quiet Floor khi nền thực tế tăng lên và khóa cứng presence_detected_
constexpr size_t kFloorRecoveryWindowCols = 100;  // 8.0 s @ 0.08 s/cột
constexpr float kFloorRecoveryMinGapDb = 2.0f;    // kích hoạt khi p15 vượt sàn > 2.0 dB
constexpr float kFloorRecoveryStopGapDb = 0.5f;   // dừng khi sàn đã áp sát p25 trong vòng 0.5 dB
constexpr float kFloorRecoveryMaxRelDb = 22.0f;   // cho phép phục hồi cả khi nền bị lệch sâu (>8.5 dB)
constexpr float kFloorRecoveryMaxSpreadDb = 3.5f; // nền ổn định có p90 - p15 <= 3.5 dB
constexpr double kFloorRecoveryAlpha = 0.03;      // tốc độ nâng chậm ~3%/cột
constexpr double kFloorRecoveryMaxStepDb = 0.15;  // tối đa +0.15 dB/cột

const std::array<int, 4> kBlockOrder = {0, 1, 3, 2};

// Thiết kế bộ lọc Butterworth bậc 4 (2 tầng SOS) bằng biến đổi song tuyến
std::vector<std::array<double, 6>> buildButterworthSos4(bool highpass, double fc, double fs) {
    const double wd = 2.0 * fs * std::tan(kPi * fc / fs);
    const double K = 2.0 * fs;
    const std::array<double, 2> angles = {5.0 * kPi / 8.0, 7.0 * kPi / 8.0};
    std::vector<std::array<double, 6>> sos;
    sos.reserve(2);
    for (double ang : angles) {
        const double re = std::cos(ang);
        const double a1_s = -2.0 * wd * re;
        const double a0_s = wd * wd;
        const double den0 = K * K + a1_s * K + a0_s;
        if (highpass) {
            sos.push_back({(K * K) / den0, (-2.0 * K * K) / den0, (K * K) / den0,
                           1.0, (2.0 * a0_s - 2.0 * K * K) / den0, (K * K - a1_s * K + a0_s) / den0});
        } else {
            sos.push_back({a0_s / den0, (2.0 * a0_s) / den0, a0_s / den0,
                           1.0, (2.0 * a0_s - 2.0 * K * K) / den0, (K * K - a1_s * K + a0_s) / den0});
        }
    }
    return sos;
}

std::vector<double> sosfiltfiltVec(const std::vector<std::array<double, 6>> &sos,
                                   const std::vector<double> &x) {
    const size_t n = x.size();
    if (n < 6 || sos.empty())
        return x;

    const size_t pad = std::min(n - 1, static_cast<size_t>(24));
    std::vector<double> work(n + 2 * pad);
    for (size_t i = 0; i < pad; ++i)
        work[i] = 2.0 * x[0] - x[pad - i];
    for (size_t i = 0; i < n; ++i)
        work[pad + i] = x[i];
    for (size_t i = 0; i < pad; ++i)
        work[pad + n + i] = 2.0 * x[n - 1] - x[n - 2 - i];

    auto runSos = [&](std::vector<double> &sig) {
        for (const auto &sec : sos) {
            const double b0 = sec[0], b1 = sec[1], b2 = sec[2];
            const double a1 = sec[4], a2 = sec[5];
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

// Radix-2 Cooley-Tukey FFT tại chỗ (N là lũy thừa của 2: 128 hoặc 256)
void fftInPlace(std::vector<double> &re, std::vector<double> &im) {
    const size_t n = re.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j) {
            std::swap(re[i], re[j]);
            std::swap(im[i], im[j]);
        }
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const double ang = -2.0 * kPi / static_cast<double>(len);
        const double wlen_r = std::cos(ang);
        const double wlen_i = std::sin(ang);
        for (size_t i = 0; i < n; i += len) {
            double wr = 1.0, wi = 0.0;
            const size_t half = len >> 1;
            for (size_t j = 0; j < half; ++j) {
                const size_t u = i + j;
                const size_t v = u + half;
                const double vr = re[v] * wr - im[v] * wi;
                const double vi = re[v] * wi + im[v] * wr;
                re[v] = re[u] - vr;
                im[v] = im[u] - vi;
                re[u] += vr;
                im[u] += vi;
                const double next_wr = wr * wlen_r - wi * wlen_i;
                wi = wr * wlen_i + wi * wlen_r;
                wr = next_wr;
            }
        }
    }
}

bool hasValidCsiSamples(const CSIData &frame) {
    if (frame.chains.empty()) return false;
    const size_t nch = std::min<size_t>(frame.chains.size(), 2);
    for (size_t c = 0; c < nch; ++c) {
        const auto &amps = frame.chains[c].amplitudes;
        if (amps.empty()) return false;
        float max_amp = 0.0f;
        for (size_t i = 0; i < amps.size(); i += 4) {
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

/** Trích xuất vector hình dạng kênh chuẩn hóa cho 20 MHz / 54 tone (1-2 chain x 52 tone sạch). */
bool extractNarrowbandShape(const std::array<std::array<float, 212>, 3> &amp, size_t n_chains,
                            std::array<float, 208> &out) {
    out.fill(0.0f);
    const size_t chs = std::min<size_t>(n_chains, 2);
    if (chs == 0) return false;
    size_t k = 0;
    double sq_sum = 0.0;
    for (size_t c = 0; c < chs; ++c) {
        double mean_c = 0.0;
        std::array<float, 52> tmp{};
        size_t j = 0;
        for (int t = 0; t < 53 && j < 52; ++t) {
            if (t == 26) continue;
            const float v = std::log1pf(std::max(0.0f, amp[c][t]));
            tmp[j++] = v;
            mean_c += v;
        }
        if (j == 0) return false;
        mean_c /= static_cast<double>(j);
        for (size_t i = 0; i < j; ++i) {
            const float d = tmp[i] - static_cast<float>(mean_c);
            out[k++] = d;
            sq_sum += static_cast<double>(d) * static_cast<double>(d);
        }
    }
    if (sq_sum <= 1.0e-8) return false;
    const float inv = static_cast<float>(1.0 / std::sqrt(sq_sum));
    for (size_t i = 0; i < k; ++i) out[i] *= inv;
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

    sos_hp2_100_ = buildButterworthSos4(true, 2.0, kFs100);
    auto lp25_100 = buildButterworthSos4(false, 25.0, kFs100);
    sos_bp_100_ = sos_hp2_100_;
    sos_bp_100_.insert(sos_bp_100_.end(), lp25_100.begin(), lp25_100.end());

    sos_hp2_250_ = buildButterworthSos4(true, 2.0, kFs250);
    auto lp25_250 = buildButterworthSos4(false, 25.0, kFs250);
    sos_bp_250_ = sos_hp2_250_;
    sos_bp_250_.insert(sos_bp_250_.end(), lp25_250.begin(), lp25_250.end());
    sos_lp40_250_ = buildButterworthSos4(false, 40.0, kFs250);

    double sum_100 = 0.0;
    for (size_t i = 0; i < kStftNperseg100; ++i) {
        hann_100_[i] = 0.5 * (1.0 - std::cos(2.0 * kPi * static_cast<double>(i) / static_cast<double>(kStftNperseg100)));
        sum_100 += hann_100_[i];
    }
    spec_scale_sq_100_ = 1.0 / (sum_100 * sum_100);

    double sum_250 = 0.0;
    for (size_t i = 0; i < kStftNperseg250; ++i) {
        hann_250_[i] = 0.5 * (1.0 - std::cos(2.0 * kPi * static_cast<double>(i) / static_cast<double>(kStftNperseg250)));
        sum_250 += hann_250_[i];
    }
    spec_scale_sq_250_ = 1.0 / (sum_250 * sum_250);

    configureFrequencyAxis(kFs100);
    basis_ready_ = true;
}

void MotionDetector::configureFrequencyAxis(double fs_hz) {
    const double target_fs = (fs_hz >= kHighRateThresholdHz) ? kFs250 : kFs100;
    const bool changed = (std::abs(target_fs - active_fs_hz_) > 1.0);

    active_fs_hz_ = target_fs;
    if (target_fs >= 200.0) {
        active_nfft_ = kStftNfft250; // 256 điểm FFT @ 250 Hz -> df = 0.9765625 Hz
        active_bins_ = 55;           // 55 băng ghép cặp [3..112]: 3.42 .. 108.89 Hz (step 1.953 Hz)
        const double df = kFs250 / static_cast<double>(kStftNfft250);
        for (size_t bi = 0; bi < active_bins_; ++bi) {
            doppler_freqs_[bi] = (3.5 + 2.0 * static_cast<double>(bi)) * df;
        }
    } else {
        active_nfft_ = kStftNfft100; // 128 điểm FFT @ 100 Hz -> df = 0.78125 Hz
        active_bins_ = 55;           // 55 bin [3..57]: 2.34 .. 44.53 Hz
        const double df = kFs100 / static_cast<double>(kStftNfft100);
        for (size_t bi = 0; bi < active_bins_; ++bi) {
            doppler_freqs_[bi] = static_cast<double>(3 + bi) * df;
        }
    }

    if (changed) {
        trace_cols_.clear();
        raw_low_hist_.clear();
        floor_calibrated_ = false;
        floor_adapt_cols_ = 0;
        floor_recovery_active_ = false;
        macro_enter_cols_ = 0;
        macro_quiet_cols_ = 0;
        ++doppler_version_;
    }
}

void MotionDetector::setSharedOrigin(uint64_t tsf_origin_us, uint64_t host_origin_ns) {
    if (has_shared_origin_) return;
    has_shared_origin_ = true;
    shared_tsf_origin_us_ = tsf_origin_us;
    shared_host_origin_ns_ = host_origin_ns;
}

void MotionDetector::reset() {
    input_chains_ = 0;
    input_tones_ = 0;
    narrowband_ = false;
    sticky_20mhz_block_ = -1;
    half_lambda_ = 0.5 * (3.0e8 / 5.22e9);
    max_frequency_hz_ = 45.0;
    active_tones_ = kFlatToneCount;
    last_valid_agc_.fill(0);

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
    last_shared_t_s_ = -1.0e18;

    packets_.clear();
    cal_packets_.clear();
    shared_100hz_.clear();
    tones_calibrated_ = false;
    floor_calibrated_ = false;
    quiet_floor_db_ = -38.0;
    flat_pos_in_b23_.fill(0);
    last_raw_rate_hz_ = 0.0;
    configureFrequencyAxis(kFs100);

    trace_cols_.clear();
    raw_low_hist_.clear();
    ++doppler_version_;
    macro_enter_cols_ = 0;
    macro_quiet_cols_ = 0;
    floor_adapt_cols_ = 0;
    floor_recovery_active_ = false;

    motion_calibrated_ = false;
    calibration_sample_stable_ = false;
    presence_detected_ = false;
    doppler_ready_ = false;
    motion_window_samples_ = 0;
    last_motion_score_ = 0.0f;
    last_doppler_score_ = 0.0f;
    last_energy_db_ = 0.0f;
    last_f90_hz_ = 0.0f;
    last_f90_raw_hz_ = 0.0f;
    last_gate_ = 0.0f;
    last_velocity_mps_ = 0.0f;
    last_accel_mps2_ = 0.0f;
    last_rms_db_ = 0.0f;
    last_win_packets_ = 0;
    last_win_max_gap_ms_ = 0.0;
    rejected_windows_ = 0;
    gap_skipped_cols_ = 0;
    motion_threshold_high_ = kEnterMacroEnergyDb / 25.0f;
    motion_threshold_low_ = kExitMacroEnergyDb / 25.0f;

    fb_prev_chains_.clear();
    fb_decorr_win_.clear();
    fb_cal_win_.clear();
    fb_has_agc_ = false;
    fb_high_streak_ = 0;
    fb_low_streak_ = 0;
}

size_t MotionDetector::getShared100HzWindow(double span_s, std::vector<SharedFrontendFrame> &out) const {
    out.clear();
    if (shared_100hz_.empty())
        return 0;
    const double cutoff = shared_100hz_.back().t_sec - span_s - 1.0e-6;
    for (const auto &f : shared_100hz_) {
        if (f.t_sec >= cutoff)
            out.push_back(f);
    }
    return out.size();
}

bool MotionDetector::isMotionGateOpen(float gate_db, double span_s) const {
    if (trace_cols_.empty())
        return false;
    const double cutoff = trace_cols_.back().t - span_s;
    float peak = 0.0f;
    for (auto it = trace_cols_.rbegin(); it != trace_cols_.rend(); ++it) {
        if (it->t < cutoff)
            break;
        if (it->energy_db > peak)
            peak = it->energy_db;
        if (peak >= gate_db)
            return true;
    }
    return false;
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
    double cal_dur = 0.0;
    if (cal_packets_.size() >= 2)
        cal_dur = cal_packets_.back().t_sec - cal_packets_.front().t_sec;
    frame.motion_calibration_frames =
        motion_calibrated_
            ? 40
            : std::min<size_t>(40, static_cast<size_t>((cal_dur / kCalTargetDurationS) * 40.0));
    frame.motion_calibration_stable = motion_calibrated_ || calibration_sample_stable_;
    frame.motion_threshold_high = motion_threshold_high_;
    frame.motion_threshold_low = motion_threshold_low_;
    frame.presence_detected = presence_detected_;
}

void MotionDetector::calibrateTop42Tones() {
    const size_t n = cal_packets_.size();
    if (n < kCalMinPackets)
        return;
    const double dur_s = cal_packets_.back().t_sec - cal_packets_.front().t_sec;
    if (dur_s < kCalTargetDurationS)
        return;

    struct Cand {
        int chain = 0;
        int tone = 0;
        int block = 2;
        double std_db = 0.0;
    };
    std::vector<Cand> cands;
    cands.reserve(312);

    // Đánh giá độ phẳng từng subcarrier hợp lệ trên các ăng-ten có tín hiệu (hỗ trợ 1-3 chain, 20/80 MHz)
    const size_t scan_chains = std::min<size_t>(input_chains_, 3);
    const int block_width = narrowband_ ? static_cast<int>(input_tones_) : 53;
    const int tone_start = narrowband_ ? 0 : 106;
    std::array<std::vector<Cand>, 3> by_chain;

    for (size_t ch = 0; ch < scan_chains; ++ch) {
        const int c = static_cast<int>(ch);
        for (int t = tone_start; t < static_cast<int>(input_tones_); ++t) {
            if (!usableTone(t))
                continue;
            size_t live_cnt = 0;
            for (size_t i = 0; i < n; ++i) {
                if (cal_packets_[i].amp[c][t] > 1.0f) ++live_cnt;
            }
            if (narrowband_ && live_cnt * 10 < n * 9)
                continue;
            if (!narrowband_ && live_cnt * 2 < n)
                continue;

            const int blk = t / block_width;
            std::vector<double> vals(n);
            for (size_t i = 0; i < n; ++i) {
                double s = 0.0;
                int cnt = 0;
                for (int k = blk * block_width; k < (blk + 1) * block_width; ++k) {
                    if (usableTone(k)) {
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
            Cand cd{c, t, blk, std::sqrt(var / static_cast<double>(n))};
            by_chain[ch].push_back(cd);
            cands.push_back(cd);
        }
        std::sort(by_chain[ch].begin(), by_chain[ch].end(),
                  [](const Cand &a, const Cand &b) { return a.std_db < b.std_db; });
    }

    if (cands.size() < 8)
        return;

    std::sort(cands.begin(), cands.end(),
              [](const Cand &a, const Cand &b) { return a.std_db < b.std_db; });

    // Kiểm tra chain 2 có đủ ổn định để tham gia chọn tone cân bằng hay quá nhiễu
    std::array<bool, 3> chain_eligible{false, false, false};
    double best_c01_med = 1.0e9;
    for (size_t ch = 0; ch < std::min<size_t>(scan_chains, 2); ++ch) {
        if (!by_chain[ch].empty()) {
            chain_eligible[ch] = true;
            best_c01_med = std::min(best_c01_med, by_chain[ch][by_chain[ch].size() / 2].std_db);
        }
    }
    if (scan_chains >= 3 && by_chain[2].size() >= 8) {
        const double c2_med = by_chain[2][by_chain[2].size() / 2].std_db;
        if (best_c01_med > 1.0e8 || c2_med <= std::max(1.0, 2.5 * best_c01_med)) {
            chain_eligible[2] = true;
        }
    }

    const size_t target_tones = std::min(kFlatToneCount, cands.size());
    size_t eligible_count = 0;
    for (size_t ch = 0; ch < scan_chains; ++ch) {
        if (chain_eligible[ch] && !by_chain[ch].empty()) ++eligible_count;
    }
    const size_t per_chain_quota =
        (eligible_count > 0) ? ((target_tones + eligible_count - 1) / eligible_count) : target_tones;

    std::vector<Cand> picked;
    picked.reserve(target_tones);
    std::array<size_t, 3> taken{0, 0, 0};
    for (size_t ch = 0; ch < scan_chains; ++ch) {
        if (!chain_eligible[ch]) continue;
        const size_t take_n = std::min({per_chain_quota, by_chain[ch].size(), target_tones - picked.size()});
        for (size_t i = 0; i < take_n; ++i) {
            picked.push_back(by_chain[ch][i]);
        }
        taken[ch] = take_n;
    }
    if (picked.size() < target_tones) {
        for (size_t round = 0; picked.size() < target_tones; ++round) {
            bool added = false;
            for (size_t ch = 0; ch < scan_chains && picked.size() < target_tones; ++ch) {
                if (!chain_eligible[ch]) continue;
                if (taken[ch] < by_chain[ch].size()) {
                    picked.push_back(by_chain[ch][taken[ch]++]);
                    added = true;
                }
            }
            if (!added) break;
        }
    }
    if (picked.empty()) {
        for (size_t i = 0; i < target_tones; ++i) picked.push_back(cands[i]);
    }
    std::sort(picked.begin(), picked.end(),
              [](const Cand &a, const Cand &b) { return a.std_db < b.std_db; });

    // Nếu môi trường đang yên tĩnh (med_std <= 0.60 dB) hoặc đã đợi quá kCalMaxDurationS -> chốt sóng
    const double check_std = picked[picked.size() / 2].std_db;
    if (check_std <= 0.60 || dur_s >= kCalMaxDurationS || n >= 800) {
        std::vector<int> tones_no_dc;
        if (!narrowband_) {
            tones_no_dc.reserve(208);
            for (int b : kBlockOrder) {
                for (int t = b * 53; t < (b + 1) * 53; ++t) {
                    if (t % 53 != 26)
                        tones_no_dc.push_back(t);
                }
            }
        }

        active_tones_ = picked.size();
        for (size_t f = 0; f < active_tones_; ++f) {
            const Cand &cd = picked[f];
            flat_42_[f].chain = cd.chain;
            flat_42_[f].tone = cd.tone;
            flat_42_[f].block = cd.block;

            int found = 0;
            if (!narrowband_) {
                int b23_idx = 0;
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
            }
            flat_42_[f].b23_idx = found;
            flat_pos_in_b23_[f] = found;
        }
        tones_calibrated_ = true;
        calibration_sample_stable_ = (check_std <= 0.60);
        // Không gán cứng -38 dB khi khởi động chưa yên; để bước STFT đầu tiên tự đo phân vị thấp thực tế.
    }
}

bool MotionDetector::stepDopplerWindow() {
    if (!has_next_start_)
        return false;

    const bool flush_tail = g_flush_tail_mode;

    // Chỉ dịch next_start_s_ khi thực sự trôi ra khỏi bộ đệm cũ hoặc tụt quá 3.5 s,
    // tránh pre-skip mù cắt hụt các cửa sổ hợp lệ ngay trước khoảng trống.
    if (!packets_.empty()) {
        const double min_valid_start = packets_.front().t_sec - kLeftCtx;
        const double max_backlog_start = latest_t_s_ - 3.5;
        const double floor_start = std::max(min_valid_start, max_backlog_start);
        if (next_start_s_ < floor_start - 1.0e-9) {
            const double skips = std::ceil((floor_start - next_start_s_) / kStepS);
            if (skips > 0.0)
                next_start_s_ += skips * kStepS;
        }
    }

    const double start = next_start_s_;
    const double end = start + kWinS;
    if (!flush_tail && latest_t_s_ < end + kLookahead)
        return false;
    if (flush_tail && start >= latest_t_s_ - 1.0e-6)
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

    last_win_packets_ = t_in.size();
    double inner_gap = 0.0;
    for (size_t i = 1; i < t_in.size(); ++i)
        inner_gap = std::max(inner_gap, t_in[i] - t_in[i - 1]);
    const double edge_gap = t_in.empty() ? kWinS : std::max(t_in.front() - start, end - t_in.back());
    const double max_gap = std::max(inner_gap, edge_gap);
    last_win_max_gap_ms_ = (flush_tail ? inner_gap : max_gap) * 1000.0;

    if (t_in.size() < kMinPacketsInWin) {
        ++rejected_windows_;
        return false;
    }

    if ((flush_tail ? inner_gap : max_gap) > kWindowBridgeMaxGapS + 1.0e-9) {
        ++rejected_windows_;
        return false;
    }

    const double raw_rate_hz = static_cast<double>(t_in.size()) / kWinS;
    last_raw_rate_hz_ = raw_rate_hz;
    const bool high_rate = (raw_rate_hz >= kHighRateThresholdHz);
    const bool need_anti_alias_40 = (raw_rate_hz > kAntiAliasRateHz);
    if ((high_rate && active_fs_hz_ < 200.0) || (!high_rate && active_fs_hz_ >= 200.0)) {
        configureFrequencyAxis(high_rate ? kFs250 : kFs100);
    }

    const double inst_span_s = (t_in.size() >= 2 && t_in.back() > t_in.front()) ? (t_in.back() - t_in.front()) : kWinS;
    const double inst_rate_hz = (t_in.size() >= 2) ? (static_cast<double>(t_in.size() - 1) / std::max(0.25, inst_span_s)) : raw_rate_hz;
    const double axis_cap_hz = high_rate ? 109.5 : 45.0;
    max_frequency_hz_ = std::clamp(0.45 * inst_rate_hz, 4.0, axis_cap_hz);

    const size_t M = sel.size();
    const int block_width = narrowband_ ? static_cast<int>(input_tones_) : 53;
    const int block_count = narrowband_ ? 1 : 4;
    const size_t n_use_chains = std::min<size_t>(input_chains_, 3);

    // Bước 4.2: group_validity (n_use_chains x block_count, median trượt k = 9, drop = -10 dB)
    std::vector<double> levels(M * 12, 0.0);
    for (size_t mi = 0; mi < M; ++mi) {
        const Packet42 *p = sel[mi];
        for (size_t c = 0; c < n_use_chains; ++c) {
            for (int b = 0; b < block_count; ++b) {
                std::vector<double> vals;
                vals.reserve(static_cast<size_t>(block_width));
                for (int t = b * block_width; t < (b + 1) * block_width; ++t) {
                    if (usableTone(t)) {
                        vals.push_back(20.0 * std::log10(std::max(static_cast<double>(p->amp[c][t]), 1.0e-12)));
                    }
                }
                if (!vals.empty()) {
                    std::nth_element(vals.begin(), vals.begin() + vals.size() / 2, vals.end());
                    levels[mi * 12 + c * 4 + b] = vals[vals.size() / 2];
                }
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

    // Sandwich Outlier Guard: lọc xung tráo MAC cô lập 1-2 nhịp cho cả 80 MHz (Block 2-3) và 20 MHz (52 tone/chain)
    {
        std::vector<std::array<float, 208>> shapes(M);
        std::vector<uint8_t> shape_ok(M, 0);
        for (size_t mi = 0; mi < M; ++mi) {
            if (!narrowband_) {
                const bool chain01_b23_valid = valid_3x4[mi * 12 + 2] && valid_3x4[mi * 12 + 3] &&
                                               valid_3x4[mi * 12 + 6] && valid_3x4[mi * 12 + 7];
                if (chain01_b23_valid && extractBlock23Shape(sel[mi]->amp, shapes[mi])) {
                    shape_ok[mi] = 1;
                }
            } else {
                const bool chain01_ok = valid_3x4[mi * 12 + 0] &&
                                        (n_use_chains < 2 || valid_3x4[mi * 12 + 4]);
                if (chain01_ok && extractNarrowbandShape(sel[mi]->amp, n_use_chains, shapes[mi])) {
                    shape_ok[mi] = 1;
                }
            }
        }
        applySandwichOutlierGuard(shapes, shape_ok, valid_3x4);
    }

    // Bước 4.3 & 4.4: Chuẩn hóa từng gói từng nhánh (80 MHz: Block 2-3 mean; 20 MHz: 52-tone mean để triệt AGC/gain drift phi tuyến)
    std::vector<double> grp_mu(M * 12, 0.0);
    for (size_t mi = 0; mi < M; ++mi) {
        const Packet42 *p = sel[mi];
        for (size_t c = 0; c < n_use_chains; ++c) {
            for (int b = narrowband_ ? 0 : 2; b < block_count; ++b) {
                if (!valid_3x4[mi * 12 + c * 4 + b])
                    continue;
                double sum = 0.0;
                int cnt = 0;
                for (int t = b * block_width; t < (b + 1) * block_width; ++t) {
                    if (usableTone(t)) {
                        sum += 20.0 * std::log10(std::max(static_cast<double>(p->amp[c][t]), 1.0e-12));
                        ++cnt;
                    }
                }
                grp_mu[mi * 12 + c * 4 + b] = (cnt > 0) ? (sum / static_cast<double>(cnt)) : 0.0;
            }
        }
    }

    // Bước 4.5 - 4.7 trên active_tones_ sóng phẳng: fill_invalid -> Hampel thích ứng -> lưới 250 Hz / 100 Hz
    const size_t n_tones_use = std::max<size_t>(1, std::min(active_tones_, kFlatToneCount));
    const size_t n_grid_doppler = high_rate ? kWinSamples250 : kWinSamples100;
    const double fs_doppler = high_rate ? kFs250 : kFs100;
    std::vector<std::vector<double>> a_doppler(n_tones_use, std::vector<double>(n_grid_doppler, 0.0));
    std::vector<std::vector<double>> a_shared_100(kFlatToneCount, std::vector<double>(kWinSamples100, 0.0));

    for (size_t f = 0; f < n_tones_use; ++f) {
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

        // Hampel thích ứng nhịp thu: ở nhịp thấp (< 75 Hz) thu hẹp về k=5, t=4.0 để không san đỉnh bước đi
        const int h_rad = (raw_rate_hz < 75.0) ? 2 : 3;
        const double h_thresh = (raw_rate_hz < 75.0) ? 4.0 : 3.0;
        std::vector<double> col_hampel = col_filled;
        std::vector<double> hw(static_cast<size_t>(2 * h_rad + 1));
        for (size_t mi = 0; mi < M; ++mi) {
            for (int d = -h_rad; d <= h_rad; ++d) {
                const size_t idx = static_cast<size_t>(std::clamp(static_cast<int>(mi) + d, 0, static_cast<int>(M) - 1));
                hw[static_cast<size_t>(d + h_rad)] = col_filled[idx];
            }
            const double med = medianVal(hw);
            for (double &val : hw)
                val = std::abs(val - med);
            const double mad = medianVal(hw);
            if (std::abs(col_filled[mi] - med) > h_thresh * (1.4826 * mad + 1.0e-9))
                col_hampel[mi] = med;
        }

        if (need_anti_alias_40) {
            // Nội suy lên lưới 250 Hz trước khi lọc chống aliasing 40 Hz
            std::vector<double> grid250(kWinSamples250, 0.0);
            cur = 0;
            for (size_t gi = 0; gi < kWinSamples250; ++gi) {
                const double tg = start + static_cast<double>(gi) / kFs250;
                while (cur + 1 < M && sel[cur + 1]->t_sec < tg)
                    ++cur;
                const double t0 = sel[cur]->t_sec;
                const size_t c1 = std::min(cur + 1, M - 1);
                const double t1 = sel[c1]->t_sec;
                const double w = (c1 > cur && t1 > t0) ? std::clamp((tg - t0) / (t1 - t0), 0.0, 1.0) : 0.0;
                grid250[gi] = (1.0 - w) * col_hampel[cur] + w * col_hampel[c1];
            }
            if (high_rate) {
                a_doppler[f] = grid250;
            }
            // Nhánh chung 100 Hz (cho DeFallNet): lọc thông thấp 40 Hz rồi hạ mẫu 250 Hz -> 100 Hz (tỷ lệ 2.5)
            const std::vector<double> aa_250 = sosfiltfiltVec(sos_lp40_250_, grid250);
            for (size_t gi = 0; gi < kWinSamples100; ++gi) {
                const double pos = static_cast<double>(gi) * 2.5;
                const size_t i0 = std::min(static_cast<size_t>(pos), kWinSamples250 - 1);
                const size_t i1 = std::min(i0 + 1, kWinSamples250 - 1);
                const double w = pos - static_cast<double>(i0);
                a_shared_100[f][gi] = (1.0 - w) * aa_250[i0] + w * aa_250[i1];
            }
            if (!high_rate) {
                a_doppler[f] = a_shared_100[f];
            }
        } else {
            // Tốc độ gói <= 110 Hz (ví dụ 10 ms): nội suy trực tiếp về lưới 100 Hz, không cần lọc 40 Hz
            cur = 0;
            for (size_t gi = 0; gi < kWinSamples100; ++gi) {
                const double tg = start + static_cast<double>(gi) / kFs100;
                while (cur + 1 < M && sel[cur + 1]->t_sec < tg)
                    ++cur;
                const double t0 = sel[cur]->t_sec;
                const size_t c1 = std::min(cur + 1, M - 1);
                const double t1 = sel[c1]->t_sec;
                const double w = (c1 > cur && t1 > t0) ? std::clamp((tg - t0) / (t1 - t0), 0.0, 1.0) : 0.0;
                a_shared_100[f][gi] = (1.0 - w) * col_hampel[cur] + w * col_hampel[c1];
            }
            a_doppler[f] = a_shared_100[f];
        }
    }

    // Đẩy các mẫu mới sạch ở lưới 100 Hz vào hàng đợi dùng chung cho DeFallNet
    auto isTimeSupported = [&](double tq, size_t min_near_pkts) -> bool {
        if (flush_tail && tq > latest_t_s_ + 1.0e-6)
            return false;
        double min_dt = 1.0e9;
        size_t near_cnt = 0;
        for (const auto *sp : sel) {
            const double adt = std::abs(sp->t_sec - tq);
            if (adt < min_dt)
                min_dt = adt;
            if (adt <= kColSupportHalfSpanS + 1.0e-9)
                ++near_cnt;
        }
        return (min_dt <= 0.5 * kMaxGapS + 1.0e-9) && (near_cnt >= min_near_pkts);
    };

    const double usable_end = end - kUsableMarginS;
    const double col_end = flush_tail ? std::min(usable_end, latest_t_s_) : usable_end;
    for (size_t gi = 0; gi < kWinSamples100; ++gi) {
        const double tg = start + static_cast<double>(gi) / kFs100;
        if (tg > last_shared_t_s_ + 1.0e-6 && tg <= col_end + 1.0e-6 && isTimeSupported(tg, 1)) {
            last_shared_t_s_ = tg;
            SharedFrontendFrame sf;
            sf.t_sec = tg;
            for (size_t f = 0; f < n_tones_use; ++f)
                sf.a42[f] = static_cast<float>(a_shared_100[f][gi]);
            shared_100hz_.push_back(std::move(sf));
            while (shared_100hz_.size() > kShared100HzCapacity)
                shared_100hz_.pop_front();
        }
    }

    // Bước 5.1 & 5.2: Butterworth HP 2 Hz + BP 2-25 Hz + STFT Radix-2 FFT (256-pt @ 250 Hz hoặc 128-pt @ 100 Hz)
    const size_t hop_samples = high_rate ? kHopSamples250 : kHopSamples100;
    const size_t nperseg = high_rate ? kStftNperseg250 : kStftNperseg100;
    const size_t nfft = active_nfft_;
    const size_t n_frames = (n_grid_doppler / hop_samples) + 1; // 21 khung @ 0.08 s
    const size_t k_min = 3;
    const size_t k_max = high_rate ? 112 : 57; // 2.93..109.4 Hz @ 250 Hz, 2.34..44.5 Hz @ 100 Hz
    const size_t n_fine_bins = k_max - k_min + 1;
    const double df_fine = fs_doppler / static_cast<double>(nfft);
    const double scale_sq = high_rate ? spec_scale_sq_250_ : spec_scale_sq_100_;

    std::vector<uint8_t> eval_frame(n_frames, 0);
    for (size_t ti = 0; ti < n_frames; ++ti) {
        const double tj = start + static_cast<double>(ti * hop_samples) / fs_doppler;
        if (!isTimeSupported(tj, kMinColSupportPackets))
            continue;
        if (!floor_calibrated_ || (tj > last_col_t_s_ + 1.0e-6 && tj <= col_end + 1.0e-6))
            eval_frame[ti] = 1;
    }

    std::vector<double> pb_fine(n_fine_bins * n_frames, 0.0);
    std::vector<double> rms_bp_sq(n_grid_doppler, 0.0);
    std::vector<double> fft_re(nfft, 0.0);
    std::vector<double> fft_im(nfft, 0.0);

    const auto &sos_hp = high_rate ? sos_hp2_250_ : sos_hp2_100_;
    const auto &sos_bp = high_rate ? sos_bp_250_ : sos_bp_100_;

    std::vector<double> tone_pb(n_tones_use * n_fine_bins * n_frames, 0.0);
    for (size_t f = 0; f < n_tones_use; ++f) {
        const std::vector<double> hp = sosfiltfiltVec(sos_hp, a_doppler[f]);
        const std::vector<double> bp = sosfiltfiltVec(sos_bp, a_doppler[f]);
        for (size_t gi = 0; gi < n_grid_doppler; ++gi)
            rms_bp_sq[gi] += bp[gi] * bp[gi];

        for (size_t ti = 0; ti < n_frames; ++ti) {
            if (!eval_frame[ti])
                continue;
            const int center = static_cast<int>(ti * hop_samples);
            const int seg_start = center - static_cast<int>(nperseg / 2);
            std::fill(fft_re.begin(), fft_re.end(), 0.0);
            std::fill(fft_im.begin(), fft_im.end(), 0.0);
            for (size_t m = 0; m < nperseg; ++m) {
                const int src = seg_start + static_cast<int>(m);
                const double xv = (src >= 0 && src < static_cast<int>(n_grid_doppler)) ? hp[src] : 0.0;
                const double win = high_rate ? hann_250_[m] : hann_100_[m];
                fft_re[m] = xv * win;
            }
            fftInPlace(fft_re, fft_im);
            for (size_t ki = 0; ki < n_fine_bins; ++ki) {
                const size_t k = k_min + ki;
                const double fk = static_cast<double>(k) * df_fine;
                if (fk > max_frequency_hz_ + 1.0e-6) continue;
                tone_pb[(f * n_fine_bins + ki) * n_frames + ti] =
                    (fft_re[k] * fft_re[k] + fft_im[k] * fft_im[k]) * scale_sq;
            }
        }
    }
    // Trimmed mean across tones (drop top 20% noisy/faded tones so a few bad tones cannot dominate).
    const size_t keep_tones = (n_tones_use >= 5) ? std::max<size_t>(1, (n_tones_use * 4) / 5) : n_tones_use;
    std::vector<double> tone_vals(n_tones_use, 0.0);
    for (size_t ki = 0; ki < n_fine_bins; ++ki) {
        for (size_t ti = 0; ti < n_frames; ++ti) {
            if (!eval_frame[ti]) continue;
            for (size_t f = 0; f < n_tones_use; ++f)
                tone_vals[f] = tone_pb[(f * n_fine_bins + ki) * n_frames + ti];
            std::nth_element(tone_vals.begin(), tone_vals.begin() + keep_tones - 1, tone_vals.end());
            double sum_keep = 0.0;
            for (size_t f = 0; f < keep_tones; ++f)
                sum_keep += tone_vals[f];
            pb_fine[ki * n_frames + ti] = sum_keep / static_cast<double>(keep_tones);
        }
    }

    // Chỉ chia trung bình cho đúng các bin hợp lệ <= min(45.5, max_frequency_hz_) để tránh tụt năng lượng giả khi cadence < 90 Hz
    size_t low_band_count = 0;
    size_t full_active_count = 0;
    const double low_cap_hz = std::min(45.5, max_frequency_hz_ + 1.0e-6);
    for (size_t ki = 0; ki < n_fine_bins; ++ki) {
        const double fk = static_cast<double>(k_min + ki) * df_fine;
        if (fk <= max_frequency_hz_ + 1.0e-6) ++full_active_count;
        if (fk <= low_cap_hz) ++low_band_count;
    }
    low_band_count = std::max<size_t>(1, low_band_count);
    full_active_count = std::max<size_t>(1, full_active_count);

    // Tự hiệu chuẩn sàn nhiễu tĩnh trên cửa sổ STFT sạch đầu tiên (chỉ dùng cột hợp lệ)
    if (!floor_calibrated_) {
        std::vector<double> raw_dbs;
        raw_dbs.reserve(n_frames);
        for (size_t ti = 0; ti < n_frames; ++ti) {
            if (!eval_frame[ti])
                continue;
            double low_p = 0.0;
            size_t cnt_l = 0;
            for (size_t ki = 0; ki < n_fine_bins; ++ki) {
                if (static_cast<double>(k_min + ki) * df_fine <= low_cap_hz) {
                    low_p += pb_fine[ki * n_frames + ti];
                    ++cnt_l;
                }
            }
            raw_dbs.push_back(10.0 * std::log10(low_p / static_cast<double>(std::max<size_t>(1, cnt_l)) + 1.0e-12));
        }
        if (raw_dbs.size() >= 5) {
            std::sort(raw_dbs.begin(), raw_dbs.end());
            const size_t idx = calibration_sample_stable_
                ? (raw_dbs.size() / 2)
                : ((raw_dbs.size() - 1) * 20 / 100);
            quiet_floor_db_ = std::clamp(raw_dbs[idx], -45.0, -24.0);
            floor_calibrated_ = true;
            motion_calibrated_ = true;
        }
    }

    // Bước 5.3 & 5.4: spec_db, energy_db, gate, f90, v(t), rms_db
    std::vector<double> v_raw(n_frames, 0.0);
    std::vector<double> f90_raw_vec(n_frames, 0.0);
    std::vector<double> f90_gated(n_frames, 0.0);
    std::vector<double> gate_vec(n_frames, 0.0);
    std::vector<double> e_db(n_frames, 0.0);
    std::vector<double> raw_low_db(n_frames, -38.0);
    std::vector<std::array<float, kMaxDopplerBins>> spec_cols(n_frames);

    for (size_t ti = 0; ti < n_frames; ++ti) {
        if (!eval_frame[ti])
            continue;
        double tot_p = 0.0;
        double low_p = 0.0;
        for (size_t ki = 0; ki < n_fine_bins; ++ki) {
            const double fk = static_cast<double>(k_min + ki) * df_fine;
            if (fk > max_frequency_hz_ + 1.0e-6) continue;
            const double pv = pb_fine[ki * n_frames + ti];
            tot_p += pv;
            if (fk <= low_cap_hz)
                low_p += pv;
        }
        if (high_rate) {
            for (size_t bi = 0; bi < active_bins_; ++bi) {
                if (doppler_freqs_[bi] > max_frequency_hz_ + 1.0e-6) {
                    spec_cols[ti][bi] = 0.0f;
                    continue;
                }
                const size_t ki0 = 2 * bi;
                const size_t ki1 = std::min(ki0 + 1, n_fine_bins - 1);
                const double pv = 0.5 * (pb_fine[ki0 * n_frames + ti] + pb_fine[ki1 * n_frames + ti]);
                const double cell_db = std::clamp(10.0 * std::log10(pv + 1.0e-12) - quiet_floor_db_, 0.0, 35.0);
                spec_cols[ti][bi] = static_cast<float>(cell_db);
            }
        } else {
            for (size_t bi = 0; bi < active_bins_; ++bi) {
                if (doppler_freqs_[bi] > max_frequency_hz_ + 1.0e-6) {
                    spec_cols[ti][bi] = 0.0f;
                    continue;
                }
                const double pv = pb_fine[bi * n_frames + ti];
                const double cell_db = std::clamp(10.0 * std::log10(pv + 1.0e-12) - quiet_floor_db_, 0.0, 35.0);
                spec_cols[ti][bi] = static_cast<float>(cell_db);
            }
        }

        const double mean_low = low_p / static_cast<double>(low_band_count);
        const double mean_full = tot_p / static_cast<double>(full_active_count);
        raw_low_db[ti] = 10.0 * std::log10(mean_low + 1.0e-12);
        const double raw_eff = std::max(mean_low, mean_full);
        e_db[ti] = std::clamp(10.0 * std::log10(raw_eff + 1.0e-12) - quiet_floor_db_, 0.0, 35.0);

        const double e_lin = std::max(0.0, e_db[ti] - 2.0);
        const double gate = (e_lin * e_lin) / (e_lin * e_lin + 16.0);
        const double safe_tot = std::max(tot_p, 1.0e-12);
        double csum = 0.0;
        double f90_raw = max_frequency_hz_;
        bool found90 = false;
        double f_cent = 0.0;
        for (size_t ki = 0; ki < n_fine_bins; ++ki) {
            const double fk = static_cast<double>(k_min + ki) * df_fine;
            if (fk > max_frequency_hz_ + 1.0e-6) continue;
            const double pv = pb_fine[ki * n_frames + ti];
            csum += pv;
            if (!found90 && csum >= 0.90 * safe_tot) {
                f90_raw = fk;
                found90 = true;
            }
            f_cent += fk * pv;
        }
        f_cent /= safe_tot;
        f90_raw_vec[ti] = f90_raw;
        gate_vec[ti] = gate;
        f90_gated[ti] = f90_raw * gate;
        v_raw[ti] = std::clamp(half_lambda_ * (0.65 * f_cent + 0.35 * f90_raw) * gate, 0.0, 4.5);
    }

    // Savitzky-Golay (5, 2) làm mượt vận tốc
    std::vector<double> v_smooth = v_raw;
    for (size_t ti = 2; ti + 2 < n_frames; ++ti) {
        if (eval_frame[ti - 2] && eval_frame[ti - 1] && eval_frame[ti] && eval_frame[ti + 1] && eval_frame[ti + 2]) {
            v_smooth[ti] = std::clamp((-3.0 * v_raw[ti - 2] + 12.0 * v_raw[ti - 1] + 17.0 * v_raw[ti] +
                                       12.0 * v_raw[ti + 1] - 3.0 * v_raw[ti + 2]) / 35.0,
                                      0.0, 4.5);
        }
    }

    // Bước 6: Cắt bỏ 0.12 s mép zero-pad và nối cột mới sạch vào trace_cols_
    bool pushed = false;
    if (floor_calibrated_) {
        for (size_t ti = 0; ti < n_frames; ++ti) {
            const double tj = start + static_cast<double>(ti * hop_samples) / fs_doppler;
            if (tj <= last_col_t_s_ + 1.0e-6 || tj > col_end + 1.0e-6)
                continue;
            if (!eval_frame[ti]) {
                ++gap_skipped_cols_;
                continue;
            }
            last_col_t_s_ = tj;
            DopplerCol col;
            col.t = tj;
            col.db = spec_cols[ti];
            col.f90_hz = static_cast<float>(f90_gated[ti]);
            col.f90_raw_hz = static_cast<float>(f90_raw_vec[ti]);
            col.gate = static_cast<float>(gate_vec[ti]);
            col.energy_db = static_cast<float>(e_db[ti]);
            col.velocity_mps = static_cast<float>(v_smooth[ti]);
            const size_t gi = std::min(ti * hop_samples, n_grid_doppler - 1);
            col.rms_db = static_cast<float>(std::sqrt(rms_bp_sq[gi] / static_cast<double>(n_tones_use)));
            trace_cols_.push_back(std::move(col));
            while (trace_cols_.size() > kTraceCapacity)
                trace_cols_.pop_front();
            pushed = true;

            const auto &bk_cur = trace_cols_.back();
            // Cập nhật trạng thái chuyển nhánh Vĩ mô trên từng cột sạch 0.08 s
            const bool is_active =
                (bk_cur.energy_db >= kEnterMacroEnergyDb) ||
                (bk_cur.energy_db >= kEnterMacroSoftDb && bk_cur.f90_hz >= kEnterMacroSoftF90);
            if (is_active) {
                macro_quiet_cols_ = 0;
                floor_adapt_cols_ = 0;
                if (++macro_enter_cols_ >= kMacroEnterCols) {
                    presence_detected_ = true;
                    macro_enter_cols_ = kMacroEnterCols;
                }
            } else if (bk_cur.energy_db <= kExitMacroEnergyDb) {
                macro_enter_cols_ = 0;
                if (++macro_quiet_cols_ >= kMacroExitCols) {
                    presence_detected_ = false;
                    macro_quiet_cols_ = kMacroExitCols;
                }
            } else {
                macro_enter_cols_ = 0;
            }

            raw_low_hist_.push_back(raw_low_db[ti]);
            while (raw_low_hist_.size() > kFloorRecoveryWindowCols)
                raw_low_hist_.pop_front();

            // Adaptive Quiet Floor (Leaky Baseline):
            // 1) Nhánh yên tĩnh chuẩn: bám nền 2 chiều khi phòng tĩnh kéo dài >= 2.0 s
            if (!presence_detected_ && bk_cur.energy_db <= 2.2f) {
                floor_recovery_active_ = false;
                if (++floor_adapt_cols_ >= 25) {
                    quiet_floor_db_ = std::clamp(0.985 * quiet_floor_db_ + 0.015 * raw_low_db[ti], -45.0, -24.0);
                }
            } else {
                floor_adapt_cols_ = 0;
                // 2) Nhánh gỡ kẹt: nếu sàn bị ghim quá thấp khiến nền phẳng 2.2..8.5 dB giữ cứng presence_detected_
                if (raw_low_hist_.size() >= kFloorRecoveryWindowCols &&
                    bk_cur.energy_db <= kFloorRecoveryMaxRelDb &&
                    (raw_low_db[ti] - quiet_floor_db_) <= kFloorRecoveryMaxRelDb) {
                    std::vector<double> sorted_raw(raw_low_hist_.begin(), raw_low_hist_.end());
                    std::sort(sorted_raw.begin(), sorted_raw.end());
                    const size_t n_hist = sorted_raw.size();
                    const double p15 = sorted_raw[(n_hist - 1) * 15 / 100];
                    const double p25 = sorted_raw[(n_hist - 1) * 25 / 100];
                    const double p90 = sorted_raw[(n_hist - 1) * 90 / 100];
                    const double spread = p90 - p15;
                    const bool is_stationary_raised =
                        ((p90 - quiet_floor_db_) <= kFloorRecoveryMaxRelDb) &&
                        (spread <= kFloorRecoveryMaxSpreadDb);
                    if (is_stationary_raised &&
                        (floor_recovery_active_ || (p15 - quiet_floor_db_) > kFloorRecoveryMinGapDb)) {
                        floor_recovery_active_ = true;
                        const double target_floor = std::clamp(p25, -45.0, -24.0);
                        const double gap = target_floor - quiet_floor_db_;
                        if (gap > kFloorRecoveryStopGapDb) {
                            const double step = std::min(kFloorRecoveryMaxStepDb, kFloorRecoveryAlpha * gap);
                            quiet_floor_db_ = std::clamp(quiet_floor_db_ + step, -45.0, -24.0);
                        } else {
                            floor_recovery_active_ = false;
                        }
                    } else {
                        floor_recovery_active_ = false;
                    }
                } else {
                    floor_recovery_active_ = false;
                }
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
        last_f90_raw_hz_ = bk.f90_raw_hz;
        last_gate_ = bk.gate;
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
            if (trace_cols_[i + 2].t - trace_cols_[i - 2].t > 0.45)
                continue;
            vvs[i] = (-3.0 * vv[i - 2] + 12.0 * vv[i - 1] + 17.0 * vv[i] +
                      12.0 * vv[i + 1] - 3.0 * vv[i + 2]) /
                     35.0;
        }
    }

    for (size_t i = 0; i < n; ++i) {
        double dv = 0.0;
        double dt = 0.08;
        const bool left_ok = (i > 0) && ((trace_cols_[i].t - trace_cols_[i - 1].t) <= 0.25);
        const bool right_ok = (i + 1 < n) && ((trace_cols_[i + 1].t - trace_cols_[i].t) <= 0.25);
        if (left_ok && right_ok) {
            dv = vvs[i + 1] - vvs[i - 1];
            dt = trace_cols_[i + 1].t - trace_cols_[i - 1].t;
        } else if (right_ok) {
            dv = vvs[i + 1] - vvs[i];
            dt = trace_cols_[i + 1].t - trace_cols_[i].t;
        } else if (left_ok) {
            dv = vvs[i] - vvs[i - 1];
            dt = trace_cols_[i].t - trace_cols_[i - 1].t;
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

    auto hasLiveBlock = [](const CSIData &src, int blk) -> bool {
        if (blk < 0 || blk > 3 || src.chains.size() < 2) return false;
        const size_t start = static_cast<size_t>(blk) * 53;
        for (size_t c = 0; c < 2; ++c) {
            const auto &amps = src.chains[c].amplitudes;
            if (amps.size() < start + 53) return false;
            float sum = 0.0f;
            for (size_t k = 0; k < 53; ++k) sum += amps[start + k];
            if ((sum / 53.0f) <= 1.0f) return false;
        }
        return true;
    };

    const size_t raw_tones = frame.tonesPerChain();
    int chosen_subband = -1;
    if (frame.channel_bw == 2 && frame.chains.size() == 3 && raw_tones == 212) {
        if (sticky_20mhz_block_ >= 0 && narrowband_ && input_tones_ == 54) {
            if (frame.doppler_b23_usable && sticky_20mhz_block_ >= 2) {
                chosen_subband = sticky_20mhz_block_;
            } else if (frame.usable_20mhz_block == sticky_20mhz_block_ ||
                       hasLiveBlock(frame, sticky_20mhz_block_)) {
                chosen_subband = sticky_20mhz_block_;
            } else {
                syncOutputFlags(frame);
                return;
            }
        } else if (!frame.doppler_b23_usable && frame.usable_20mhz_block >= 0 && frame.usable_20mhz_block < 4) {
            if (tones_calibrated_ && !narrowband_ && input_tones_ == 212) {
                // Giữ ổn định phiên 80 MHz đã hiệu chuẩn, bỏ qua gói đơn subband hiếm gặp
                syncOutputFlags(frame);
                return;
            }
            chosen_subband = frame.usable_20mhz_block;
        }
    }

    CSIData sliced_frame;
    if (chosen_subband >= 0) {
        sliced_frame = makeRescued20MHzSubbandFrame(frame, chosen_subband);
    }
    const CSIData &eff = (chosen_subband >= 0) ? sliced_frame : frame;

    // Hỗ trợ native cả 20 MHz / 54 tone (1-3 chains) và 80 MHz / 212 tone (3 chains)
    const size_t tones = eff.tonesPerChain();
    const bool is20 = (eff.channel_bw == 0 && tones == 54 && !eff.chains.empty() && eff.chains.size() <= 3);
    const bool is80 = (eff.channel_bw == 2 && eff.chains.size() == 3 && tones == 212);
    const bool subband_blocked = is80 ? !eff.doppler_b23_usable : eff.is_partial_bw;
    if (subband_blocked || !hasValidCsiSamples(eff)) {
        syncOutputFlags(frame);
        return;
    }

    // Nếu không phải 20 MHz / 54 tone hoặc 80 MHz / 3x212 tone -> fallback mượt
    if (!is20 && !is80) {
        if (input_tones_ != 0 || doppler_ready_) {
            const bool shared = has_shared_origin_;
            const uint64_t s_tsf = shared_tsf_origin_us_;
            const uint64_t s_host = shared_host_origin_ns_;
            reset();
            if (shared) setSharedOrigin(s_tsf, s_host);
        }
        updateFallback(frame);
        return;
    }

    for (const auto &ch : eff.chains) {
        if (ch.amplitudes.size() != tones) {
            syncOutputFlags(frame);
            return;
        }
    }

    if (input_chains_ != eff.chains.size() || input_tones_ != tones || narrowband_ != is20) {
        const bool shared = has_shared_origin_;
        const uint64_t s_tsf = shared_tsf_origin_us_;
        const uint64_t s_host = shared_host_origin_ns_;
        reset();
        if (shared) setSharedOrigin(s_tsf, s_host);
        input_chains_ = eff.chains.size();
        input_tones_ = tones;
        narrowband_ = is20;
        half_lambda_ = 0.5 * (3.0e8 / (is20 ? 2.412e9 : 5.22e9));
    }
    if (chosen_subband >= 0 && sticky_20mhz_block_ < 0) {
        sticky_20mhz_block_ = chosen_subband;
    }

    if (eff.csi_frequency_mhz > 0.0f) {
        half_lambda_ = 0.5 * (3.0e8 / (static_cast<double>(eff.csi_frequency_mhz) * 1.0e6));
    }

    // Quy đổi thời gian t_sec (ưu tiên chip_tsf_us, chống reset/wrap đồng hồ)
    const uint64_t tsf = eff.chip_tsf_us > 0 ? eff.chip_tsf_us : (eff.timestamp_ns / 1000ULL);
    const uint64_t host_ns = eff.timestamp_ns;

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
        const uint64_t back_gap = last_tsf_us_ - tsf;
        if (tsf == last_tsf_us_ || back_gap <= 1000000ULL) {
            // Bỏ qua gói trùng hoặc trễ ngoài thứ tự (<= 1s) để không làm nhảy trục thời gian
            syncOutputFlags(frame);
            return;
        }
        double host_t = latest_t_s_ + 0.004;
        if (has_shared_origin_ && host_ns > shared_host_origin_ns_) {
            host_t = static_cast<double>(host_ns - shared_host_origin_ns_) * 1.0e-9;
        } else if (last_host_ns_ > 0 && host_ns > last_host_ns_) {
            host_t = latest_t_s_ + static_cast<double>(host_ns - last_host_ns_) * 1.0e-9;
        }
        time_shift_s_ = std::max(latest_t_s_ + 0.003, host_t);
        tsf_origin_us_ = tsf;
    }
    const double t_sec = time_shift_s_ + static_cast<double>(tsf - tsf_origin_us_) * 1.0e-6;
    last_tsf_us_ = tsf;
    last_host_ns_ = host_ns;

    if (has_next_start_ && (t_sec - latest_t_s_ > kSegmentBreakS)) {
        {
            FlushTailScope flush_guard(true);
            while (stepDopplerWindow()) {
            }
        }
        packets_.clear();
        next_start_s_ = t_sec;
    }

    Packet42 pkt;
    pkt.t_sec = t_sec;
    pkt.has_rxmeta = eff.has_wmi_rxmeta;
    for (size_t c = 0; c < 3; ++c) {
        if (eff.has_wmi_rxmeta && eff.agc_indices[c] > 0) {
            last_valid_agc_[c] = eff.agc_indices[c];
        }
        pkt.agc[c] = (eff.has_wmi_rxmeta && eff.agc_indices[c] > 0)
                         ? eff.agc_indices[c]
                         : last_valid_agc_[c];
    }
    for (size_t c = 0; c < input_chains_; ++c) {
        const auto &amps = eff.chains[c].amplitudes;
        if (amps.size() != input_tones_) {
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
    while (packets_.size() > kPacketBufferMaxCount ||
           (!packets_.empty() && (t_sec - packets_.front().t_sec > kPacketBufferMaxAgeS))) {
        packets_.pop_front();
    }
    motion_window_samples_ = packets_.size();

    if (!tones_calibrated_) {
        cal_packets_.push_back(pkt);
        if (cal_packets_.size() >= kCalMinPackets &&
            (cal_packets_.back().t_sec - cal_packets_.front().t_sec >= kCalTargetDurationS)) {
            calibrateTop42Tones();
        }
        if (!tones_calibrated_) {
            syncOutputFlags(frame);
            return;
        }
    }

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

    const bool gate_open = isMotionGateOpen(4.5f, 5.0);

    oss << "{\"span_s\":10.0,\"end_t\":" << end_t
        << ",\"ready\":" << (doppler_ready_ ? "true" : "false")
        << ",\"max_frequency_hz\":" << max_frequency_hz_
        << ",\"input_tones\":" << input_tones_
        << ",\"input_chains\":" << input_chains_
        << ",\"quiet_floor_db\":" << quiet_floor_db_
        << ",\"doppler_fs_hz\":" << active_fs_hz_
        << ",\"doppler_fft_size\":" << active_nfft_
        << ",\"raw_rate_hz\":" << last_raw_rate_hz_
        << ",\"window_packets\":" << last_win_packets_
        << ",\"window_max_gap_ms\":" << last_win_max_gap_ms_
        << ",\"rejected_windows\":" << rejected_windows_
        << ",\"gap_skipped_cols\":" << gap_skipped_cols_
        << ",\"motion_gate_open\":" << (gate_open ? "true" : "false")
        << ",\"shared_100hz_samples\":" << shared_100hz_.size()
        << ",\"freqs_hz\":[";
    for (size_t i = 0; i < active_bins_; ++i) {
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
        for (size_t i = 0; i < active_bins_; ++i) {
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
    oss << "],\"doppler_f90_raw\":[";
    for (size_t j = 0; j < slice.size(); ++j) {
        if (j) oss << ',';
        oss << '[' << slice[j]->t << ',' << safeVal(slice[j]->f90_raw_hz) << ']';
    }
    oss << "],\"doppler_gate\":[";
    for (size_t j = 0; j < slice.size(); ++j) {
        if (j) oss << ',';
        oss << '[' << slice[j]->t << ',' << safeVal(slice[j]->gate) << ']';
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
        << ",\"doppler_f90_raw_hz\":" << safeVal(last_f90_raw_hz_)
        << ",\"doppler_gate\":" << safeVal(last_gate_)
        << ",\"doppler_f90_peak_hz\":" << safeVal(pk_f90)
        << ",\"window_packets\":" << last_win_packets_
        << ",\"window_max_gap_ms\":" << last_win_max_gap_ms_
        << ",\"rejected_windows\":" << rejected_windows_
        << ",\"gap_skipped_cols\":" << gap_skipped_cols_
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
