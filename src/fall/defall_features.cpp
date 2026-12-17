#include "fall/defall_features.hpp"

#include "fall/stream_frontend.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace fall {
namespace {
constexpr int kFrameLen = 50;
constexpr int kFrameStep = 5;
constexpr double kFrameDt = 0.05;
constexpr double kLagStep = 0.005;
constexpr double kPi = 3.14159265358979323846;
constexpr double kDefaultCarrierHz = 5.2e9;
constexpr double kBesselValley = 3.8317;
constexpr double kBesselZero = 2.4048;
constexpr int kPeakHalf = 25;

inline double clipd(double v, double lo, double hi) { return std::min(std::max(v, lo), hi); }

int argmaxFirst(const double *v, int n) {
    int k = 0;
    for (int i = 1; i < n; ++i)
        if (v[i] > v[k])
            k = i;
    return k;
}

double meanRange(const double *v, int lo, int hi) {
    double s = 0.0;
    for (int i = lo; i < hi; ++i)
        s += v[i];
    return s / static_cast<double>(hi - lo);
}

// numpy.percentile(..., method="linear")
double percentileLinear(std::vector<double> v, double q) {
    std::sort(v.begin(), v.end());
    const double pos = q / 100.0 * static_cast<double>(v.size() - 1);
    const size_t lo = static_cast<size_t>(std::floor(pos));
    const size_t hi = std::min(lo + 1, v.size() - 1);
    const double frac = pos - static_cast<double>(lo);
    return v[lo] + (v[hi] - v[lo]) * frac;
}

// np.gradient with unit spacing / dx, edge_order=1
void gradient(const double *y, int n, double dx, double *out) {
    out[0] = (y[1] - y[0]) / dx;
    out[n - 1] = (y[n - 1] - y[n - 2]) / dx;
    for (int i = 1; i < n - 1; ++i)
        out[i] = (y[i + 1] - y[i - 1]) / (2.0 * dx);
}

// Max normalized autocorrelation over lags [7, hi_lag) of v[0:n]; 0 when energy tiny.
double periodicity(const double *v, int n, int hi_lag_cap) {
    double mean = 0.0;
    for (int i = 0; i < n; ++i)
        mean += v[i];
    mean /= n;
    std::vector<double> vc(static_cast<size_t>(n));
    double e = 0.0;
    for (int i = 0; i < n; ++i) {
        vc[i] = v[i] - mean;
        e += vc[i] * vc[i];
    }
    if (e <= 1e-6)
        return 0.0;
    const int hi_lag = std::min(hi_lag_cap, n);
    if (hi_lag <= 7)
        return 0.0;
    double best = -std::numeric_limits<double>::infinity();
    for (int lag = 7; lag < hi_lag; ++lag) {
        double s = 0.0;
        for (int i = 0; i + lag < n; ++i)
            s += vc[i] * vc[i + lag];
        best = std::max(best, s / (e + 1e-12));
    }
    return best;
}

double burstWidthSeconds(const double *v, int n) {
    const int pk = argmaxFirst(v, n);
    const double v_max = v[pk];
    if (v_max < 0.15)
        return 0.0;
    const int lo = std::max(0, pk - 30), hi = std::min(n, pk + 31);
    int cnt = 0;
    for (int i = lo; i < hi; ++i)
        if (v[i] >= 0.60 * v_max)
            ++cnt;
    return cnt * kFrameDt;
}

double dtwDistance(const double *x, const double *y, int n, int m, int band) {
    band = std::max(band, std::abs(n - m));
    const double inf = std::numeric_limits<double>::infinity();
    std::vector<double> dp(static_cast<size_t>((n + 1) * (m + 1)), inf);
    auto at = [&](int i, int j) -> double & { return dp[static_cast<size_t>(i * (m + 1) + j)]; };
    at(0, 0) = 0.0;
    for (int i = 1; i <= n; ++i) {
        const int j_lo = std::max(1, i - band), j_hi = std::min(m, i + band);
        for (int j = j_lo; j <= j_hi; ++j) {
            const double d = x[i - 1] - y[j - 1];
            at(i, j) = d * d + std::min({at(i - 1, j), at(i, j - 1), at(i - 1, j - 1)});
        }
    }
    return std::sqrt(at(n, m) / static_cast<double>(n + m));
}
}  // namespace

void extractWindowFeatures(const std::vector<float> &window, const FeatureAux &aux, WindowFeatures &out,
                           double carrier_hz) {
    const double eff_carrier_hz = (carrier_hz > 0.0) ? carrier_hz : kDefaultCarrierHz;
    const double k_wave = 2.0 * kPi / (3.0e8 / eff_carrier_hz);
    const int N = kWinSamples, C = kCols;
    // ---- ACF & kinematics (extract_acf_and_kinematics)
    std::vector<double> x(static_cast<size_t>(N * C));
    for (int c = 0; c < C; ++c) {
        double m = 0.0;
        for (int r = 0; r < N; ++r)
            m += window[r * C + c];
        m /= N;
        for (int r = 0; r < N; ++r)
            x[r * C + c] = static_cast<double>(window[r * C + c]) - m;
    }
    std::array<double, kFrames> tot_var{};
    std::array<std::array<double, kLags>, kFrames> acf200{};
    std::vector<double> fr(static_cast<size_t>(kFrameLen));
    for (int f = 0; f < kFrames; ++f) {
        const int s = f * kFrameStep;
        std::array<double, kRawLags> cov{};
        double var_sum = 0.0;
        for (int c = 0; c < C; ++c) {
            double m = 0.0;
            for (int i = 0; i < kFrameLen; ++i)
                m += x[(s + i) * C + c];
            m /= kFrameLen;
            double sq = 0.0;
            for (int i = 0; i < kFrameLen; ++i) {
                fr[i] = x[(s + i) * C + c] - m;
                sq += fr[i] * fr[i];
            }
            var_sum += sq / kFrameLen;
            for (int lag = 0; lag < kRawLags; ++lag) {
                double acc = 0.0;
                for (int i = 0; i + lag < kFrameLen; ++i)
                    acc += fr[i] * fr[i + lag];
                cov[lag] += acc;
            }
        }
        tot_var[f] = var_sum / C;
        std::array<double, kRawLags> a100{};
        for (int lag = 0; lag < kRawLags; ++lag)
            cov[lag] /= static_cast<double>(kFrameLen - lag);
        for (int lag = 0; lag < kRawLags; ++lag)
            a100[lag] = clipd(cov[lag] / (cov[0] + 1e-12), -1.0, 1.0);
        for (int l = 0; l < kLags; ++l) {
            double acc = 0.0;
            for (int k = 0; k < kRawLags; ++k)
                acc += a100[k] * aux.acf_interp[l][k];
            acf200[f][l] = clipd(acc, -1.0, 1.0);
        }
        acf200[f][0] = 1.0;
    }

    out.acf_2d.assign(2 * kLags * kFrames, 0.0f);
    for (int f = 0; f < kFrames; ++f) {
        std::array<double, kLags> d{};
        gradient(acf200[f].data(), kLags, 1.0, d.data());
        for (int l = 0; l < kLags; ++l) {
            out.acf_2d[(0 * kLags + l) * kFrames + f] = static_cast<float>(acf200[f][l]);
            out.acf_2d[(1 * kLags + l) * kFrames + f] = static_cast<float>(d[l] * 4.0);
        }
    }

    std::array<double, kFrames> v_raw{}, depth{};
    for (int f = 0; f < kFrames; ++f) {
        const auto &row = acf200[f];
        int valley = -1;
        for (int li = 2; li < kLags - 1; ++li) {
            if (row[li] < row[li - 1] && row[li] <= row[li + 1] && row[li] < 0.65) {
                valley = li;
                break;
            }
        }
        if (valley >= 0) {
            const double y0 = row[valley - 1], y1 = row[valley], y2 = row[valley + 1];
            const double den = y0 - 2.0 * y1 + y2;
            const double shift = std::fabs(den) > 1e-12 ? 0.5 * (y0 - y2) / den : 0.0;
            const double tau = (valley + clipd(shift, -0.5, 0.5)) * kLagStep;
            v_raw[f] = kBesselValley / (k_wave * std::max(tau, 1e-4));
            depth[f] = std::max(0.0, 1.0 - y1);
        } else {
            int neg = -1;
            double mn = std::numeric_limits<double>::infinity();
            for (int li = 2; li < kLags; ++li) {
                if (neg < 0 && row[li] <= 0.0)
                    neg = li - 2;
                mn = std::min(mn, row[li]);
            }
            if (neg >= 0) {
                const double tau0 = (neg + 2) * kLagStep;
                v_raw[f] = kBesselZero / (k_wave * std::max(tau0, 1e-4));
                depth[f] = std::max(0.0, 1.0 - mn);
            }
        }
    }

    std::array<double, kFrames> gate{}, v_gated{}, v_smooth{}, a_est{};
    for (int f = 0; f < kFrames; ++f) {
        gate[f] = tot_var[f] / (tot_var[f] + 0.025);
        v_gated[f] = clipd(v_raw[f] * gate[f], 0.0, 4.5);
    }
    static const double kSg[7] = {-2.0 / 21, 3.0 / 21, 6.0 / 21, 7.0 / 21, 6.0 / 21, 3.0 / 21, -2.0 / 21};
    for (int f = 0; f < kFrames; ++f) {
        double acc = 0.0;
        if (f < 3) {
            for (int k = 0; k < 7; ++k)
                acc += aux.sg_head[f][k] * v_gated[k];
        } else if (f >= kFrames - 3) {
            for (int k = 0; k < 7; ++k)
                acc += aux.sg_tail[f - (kFrames - 3)][k] * v_gated[kFrames - 7 + k];
        } else {
            for (int k = 0; k < 7; ++k)
                acc += kSg[k] * v_gated[f - 3 + k];
        }
        v_smooth[f] = clipd(acc, 0.0, 4.5);
    }
    gradient(v_smooth.data(), kFrames, kFrameDt, a_est.data());
    const double quiet = percentileLinear(std::vector<double>(tot_var.begin(), tot_var.end()), 15.0);

    out.kin_1d.assign(5 * kFrames, 0.0f);
    for (int f = 0; f < kFrames; ++f) {
        out.kin_1d[0 * kFrames + f] = static_cast<float>(v_smooth[f]);
        out.kin_1d[1 * kFrames + f] = static_cast<float>(a_est[f]);
        out.kin_1d[2 * kFrames + f] = static_cast<float>(std::log((tot_var[f] + 1e-3) / (quiet + 1e-3)));
        out.kin_1d[3 * kFrames + f] = static_cast<float>(depth[f] * gate[f]);
        out.kin_1d[4 * kFrames + f] = static_cast<float>(std::log1p(tot_var[f]));
    }

    // ---- window dB statistics (compute_window_db_stats)
    {
        const int n1 = 100, n15 = 150, mid_lo = 150, mid_hi = 250;
        auto rms = [&](int lo, int hi) {
            double s = 0.0;
            for (int r = lo; r < hi; ++r)
                for (int c = 0; c < C; ++c) {
                    const double v = window[r * C + c];
                    s += v * v;
                }
            return std::sqrt(s / static_cast<double>((hi - lo) * C));
        };
        auto colMean = [&](int lo, int hi, std::array<double, kCols> &m) {
            for (int c = 0; c < C; ++c) {
                double s = 0.0;
                for (int r = lo; r < hi; ++r)
                    s += window[r * C + c];
                m[c] = s / (hi - lo);
            }
        };
        auto meanStd = [&](int lo, int hi) {
            double tot = 0.0;
            for (int c = 0; c < C; ++c) {
                double m = 0.0;
                for (int r = lo; r < hi; ++r)
                    m += window[r * C + c];
                m /= (hi - lo);
                double v = 0.0;
                for (int r = lo; r < hi; ++r) {
                    const double d = window[r * C + c] - m;
                    v += d * d;
                }
                tot += std::sqrt(v / (hi - lo));
            }
            return tot / C;
        };
        std::array<double, kCols> mf{}, mm{}, ml{};
        colMean(0, n1, mf);
        colMean(mid_lo, mid_hi, mm);
        colMean(N - n1, N, ml);
        double ps = 0.0, pm = 0.0;
        for (int c = 0; c < C; ++c) {
            ps += (ml[c] - mf[c]) * (ml[c] - mf[c]);
            pm += (ml[c] - mm[c]) * (ml[c] - mm[c]);
        }
        const double rf = rms(0, n1), rl = rms(N - n1, N);
        const double ws[8] = {rf, rl, rl - rf, std::sqrt(ps / C), meanStd(0, n1), meanStd(N - n1, N),
                              meanStd(N - n15, N), std::sqrt(pm / C)};
        for (int i = 0; i < 8; ++i)
            out.w_stats[i] = static_cast<float>(ws[i]);
    }

    // ---- V1 context features (extract_v1_context_features), from float32 kin/w_stats
    {
        const int n = kFrames;
        std::array<double, kFrames> v{}, dep{}, tv{}, coh_t{};
        for (int f = 0; f < n; ++f) {
            v[f] = out.kin_1d[0 * n + f];
            dep[f] = clipd(out.kin_1d[3 * n + f], 0.0, 2.0);
            tv[f] = std::max(std::expm1(static_cast<double>(out.kin_1d[4 * n + f])), 0.0);
            coh_t[f] = std::sqrt(std::max(tv[f] * dep[f], 0.0));
        }
        double coh_peak = 0.0, coh_mean = 0.0;
        for (int f = 0; f < n; ++f) {
            coh_peak = std::max(coh_peak, coh_t[f]);
            coh_mean += coh_t[f];
        }
        coh_mean /= n;
        const int pk_v = argmaxFirst(v.data(), n);
        const int pk_e = argmaxFirst(tv.data(), n);
        const double e_max = tv[pk_e];

        double post_rel;
        if (n - (pk_v + 24) >= 6)
            post_rel = meanRange(tv.data(), pk_v + 24, std::min(n, pk_v + 60)) / (e_max + 0.02);
        else if (n - (pk_v + 10) >= 6)
            post_rel = meanRange(tv.data(), pk_v + 10, n) / (e_max + 0.02);
        else
            post_rel = 1.0;

        const double tail_log = std::log1p(meanRange(tv.data(), std::max(0, n - 25), n));

        bool has_pre = true, has_post = true;
        double pre_mean = 0.0, post_mean = 0.0;
        const int pre_hi = std::max(0, pk_v - 10), pre_lo = std::max(0, pk_v - 45);
        if (pre_hi - pre_lo >= 4)
            pre_mean = meanRange(tv.data(), pre_lo, pre_hi);
        else if (pk_v >= 4)
            pre_mean = meanRange(tv.data(), 0, pk_v);
        else
            has_pre = false;
        if (n - (pk_v + 16) >= 6)
            post_mean = meanRange(tv.data(), pk_v + 16, std::min(n, pk_v + 50));
        else if (n - (pk_v + 6) >= 6)
            post_mean = meanRange(tv.data(), pk_v + 6, n);
        else
            has_post = false;
        const double asym = (has_pre && has_post) ? std::log1p(pre_mean) - std::log1p(post_mean) : 0.0;

        const double pre_period = pk_v >= 32 ? periodicity(v.data(), pk_v, 26) : 0.0;

        double post_active;
        auto fracAbove = [&](int lo) {
            int cnt = 0;
            for (int f = lo; f < n; ++f)
                if (v[f] > 0.35)
                    ++cnt;
            return static_cast<double>(cnt) / (n - lo);
        };
        if (n - (pk_v + 16) >= 5)
            post_active = fracAbove(pk_v + 16);
        else if (n - (pk_v + 6) >= 5)
            post_active = fracAbove(pk_v + 6);
        else
            post_active = 0.5;

        double rise = 0.0, decay = 0.0;
        const double v_max = v[pk_v];
        if (v_max > 0.15) {
            const double thr = 0.25 * v_max;
            int left = pk_v, right = pk_v;
            while (left > 0 && v[left] > thr)
                --left;
            while (right < n - 1 && v[right] > thr)
                ++right;
            rise = (pk_v - left) * kFrameDt;
            decay = (right - pk_v) * kFrameDt;
        }
        const double ws2 = out.w_stats[2], ws3 = out.w_stats[3], ws5 = out.w_stats[5];
        double ctx[12] = {post_rel,
                          tail_log,
                          asym,
                          pre_period,
                          post_active,
                          std::log(coh_peak + 0.05),
                          coh_peak / (coh_mean + 0.05),
                          rise,
                          decay,
                          ws2,
                          ws3,
                          ws3 / (ws5 + 0.15)};
        for (int i = 0; i < 12; ++i) {
            double val = ctx[i];
            if (std::isnan(val))
                val = 0.0;
            else if (std::isinf(val))
                val = val > 0 ? 10.0 : -10.0;
            out.ctx[i] = static_cast<float>(val);
        }
        // coherent_motion_peak (static-noise gate input), same formula, cast to float32
        out.coh_peak = static_cast<float>(coh_peak);
    }
}

std::array<float, 10> base10Features(const std::vector<float> &kin_1d,
                                     const std::array<std::array<float, kSegLen>, 3> &templates) {
    const int n = kFrames;
    std::array<double, kFrames> v{}, a{}, le{};
    for (int f = 0; f < n; ++f) {
        v[f] = kin_1d[0 * n + f];
        a[f] = kin_1d[1 * n + f];
        le[f] = kin_1d[2 * n + f];
    }
    const int pk = argmaxFirst(v.data(), n);
    std::array<double, kSegLen> seg{};
    const int src_lo = std::max(0, pk - kPeakHalf), src_hi = std::min(n, pk + kPeakHalf + 1);
    const int dst_lo = src_lo - (pk - kPeakHalf);
    for (int i = src_lo; i < src_hi; ++i)
        seg[dst_lo + (i - src_lo)] = v[i];
    double d[3];
    for (int k = 0; k < 3; ++k) {
        std::array<double, kSegLen> y{};
        for (int i = 0; i < kSegLen; ++i)
            y[i] = templates[k][i];
        d[k] = dtwDistance(seg.data(), y.data(), kSegLen, kSegLen, 10);
    }
    const double per = periodicity(v.data(), n, 26);
    const double v_max = v[pk];
    const double bw = burstWidthSeconds(v.data(), n);
    const int pre_lo = std::max(0, pk - 44), pre_hi = std::max(0, pk - 16);
    const int post_lo = std::min(n, pk + 16), post_hi = std::min(n, pk + 44);
    const double pre_ratio = (pre_hi > pre_lo ? meanRange(v.data(), pre_lo, pre_hi) : v_max * 0.5) / (v_max + 0.1);
    const double post_ratio = (post_hi > post_lo ? meanRange(v.data(), post_lo, post_hi) : v_max * 0.5) / (v_max + 0.1);
    double a_max = 0.0;
    for (int i = std::max(0, pk - 20); i < std::min(n, pk + 21); ++i)
        a_max = std::max(a_max, std::fabs(a[i]));
    double be = -std::numeric_limits<double>::infinity();
    for (int f = 0; f < n; ++f)
        be = std::max(be, le[f]);
    return {static_cast<float>(d[0]), static_cast<float>(d[1]), static_cast<float>(d[2]),
            static_cast<float>(std::min(d[0], d[1]) / (d[2] + 0.05)), static_cast<float>(per),
            static_cast<float>(bw), static_cast<float>(pre_ratio), static_cast<float>(post_ratio),
            static_cast<float>(a_max), static_cast<float>(be)};
}

}  // namespace fall
