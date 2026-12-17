#include "fall/window_preprocess.hpp"

#include <algorithm>
#include <cmath>

namespace fall {
namespace {
constexpr double kFsOut = 100.0;
constexpr float kDropDb = 10.0f;
constexpr int kValidityK = 9;
constexpr int kHampelK = 7;

// scipy.signal.butter(4, 40, fs=rate, output='sos') and sosfilt_zi(sos), rate = 200..1000 Hz.
struct AaFilter {
    int rate;
    double sos[2][6];
    double zi[2][2];
};
const AaFilter kAa[] = {
    {200, {{0.04658290663644365, 0.0931658132728873, 0.04658290663644365, 1.0, -0.32897567737095307, 0.064587654916443}, {1.0, 2.0, 1.0, 1.0, -0.45311952065238476, 0.4663255707632367}}, {{0.20671860589126928, 0.030222755955490663}, {0.746698487472287, -0.21302405823552367}}},
    {300, {{0.012634281782244282, 0.025268563564488564, 0.012634281782244282, 1.0, -0.7934780166886434, 0.18583428877425623}, {1.0, 2.0, 1.0, 1.0, -1.0419436722396458, 0.5571603844419665}}, {{0.11616989626833582, -0.011301951036937935}, {0.8711958219494194, -0.4283562063913861}}},
    {400, {{0.004824343357716229, 0.009648686715432458, 0.004824343357716229, 1.0, -1.0485995763626117, 0.2961403575616696}, {1.0, 2.0, 1.0, 1.0, -1.3209134308194264, 0.6327387928852766}}, {{0.07313199715874634, -0.01826167519702827}, {0.9220436594835377, -0.5547824523688142}}},
    {500, {{0.0022348916980823265, 0.004469783396164653, 0.0022348916980823265, 1.0, -1.2128120926202186, 0.3840041622865537}, {1.0, 2.0, 1.0, 1.0, -1.479798894397217, 0.6886769530538618}}, {{0.049984622966078945, -0.01781761928553933}, {0.9477804853358401, -0.6364574383897014}}},
    {600, {{0.00117527954957051, 0.00235055909914102, 0.00117527954957051, 1.0, -1.3280442217858617, 0.4537253846271346}, {1.0, 2.0, 1.0, 1.0, -1.5810052714668714, 0.7306257266569383}}, {{0.03622983424794618, -0.01579637009522949}, {0.962594886202483, -0.6932206128594213}}},
    {700, {{0.0006764276309592492, 0.0013528552619184984, 0.0006764276309592492, 1.0, -1.4135815713363153, 0.5098578526245269}, {1.0, 2.0, 1.0, 1.0, -1.650530608665399, 0.7629450263239794}}, {{0.027427176783685878, -0.013652415766900886}, {0.9718963955853557, -0.734841421909335}}},
    {800, {{0.00041659920440659937, 0.0008331984088131987, 0.00041659920440659937, 1.0, -1.4796742169311934, 0.5558215432824889}, {1.0, 2.0, 1.0, 1.0, -1.7009643319435257, 0.7884997398152979}}, {{0.021467252763536417, -0.011746917169381022}, {0.978116148032056, -0.7666158878473541}}},
    {900, {{0.00027048614955680554, 0.0005409722991136111, 0.00027048614955680554, 1.0, -1.532311513313872, 0.594062802864659}, {1.0, 2.0, 1.0, 1.0, -1.7390818247256314, 0.8091658411792401}}, {{0.017250517963845302, -0.010138090663054072}, {0.9824789958865954, -0.7916448370658359}}},
    {1000, {{0.00018321602336960938, 0.00036643204673921876, 0.00018321602336960938, 1.0, -1.5752399777881516, 0.6263342591591414}, {1.0, 2.0, 1.0, 1.0, -1.7688278599237215, 0.8262013329476159}}, {{0.014160152232603971, -0.008800526907082348}, {0.9856566317440251, -0.8118579646916412}}},
};

inline float db32(float a) { return 20.0f * std::log10(std::max(std::fabs(a), 1e-12f)); }

// numpy float32 add.reduce over a contiguous run (pairwise, 8 accumulators; n in [8, 128]).
float pairwiseSum52(const float *a) {
    constexpr int n = 52;
    float r[8];
    for (int j = 0; j < 8; ++j)
        r[j] = a[j];
    int i = 8;
    for (; i < n - (n % 8); i += 8)
        for (int j = 0; j < 8; ++j)
            r[j] += a[i + j];
    float res = ((r[0] + r[1]) + (r[2] + r[3])) + ((r[4] + r[5]) + (r[6] + r[7]));
    for (; i < n; ++i)
        res += a[i];
    return res;
}

// numpy.arange(start, stop, step) for float64, including numpy's fill() rounding.
void arange(double start, double stop, double step, std::vector<double> &out) {
    const double len_f = std::ceil((stop - start) / step);
    const long len = len_f > 0 ? static_cast<long>(len_f) : 0;
    out.resize(static_cast<size_t>(len));
    if (len > 0)
        out[0] = start;
    if (len > 1)
        out[1] = start + step;
    const double delta = len > 1 ? out[1] - start : step;
    for (long i = 2; i < len; ++i)
        out[static_cast<size_t>(i)] = start + static_cast<double>(i) * delta;
}

// numpy.interp(x, xp, fp) for one value.
double interp1(double x, const double *xp, const double *fp, size_t n) {
    if (x < xp[0])
        return fp[0];
    if (x > xp[n - 1])
        return fp[n - 1];
    const size_t j = static_cast<size_t>(std::upper_bound(xp, xp + n, x) - xp) - 1;
    if (j == n - 1)
        return fp[n - 1];
    if (xp[j] == x)
        return fp[j];
    const double slope = (fp[j + 1] - fp[j]) / (xp[j + 1] - xp[j]);
    return slope * (x - xp[j]) + fp[j];
}

template <size_t K, typename T>
T medianClamped(const std::vector<T> &v, long i, long n) {
    std::array<T, K> w{};
    const long h = static_cast<long>(K / 2);
    for (long d = -h; d <= h; ++d)
        w[static_cast<size_t>(d + h)] = v[static_cast<size_t>(std::min(std::max(i + d, 0L), n - 1))];
    std::nth_element(w.begin(), w.begin() + K / 2, w.end());
    return w[K / 2];
}

// scipy.signal.sosfiltfilt(sos, x, padtype='odd', padlen) on one column.
void sosfiltfilt(const AaFilter &f, std::vector<double> &x, int padlen) {
    const long n = static_cast<long>(x.size());
    std::vector<double> ext(static_cast<size_t>(n + 2 * padlen));
    for (int i = 0; i < padlen; ++i)
        ext[static_cast<size_t>(i)] = 2.0 * x[0] - x[static_cast<size_t>(padlen - i)];
    std::copy(x.begin(), x.end(), ext.begin() + padlen);
    for (int i = 0; i < padlen; ++i)
        ext[static_cast<size_t>(padlen + n + i)] = 2.0 * x[static_cast<size_t>(n - 1)] - x[static_cast<size_t>(n - 2 - i)];
    auto run = [&](std::vector<double> &y, double x0) {
        double z[2][2];
        for (int s = 0; s < 2; ++s)
            for (int k = 0; k < 2; ++k)
                z[s][k] = f.zi[s][k] * x0;
        for (double &v : y) {
            double cur = v;
            for (int s = 0; s < 2; ++s) {
                const double *q = f.sos[s];
                const double nw = q[0] * cur + z[s][0];
                z[s][0] = q[1] * cur - q[4] * nw + z[s][1];
                z[s][1] = q[2] * cur - q[5] * nw;
                cur = nw;
            }
            v = cur;
        }
    };
    run(ext, ext.front());
    std::reverse(ext.begin(), ext.end());
    run(ext, ext.front());
    std::reverse(ext.begin(), ext.end());
    std::copy(ext.begin() + padlen, ext.begin() + padlen + n, x.begin());
}
}  // namespace

void makePacketRecord(double t, const Amp &amp, PacketRec &rec) {
    const ColumnLayout &L = ultraFlatLayout();
    rec.t = t;
    std::array<double, kGroups> mu{};
    for (int c = 0; c < 3; ++c) {
        for (int b = 2; b <= 3; ++b) {
            const int g = c * 2 + (b - 2);
            float db[52];
            int k = 0;
            for (int tn = b * 53; tn < (b + 1) * 53; ++tn)
                if (tn % 53 != 26)
                    db[k++] = db32(amp[c][tn]);
            mu[g] = static_cast<double>(pairwiseSum52(db)) / 52.0;
            std::sort(db, db + 52);
            rec.level[g] = (db[25] + db[26]) / 2.0f;
        }
    }
    for (int i = 0; i < kCols; ++i)
        rec.agc[i] = static_cast<float>(static_cast<double>(db32(amp[L.chain[i]][L.tone[i]])) - mu[L.group[i]]);
}

bool preprocessWindow(const std::deque<PacketRec> &packets, double segment_start, double start, double end,
                      std::vector<float> &out, std::string &reason) {
    const ColumnLayout &L = ultraFlatLayout();
    const double sel_lo = std::max(segment_start, start - 1.0) - 1e-9, sel_hi = end + 0.25 + 1e-9;
    auto lo_it = std::lower_bound(packets.begin(), packets.end(), sel_lo,
                                  [](const PacketRec &p, double v) { return p.t < v; });
    auto hi_it = std::upper_bound(lo_it, packets.end(), sel_hi, [](double v, const PacketRec &p) { return v < p.t; });
    const long M = static_cast<long>(hi_it - lo_it);
    if (M < 2) {
        reason = "too_few_packets";
        return false;
    }
    // group_validity over the selected packets (median_filter size 9, mode 'nearest')
    std::vector<uint8_t> valid(static_cast<size_t>(M), 0);
    {
        std::vector<float> lv(static_cast<size_t>(M));
        for (int g = 0; g < kGroups; ++g) {
            for (long i = 0; i < M; ++i)
                lv[static_cast<size_t>(i)] = (lo_it + i)->level[g];
            for (long i = 0; i < M; ++i) {
                const float ref = medianClamped<kValidityK>(lv, i, M);
                if ((lv[static_cast<size_t>(i)] - ref) > -kDropDb)
                    valid[static_cast<size_t>(i)] |= static_cast<uint8_t>(1u << g);
            }
        }
    }
    // window rows
    std::vector<long> rows;
    for (long i = 0; i < M; ++i) {
        const double t = (lo_it + i)->t;
        if (t >= start - 0.15 && t <= end + 0.15)
            rows.push_back(i);
    }
    const long N = static_cast<long>(rows.size());
    if (N < 2) {
        reason = "too_few_packets";
        return false;
    }
    std::vector<double> t(static_cast<size_t>(N));
    for (long r = 0; r < N; ++r)
        t[static_cast<size_t>(r)] = (lo_it + rows[static_cast<size_t>(r)])->t;
    // fill_invalid + Hampel per column; result x[c][r]
    std::vector<std::vector<double>> x(kCols, std::vector<double>(static_cast<size_t>(N)));
    std::vector<double> tv, fv, med(static_cast<size_t>(N)), dev(static_cast<size_t>(N));
    for (int c = 0; c < kCols; ++c) {
        const int g = L.group[c];
        tv.clear();
        fv.clear();
        auto &col = x[static_cast<size_t>(c)];
        for (long r = 0; r < N; ++r) {
            const long i = rows[static_cast<size_t>(r)];
            col[static_cast<size_t>(r)] = (lo_it + i)->agc[c];
            if (valid[static_cast<size_t>(i)] & (1u << g)) {
                tv.push_back(t[static_cast<size_t>(r)]);
                fv.push_back(col[static_cast<size_t>(r)]);
            }
        }
        if (tv.size() < 2) {
            reason = "channel_invalid";
            return false;
        }
        if (static_cast<long>(tv.size()) != N)
            for (long r = 0; r < N; ++r)
                if (!(valid[static_cast<size_t>(rows[static_cast<size_t>(r)])] & (1u << g)))
                    col[static_cast<size_t>(r)] = interp1(t[static_cast<size_t>(r)], tv.data(), fv.data(), tv.size());
        for (long r = 0; r < N; ++r)
            med[static_cast<size_t>(r)] = medianClamped<kHampelK>(col, r, N);
        for (long r = 0; r < N; ++r)
            dev[static_cast<size_t>(r)] = std::fabs(col[static_cast<size_t>(r)] - med[static_cast<size_t>(r)]);
        for (long r = 0; r < N; ++r) {
            const double mad = medianClamped<kHampelK>(dev, r, N);
            if (dev[static_cast<size_t>(r)] > 3.0 * (1.4826 * mad + 1e-9))
                col[static_cast<size_t>(r)] = med[static_cast<size_t>(r)];
        }
    }
    // resample_uniform(t, x, 100, aa_cutoff=40)
    std::vector<double> dt(static_cast<size_t>(N - 1));
    for (long r = 0; r + 1 < N; ++r) {
        dt[static_cast<size_t>(r)] = t[static_cast<size_t>(r + 1)] - t[static_cast<size_t>(r)];
        if (dt[static_cast<size_t>(r)] <= 0) {
            reason = "non_increasing_time";
            return false;
        }
    }
    std::vector<double> sorted_dt = dt;
    std::sort(sorted_dt.begin(), sorted_dt.end());
    const size_t nd = sorted_dt.size();
    const double med_dt = nd % 2 ? sorted_dt[nd / 2] : (sorted_dt[nd / 2 - 1] + sorted_dt[nd / 2]) / 2.0;
    double rate = 1.0 / med_dt;
    std::vector<double> tt = t;
    if (rate > kFsOut * (1 + 1e-6)) {
        bool uniform = true;
        for (double d : dt)
            if (!(std::fabs(d - dt[0]) <= 1e-9 + 1e-3 * std::fabs(dt[0]))) {
                uniform = false;
                break;
            }
        if (!uniform) {
            rate = std::ceil(rate / kFsOut) * kFsOut;
            std::vector<double> th;
            arange(t.front(), t.back() + 1e-9, 1.0 / rate, th);
            for (auto &col : x) {
                std::vector<double> xh(th.size());
                for (size_t k = 0; k < th.size(); ++k)
                    xh[k] = interp1(th[k], t.data(), col.data(), t.size());
                col.swap(xh);
            }
            tt.swap(th);
        }
        const AaFilter *f = nullptr;
        for (const auto &cand : kAa)
            if (std::fabs(cand.rate - rate) < 1e-6)
                f = &cand;
        if (!f) {
            reason = "packet_rate_unsupported";
            return false;
        }
        const int padlen = static_cast<int>(std::min<size_t>(tt.size() - 1, 15));
        for (auto &col : x)
            sosfiltfilt(*f, col, padlen);
    }
    std::vector<double> grid;
    arange(tt.front(), tt.back() + 1e-9, 1.0 / kFsOut, grid);
    const long G = static_cast<long>(grid.size());
    if (G == 0) {
        reason = "empty_grid";
        return false;
    }
    // fit_length(xi, 500): centre crop or edge pad
    const long off = G >= kWinSamples ? (G - kWinSamples) / 2 : 0;
    out.assign(static_cast<size_t>(kWinSamples) * kCols, 0.0f);
    for (long r = 0; r < kWinSamples; ++r) {
        const long src = std::min(off + r, G - 1);
        for (int c = 0; c < kCols; ++c)
            out[static_cast<size_t>(r * kCols + c)] =
                static_cast<float>(interp1(grid[static_cast<size_t>(src)], tt.data(), x[static_cast<size_t>(c)].data(), tt.size()));
    }
    return true;
}

}  // namespace fall
