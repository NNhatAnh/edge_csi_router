#include "fall/stream_frontend.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace fall {
namespace {
constexpr int kValidityHalf = 4;   // 9-packet centered median
constexpr int kHampelHalf = 3;     // 7-packet centered windows
constexpr double kHampelT = 3.0;
constexpr double kGlitchDropDb = 10.0;
constexpr double kMaxFillWaitS = 0.5;

// ULTRA_FLAT_SPEC from Phat_hien_te_nga/src/model_dual_and.py (verified on channel 44).
const std::vector<int> kSpec0 = {108, 160, 161, 162, 163, 165};
const std::vector<int> kSpec1 = {112, 159, 160, 161, 162, 163, 164, 165, 166, 182, 184, 187, 188,
                                 193, 194, 195, 196, 197, 198, 199, 200, 201, 202, 203, 204, 205,
                                 206, 207, 208, 209, 210};
const std::vector<int> kSpec2 = {135, 136, 137, 162, 207};

inline double dbOf(float a) {
    // Python: 20*log10(max(|amp|, 1e-12)) evaluated in float32, then promoted to float64.
    const float v = 20.0f * std::log10(std::max(std::fabs(a), 1e-12f));
    return static_cast<double>(v);
}

template <size_t N>
double medianOf(std::array<double, N> v) {
    if (N % 2 == 1) {
        std::nth_element(v.begin(), v.begin() + N / 2, v.end());
        return v[N / 2];
    }
    std::sort(v.begin(), v.end());
    return 0.5 * (v[N / 2 - 1] + v[N / 2]);
}
}  // namespace

const ColumnLayout &ultraFlatLayout() {
    static const ColumnLayout layout = [] {
        ColumnLayout l;
        const int block_order[4] = {0, 1, 3, 2};  // TONES_NO_DC order of io_router.py
        int k = 0;
        for (int c = 0; c < 3; ++c) {
            const std::vector<int> &spec = c == 0 ? kSpec0 : (c == 1 ? kSpec1 : kSpec2);
            for (int b : block_order) {
                for (int t = b * 53; t < (b + 1) * 53; ++t) {
                    if (t % 53 == 26)
                        continue;
                    if (std::find(spec.begin(), spec.end(), t) == spec.end())
                        continue;
                    l.chain[k] = c;
                    l.tone[k] = t;
                    l.group[k] = c * 2 + (t / 53 - 2);
                    ++k;
                }
            }
        }
        return l;
    }();
    return layout;
}

StreamFrontend::StreamFrontend(double buffer_s, double segment_break_s)
    : capacity_(static_cast<size_t>(std::lround(buffer_s * kFs))), segment_break_s_(segment_break_s) {
    reset();
}

void StreamFrontend::reset() {
    out_t_.clear();
    out_x_.clear();
    out_seg_.clear();
    segment_id_ = -1;
    packets_in_ = packets_dropped_ = fill_timeouts_ = 0;
    has_last_t_ = false;
    newSegment();
}

void StreamFrontend::newSegment() {
    ++segment_id_;
    s1_.clear();
    s1_hist_.clear();
    has_first_levels_ = false;
    s2_.clear();
    for (auto &lv : last_valid_)
        lv = LastValid{};
    s3_t_.clear();
    s3_x_.clear();
    s3_med_.clear();
    s3_done_ = s3_base_ = 0;
    has_grid_ = false;
    grid_k_ = 0;
    has_prev_ = false;
}

void StreamFrontend::push(double t, const Amp &amp) {
    if (!std::isfinite(t)) {
        ++packets_dropped_;
        return;
    }
    if (has_last_t_) {
        if (t <= last_t_) {
            ++packets_dropped_;
            return;
        }
        if (t - last_t_ > segment_break_s_) {
            flush();
            newSegment();
        }
    }
    has_last_t_ = true;
    last_t_ = t;
    ++packets_in_;

    const ColumnLayout &L = ultraFlatLayout();
    Rec1 rec;
    rec.t = t;
    std::array<double, kGroups> mu{};
    for (int c = 0; c < 3; ++c) {
        for (int bi = 0; bi < 2; ++bi) {
            const int b = bi + 2;
            const int g = c * 2 + bi;
            std::array<double, 52> db{};
            int k = 0;
            bool finite = true;
            for (int tn = b * 53; tn < (b + 1) * 53; ++tn) {
                const float a = amp[c][tn];
                if (!std::isfinite(a))
                    finite = false;
                if (tn % 53 == 26)
                    continue;
                db[k++] = dbOf(a);
            }
            double sum = 0.0;
            for (double v : db)
                sum += v;
            mu[g] = sum / 52.0;
            rec.levels[g] = medianOf(db);
            rec.finite[g] = finite;
        }
    }
    for (int i = 0; i < kCols; ++i)
        rec.cols[i] = dbOf(amp[L.chain[i]][L.tone[i]]) - mu[L.group[i]];
    if (!has_first_levels_) {
        first_levels_ = rec.levels;
        has_first_levels_ = true;
    }
    s1_.push_back(rec);
    drainS1(false);
}

void StreamFrontend::flush() {
    drainS1(true);
    drainS2(true);
    drainS3(true);
}

// ---------------------------------------------------------------- stage 1: group validity
void StreamFrontend::drainS1(bool final) {
    while (!s1_.empty()) {
        if (!final && static_cast<int>(s1_.size()) <= kValidityHalf)
            return;
        const Rec1 rec = s1_.front();
        std::array<std::array<double, kGroups>, 2 * kValidityHalf + 1> win{};
        int w = 0;
        const int have_left = static_cast<int>(s1_hist_.size());
        for (int i = 0; i < kValidityHalf - have_left; ++i)
            win[w++] = first_levels_;
        for (const auto &lv : s1_hist_)
            win[w++] = lv;
        win[w++] = rec.levels;
        for (int i = 1; i <= kValidityHalf; ++i) {
            const size_t idx = std::min<size_t>(static_cast<size_t>(i), s1_.size() - 1);
            win[w++] = s1_[idx].levels;
        }
        Rec2 r2;
        r2.t = rec.t;
        r2.cols = rec.cols;
        r2.valid = 0;
        for (int g = 0; g < kGroups; ++g) {
            std::array<double, 2 * kValidityHalf + 1> v{};
            for (int i = 0; i < 2 * kValidityHalf + 1; ++i)
                v[i] = win[i][g];
            const double ref = medianOf(v);
            if (rec.finite[g] && (rec.levels[g] - ref) > -kGlitchDropDb)
                r2.valid |= static_cast<uint8_t>(1u << g);
        }
        r2.pending = static_cast<uint8_t>(~r2.valid & 0x3F);
        s1_hist_.push_back(rec.levels);
        while (static_cast<int>(s1_hist_.size()) > kValidityHalf)
            s1_hist_.pop_front();
        s1_.pop_front();
        s2_.push_back(r2);
        onValid(s2_.back());
        drainS2(false);
    }
}

// ---------------------------------------------------------------- stage 2: fill_invalid
void StreamFrontend::onValid(Rec2 &rec) {
    const ColumnLayout &L = ultraFlatLayout();
    for (int g = 0; g < kGroups; ++g) {
        if (!(rec.valid & (1u << g)))
            continue;
        LastValid &lv = last_valid_[g];
        for (Rec2 &prev : s2_) {
            if (&prev == &rec || !(prev.pending & (1u << g)))
                continue;
            for (int i = 0; i < kCols; ++i) {
                if (L.group[i] != g)
                    continue;
                if (!lv.has) {
                    prev.cols[i] = rec.cols[i];
                } else {
                    const double w = (prev.t - lv.t) / std::max(rec.t - lv.t, 1e-12);
                    prev.cols[i] = (1.0 - w) * lv.vals[i] + w * rec.cols[i];
                }
            }
            prev.pending = static_cast<uint8_t>(prev.pending & ~(1u << g));
        }
        lv.has = true;
        lv.t = rec.t;
        for (int i = 0; i < kCols; ++i)
            if (L.group[i] == g)
                lv.vals[i] = rec.cols[i];
    }
}

void StreamFrontend::drainS2(bool final) {
    const ColumnLayout &L = ultraFlatLayout();
    while (!s2_.empty()) {
        Rec2 &rec = s2_.front();
        if (rec.pending) {
            const bool waited = (s2_.back().t - rec.t) >= kMaxFillWaitS;
            if (!(final || waited))
                return;
            for (int g = 0; g < kGroups; ++g) {
                if (!(rec.pending & (1u << g)))
                    continue;
                const LastValid &lv = last_valid_[g];
                if (lv.has || final) {
                    for (int i = 0; i < kCols; ++i)
                        if (L.group[i] == g)
                            rec.cols[i] = lv.has ? lv.vals[i] : std::numeric_limits<double>::quiet_NaN();
                    rec.pending = static_cast<uint8_t>(rec.pending & ~(1u << g));
                } else {
                    return;
                }
            }
            if (!final)
                ++fill_timeouts_;
        }
        s3_t_.push_back(rec.t);
        s3_x_.push_back(rec.cols);
        s2_.pop_front();
        drainS3(false);
    }
}

// ---------------------------------------------------------------- stage 3: Hampel (scipy semantics)
const Row &StreamFrontend::x3(long i) const {
    const long n_abs = s3_base_ + static_cast<long>(s3_x_.size());
    i = std::min(std::max(i, 0L), n_abs - 1);
    const long rel = std::max(i - s3_base_, 0L);
    return s3_x_[static_cast<size_t>(rel)];
}

const Row &StreamFrontend::med3(long j) {
    const long n_abs = s3_base_ + static_cast<long>(s3_x_.size());
    j = std::min(std::max(j, 0L), n_abs - 1);
    const long rel = j - s3_base_;
    while (static_cast<long>(s3_med_.size()) <= rel) {
        const long k = s3_base_ + static_cast<long>(s3_med_.size());
        Row m{};
        for (int c = 0; c < kCols; ++c) {
            std::array<double, 2 * kHampelHalf + 1> v{};
            for (int d = -kHampelHalf; d <= kHampelHalf; ++d)
                v[d + kHampelHalf] = x3(k + d)[c];
            m[c] = medianOf(v);
        }
        s3_med_.push_back(m);
    }
    return s3_med_[static_cast<size_t>(rel)];
}

void StreamFrontend::drainS3(bool final) {
    while (true) {
        const long n_abs = s3_base_ + static_cast<long>(s3_x_.size());
        if (s3_done_ >= n_abs)
            return;
        const long i = s3_done_;
        if (!final && i + 2 * kHampelHalf >= n_abs)
            return;
        const Row med_i = med3(i);
        std::array<Row, 2 * kHampelHalf + 1> dev{};
        for (int d = -kHampelHalf; d <= kHampelHalf; ++d) {
            const Row &xj = x3(i + d);
            const Row &mj = med3(i + d);
            for (int c = 0; c < kCols; ++c)
                dev[d + kHampelHalf][c] = std::fabs(xj[c] - mj[c]);
        }
        const Row x_i = x3(i);
        Row y{};
        for (int c = 0; c < kCols; ++c) {
            std::array<double, 2 * kHampelHalf + 1> v{};
            for (int k = 0; k < 2 * kHampelHalf + 1; ++k)
                v[k] = dev[k][c];
            const double mad = medianOf(v);
            y[c] = std::fabs(x_i[c] - med_i[c]) > kHampelT * (1.4826 * mad + 1e-9) ? med_i[c] : x_i[c];
        }
        emitSample(s3_t_[static_cast<size_t>(i - s3_base_)], y);
        ++s3_done_;
        // keep 2 * kHampelHalf samples of left context
        const long drop = (s3_done_ - 2 * kHampelHalf - 1) - s3_base_;
        if (drop > 64 && static_cast<long>(s3_med_.size()) > drop) {
            s3_t_.erase(s3_t_.begin(), s3_t_.begin() + drop);
            s3_x_.erase(s3_x_.begin(), s3_x_.begin() + drop);
            s3_med_.erase(s3_med_.begin(), s3_med_.begin() + drop);
            s3_base_ += drop;
        }
    }
}

// ---------------------------------------------------------------- stage 4: resample to 100 Hz
void StreamFrontend::emitSample(double t, const Row &x) {
    if (!has_grid_) {
        has_grid_ = true;
        grid_t0_ = t;
    }
    if (has_prev_) {
        while (true) {
            const double g = grid_t0_ + static_cast<double>(grid_k_) / kFs;
            if (g > t + 1e-9)
                break;
            const double w = g > prev_t_ ? (g - prev_t_) / std::max(t - prev_t_, 1e-12) : 0.0;
            Row r{};
            for (int c = 0; c < kCols; ++c)
                r[c] = (1.0 - w) * prev_x_[c] + w * x[c];
            out(g, r);
            ++grid_k_;
        }
    } else {
        out(t, x);
        grid_k_ = 1;
    }
    has_prev_ = true;
    prev_t_ = t;
    prev_x_ = x;
}

void StreamFrontend::out(double g, const Row &x) {
    std::array<float, kCols> f{};
    for (int c = 0; c < kCols; ++c)
        f[c] = static_cast<float>(x[c]);
    out_t_.push_back(g);
    out_x_.push_back(f);
    out_seg_.push_back(segment_id_);
    while (out_t_.size() > capacity_) {
        out_t_.pop_front();
        out_x_.pop_front();
        out_seg_.pop_front();
    }
}

bool StreamFrontend::window(double end_t, int n, std::vector<float> &dst) const {
    if (out_t_.empty() || n <= 0)
        return false;
    const auto it = std::upper_bound(out_t_.begin(), out_t_.end(), end_t + 1e-9);
    const long hi = static_cast<long>(it - out_t_.begin());
    if (hi < n || end_t - out_t_[static_cast<size_t>(hi - 1)] > 1.5 / kFs)
        return false;
    if (out_seg_[static_cast<size_t>(hi - n)] != out_seg_[static_cast<size_t>(hi - 1)])
        return false;
    dst.resize(static_cast<size_t>(n) * kCols);
    for (long r = 0; r < n; ++r) {
        const auto &row = out_x_[static_cast<size_t>(hi - n + r)];
        std::copy(row.begin(), row.end(), dst.begin() + r * kCols);
    }
    return true;
}

bool StreamFrontend::latest(double &t) const {
    if (out_t_.empty())
        return false;
    t = out_t_.back();
    return true;
}

size_t StreamFrontend::samplesSince(double after_t, std::vector<double> &ts, std::vector<Row> &xs,
                                    std::vector<int> &segs) const {
    ts.clear();
    xs.clear();
    segs.clear();
    auto it = std::upper_bound(out_t_.begin(), out_t_.end(), after_t + 1e-9);
    for (size_t i = static_cast<size_t>(it - out_t_.begin()); i < out_t_.size(); ++i) {
        ts.push_back(out_t_[i]);
        Row r{};
        for (int c = 0; c < kCols; ++c)
            r[c] = out_x_[i][c];
        xs.push_back(r);
        segs.push_back(out_seg_[i]);
    }
    return ts.size();
}

}  // namespace fall
