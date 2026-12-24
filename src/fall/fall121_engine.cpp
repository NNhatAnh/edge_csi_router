#include "fall/fall121_engine.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace fall {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr int kFreqMin = 3;
constexpr int kFreqMax = 49;
constexpr int kNumFreq = kFreqMax - kFreqMin + 1;  // 47 bins (3..49 Hz)

struct DftTable {
    float cos_w[kNumFreq][Fall121Engine::kWin];
    float sin_w[kNumFreq][Fall121Engine::kWin];

    DftTable() {
        for (int t = 0; t < Fall121Engine::kWin; ++t) {
            const double hann = 0.5 * (1.0 - std::cos(2.0 * kPi * static_cast<double>(t + 1) / 51.0));
            for (int f = 0; f < kNumFreq; ++f) {
                const int k = kFreqMin + f;
                const double ang = 2.0 * kPi * static_cast<double>(k * t) / 100.0;
                cos_w[f][t] = static_cast<float>(hann * std::cos(ang));
                sin_w[f][t] = static_cast<float>(hann * std::sin(ang));
            }
        }
    }
};

const DftTable &dftTable() {
    static const DftTable tbl;
    return tbl;
}

class BinReader {
  public:
    explicit BinReader(std::vector<char> buf) : buf_(std::move(buf)) {}

    template <typename T> T get() {
        need(sizeof(T));
        T v;
        std::memcpy(&v, buf_.data() + pos_, sizeof(T));
        pos_ += sizeof(T);
        return v;
    }

    std::string str(size_t n) {
        need(n);
        std::string s(buf_.data() + pos_, n);
        pos_ += n;
        return s;
    }

    void floats(float *dst, size_t n) {
        need(n * 4);
        std::memcpy(dst, buf_.data() + pos_, n * 4);
        pos_ += n * 4;
    }

    bool atEnd() const { return pos_ == buf_.size(); }

  private:
    void need(size_t n) const {
        if (pos_ + n > buf_.size())
            throw std::runtime_error("truncated Fall 1.2.1 model file");
    }

    std::vector<char> buf_;
    size_t pos_ = 0;
};

void conv1dRelu(const float *in, int ci_n, int len, const std::vector<float> &w, const std::vector<float> &b,
                int co_n, int k_size, std::vector<float> &out) {
    const int pad = k_size / 2;
    out.assign(static_cast<size_t>(co_n * len), 0.0f);
    for (int o = 0; o < co_n; ++o) {
        const float bias = b[static_cast<size_t>(o)];
        float *dst = &out[static_cast<size_t>(o * len)];
        for (int t = 0; t < len; ++t) {
            float acc = bias;
            for (int ci = 0; ci < ci_n; ++ci) {
                const float *src = &in[static_cast<size_t>(ci * len)];
                const float *kern = &w[static_cast<size_t>((o * ci_n + ci) * k_size)];
                for (int k = 0; k < k_size; ++k) {
                    const int s = t + k - pad;
                    if (s >= 0 && s < len)
                        acc += kern[k] * src[s];
                }
            }
            dst[t] = acc > 0.0f ? acc : 0.0f;
        }
    }
}

void maxPool1d(const std::vector<float> &in, int ch, int len, int k_pool, std::vector<float> &out, int &out_len) {
    out_len = len / k_pool;
    out.resize(static_cast<size_t>(ch * out_len));
    for (int c = 0; c < ch; ++c) {
        const float *src = &in[static_cast<size_t>(c * len)];
        float *dst = &out[static_cast<size_t>(c * out_len)];
        for (int i = 0; i < out_len; ++i) {
            float m = src[i * k_pool];
            for (int j = 1; j < k_pool; ++j)
                m = std::max(m, src[i * k_pool + j]);
            dst[i] = m;
        }
    }
}

}  // namespace

bool Fall121Model::load(const std::string &path, std::string &error) {
    seeds_.clear();
    try {
        std::ifstream f(path, std::ios::binary);
        if (!f)
            throw std::runtime_error("cannot open " + path);
        std::vector<char> buf((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        BinReader r(std::move(buf));
        if (r.str(4) != "F121")
            throw std::runtime_error("bad magic (expected F121)");
        const uint32_t version = r.get<uint32_t>();
        const uint32_t n_seeds = r.get<uint32_t>();
        if (version != 1 || n_seeds == 0 || n_seeds > 16)
            throw std::runtime_error("unsupported Fall 1.2.1 header");
        limit_ = r.get<float>();

        seeds_.resize(n_seeds);
        for (auto &s : seeds_) {
            s.c1_out = static_cast<int>(r.get<uint32_t>());
            s.c1_in = static_cast<int>(r.get<uint32_t>());
            s.c1_k = static_cast<int>(r.get<uint32_t>());
            if (s.c1_in != kChannels || s.c1_out <= 0 || s.c1_k <= 0 || (s.c1_k % 2) == 0)
                throw std::runtime_error("unexpected conv1 shape");
            s.c1_w.resize(static_cast<size_t>(s.c1_out * s.c1_in * s.c1_k));
            s.c1_b.resize(static_cast<size_t>(s.c1_out));
            r.floats(s.c1_w.data(), s.c1_w.size());
            r.floats(s.c1_b.data(), s.c1_b.size());

            s.c2_out = static_cast<int>(r.get<uint32_t>());
            s.c2_in = static_cast<int>(r.get<uint32_t>());
            s.c2_k = static_cast<int>(r.get<uint32_t>());
            if (s.c2_in != s.c1_out || s.c2_out <= 0 || s.c2_k <= 0 || (s.c2_k % 2) == 0)
                throw std::runtime_error("unexpected conv2 shape");
            s.c2_w.resize(static_cast<size_t>(s.c2_out * s.c2_in * s.c2_k));
            s.c2_b.resize(static_cast<size_t>(s.c2_out));
            r.floats(s.c2_w.data(), s.c2_w.size());
            r.floats(s.c2_b.data(), s.c2_b.size());

            s.fc_out = static_cast<int>(r.get<uint32_t>());
            s.fc_in = static_cast<int>(r.get<uint32_t>());
            const int expected_fc_in = s.c2_out * ((kSeqLen / 5) / 2);
            if (s.fc_out != 1 || s.fc_in != expected_fc_in)
                throw std::runtime_error("unexpected linear shape");
            s.fc_w.resize(static_cast<size_t>(s.fc_out * s.fc_in));
            s.fc_b.resize(static_cast<size_t>(s.fc_out));
            r.floats(s.fc_w.data(), s.fc_w.size());
            r.floats(s.fc_b.data(), s.fc_b.size());
        }
        if (!r.atEnd())
            throw std::runtime_error("trailing bytes in Fall 1.2.1 model file");
    } catch (const std::exception &e) {
        seeds_.clear();
        error = e.what();
        return false;
    }
    return true;
}

float Fall121Model::infer(const std::array<float, kChannels * kSeqLen> &u) const {
    if (seeds_.empty())
        return 0.0f;
    std::vector<float> a, b;
    double sum = 0.0;
    for (const auto &s : seeds_) {
        conv1dRelu(u.data(), s.c1_in, kSeqLen, s.c1_w, s.c1_b, s.c1_out, s.c1_k, a);
        int l1 = 0;
        maxPool1d(a, s.c1_out, kSeqLen, 5, b, l1);
        conv1dRelu(b.data(), s.c2_in, l1, s.c2_w, s.c2_b, s.c2_out, s.c2_k, a);
        int l2 = 0;
        maxPool1d(a, s.c2_out, l1, 2, b, l2);
        double logit = s.fc_b[0];
        for (int i = 0; i < s.fc_in; ++i)
            logit += static_cast<double>(b[static_cast<size_t>(i)]) * s.fc_w[static_cast<size_t>(i)];
        sum += logit;
    }
    return static_cast<float>(sum / static_cast<double>(seeds_.size()));
}

void Fall121Engine::resetAll() {
    has_last_ = false;
    last_t_ = 0.0;
    quiet_until_ = -1e30;
    resetBuffer();
}

void Fall121Engine::resetBuffer() {
    for (auto &r : rows_)
        r.fill(0.0f);
    ok_.fill(false);
    n_ = 0;
    fr_.clear();
    first_ = 0;
    peaks_.clear();
}

void Fall121Engine::push(double t, const std::array<float, kCols> &row, std::vector<Decision> &out) {
    if (has_last_) {
        const double hole = t - last_t_;
        if (hole <= 0.0 || hole > kMaxHoleS) {
            if (hole <= 0.0)
                quiet_until_ = -1e30;
            else
                quiet_until_ = quiet_until_ - static_cast<double>(n_ - 1) * 0.01 - hole;
            resetBuffer();
        } else {
            const long fill = std::lround(hole * 100.0) - 1;
            const auto prev = rows_[kWin - 1];
            for (long i = 0; i < fill; ++i)
                pushRow(prev, false, last_t_ + static_cast<double>(i + 1) * 0.01, out);
        }
    }
    last_t_ = t;
    has_last_ = true;
    pushRow(row, true, t, out);
}

void Fall121Engine::pushRow(const std::array<float, kCols> &row, bool ok, double router_t,
                            std::vector<Decision> &out) {
    for (int i = 0; i < kWin - 1; ++i) {
        rows_[i] = rows_[i + 1];
        ok_[i] = ok_[i + 1];
    }
    rows_[kWin - 1] = row;
    ok_[kWin - 1] = ok;
    ++n_;

    if (n_ < kWin || (n_ - kWin) % kHop != 0)
        return;

    Frame f = computeFrame();
    f.router_t = router_t - 0.25;  // frame-center time aligned with router clock
    fr_.push_back(f);

    const int k = static_cast<int>(fr_.size()) - 2;
    if (k >= 0) {
        if (std::isfinite(fr_[k].E)) {
            double s = 0.0;
            int cnt = 0;
            for (int j = std::max(0, k - 1); j <= std::min(static_cast<int>(fr_.size()) - 1, k + 1); ++j) {
                if (std::isfinite(fr_[j].E)) {
                    s += fr_[j].E;
                    ++cnt;
                }
            }
            fr_[k].Es = cnt > 0 ? static_cast<float>(s / cnt) : NAN;
        }
        step(first_ + k, router_t, out);
    }

    if (fr_.size() > 400) {
        fr_.erase(fr_.begin(), fr_.begin() + 100);
        first_ += 100;
    }
}

Fall121Engine::Frame Fall121Engine::computeFrame() const {
    const auto &tbl = dftTable();
    int ok_cnt = 0;
    for (bool b : ok_)
        if (b)
            ++ok_cnt;

    std::array<double, kNumFreq> P{};
    std::array<float, kWin> centered{};
    for (int c = 0; c < kCols; ++c) {
        double mean = 0.0;
        for (int t = 0; t < kWin; ++t)
            mean += rows_[t][c];
        mean /= static_cast<double>(kWin);
        for (int t = 0; t < kWin; ++t)
            centered[t] = rows_[t][c] - static_cast<float>(mean);

        for (int f = 0; f < kNumFreq; ++f) {
            double re = 0.0, im = 0.0;
            for (int t = 0; t < kWin; ++t) {
                re += static_cast<double>(centered[t]) * tbl.cos_w[f][t];
                im -= static_cast<double>(centered[t]) * tbl.sin_w[f][t];
            }
            P[f] += re * re + im * im;
        }
    }
    for (int f = 0; f < kNumFreq; ++f)
        P[f] /= static_cast<double>(kCols);

    double fl = 0.0;
    for (int k = 41; k <= 49; ++k)
        fl += P[k - kFreqMin];
    fl /= 9.0;

    double b_slow = 0.0, b_mid = 0.0, b_fast = 0.0, c0 = 0.0, c1 = 0.0;
    for (int k = 3; k <= 40; ++k) {
        const double q = P[k - kFreqMin] - fl;
        if (k < 12)
            b_slow += q;
        else if (k < 24)
            b_mid += q;
        else
            b_fast += q;
        if (k < 24) {
            c0 += q * static_cast<double>(k);
            c1 += q;
        }
    }

    Frame out;
    out.good = (ok_cnt >= kMinRows);
    const double e_raw = b_slow + b_mid + b_fast;
    out.cent0 = static_cast<float>(c0);
    out.cent1 = static_cast<float>(c1);
    out.mid = static_cast<float>(b_mid);
    if (out.good) {
        const double e_pos = std::max(e_raw, 0.0);
        out.E = static_cast<float>(e_pos);
        out.snr = static_cast<float>(e_pos / (fl * 38.0 + 1e-12));
    } else {
        out.E = NAN;
        out.snr = NAN;
    }
    out.Es = NAN;
    return out;
}

float Fall121Engine::frameEsOrNeg1(int frame_idx) const {
    const int idx = frame_idx - first_;
    if (idx < 0 || idx >= static_cast<int>(fr_.size()))
        return -1.0f;
    const Frame &f = fr_[idx];
    return (f.good && std::isfinite(f.Es)) ? f.Es : -1.0f;
}

void Fall121Engine::step(int k, double eval_router_t, std::vector<Decision> &out) {
    const int p = k - kNms;
    if (p >= 0 && p >= first_) {
        const Frame &qf = fr_[p - first_];
        const float e = (qf.good && std::isfinite(qf.Es)) ? qf.Es : -1.0f;
        if (e > 0.0f && qf.snr >= kSnrMin) {
            float mx = -1.0f;
            for (int j = std::max(p - kNms, first_); j <= k; ++j)
                mx = std::max(mx, frameEsOrNeg1(j));
            if (e >= mx)
                peaks_.push_back(p);
        }
    }

    const float blank0 = std::log(kLow) / 2.0f + 0.8f;
    while (!peaks_.empty() && peaks_.front() + Fall121Model::kAfter <= k) {
        const int pk_idx = peaks_.front();
        peaks_.pop_front();
        const double peak_local_t = 0.25 + static_cast<double>(pk_idx) * 0.05;
        const int lo = pk_idx - Fall121Model::kBefore;
        const int hi = pk_idx + Fall121Model::kAfter;

        Decision d;
        d.frame_idx = pk_idx;
        d.peak_local_t = peak_local_t;
        d.eval_router_t = eval_router_t;
        if (pk_idx >= first_ && pk_idx - first_ < static_cast<int>(fr_.size())) {
            d.snr = fr_[pk_idx - first_].snr;
            d.peak_router_t = fr_[pk_idx - first_].router_t;
        } else {
            d.peak_router_t = eval_router_t - 5.0;
        }

        bool ready = (pk_idx >= Fall121Model::kBefore) && (lo >= first_) &&
                     (hi - first_ < static_cast<int>(fr_.size()));
        if (ready) {
            for (int idx = lo; idx <= hi; ++idx) {
                const Frame &w = fr_[idx - first_];
                if (!w.good || !std::isfinite(w.Es)) {
                    ready = false;
                    break;
                }
            }
        }

        if (ready && model_ && model_->loaded()) {
            const float pk_es = fr_[pk_idx - first_].Es;
            std::array<float, Fall121Model::kChannels * Fall121Model::kSeqLen> u{};
            for (int i = 0; i < Fall121Model::kSeqLen; ++i) {
                const Frame &w = fr_[lo + i - first_];
                if (w.Es < kLow * pk_es) {
                    u[0 * Fall121Model::kSeqLen + i] = blank0;
                    u[1 * Fall121Model::kSeqLen + i] = 0.0f;
                    u[2 * Fall121Model::kSeqLen + i] = 0.3f;
                    u[3 * Fall121Model::kSeqLen + i] = 0.2f;
                } else {
                    const bool ok = (w.snr >= 1.0f) && (w.cent1 > 0.0f);
                    const float denom = ok ? w.cent1 : 1.0f;
                    const float e_pos = (w.E > 0.0f) ? w.E : 1.0f;
                    const float ratio = std::min(2.0f, std::max(0.03f, w.Es / pk_es));
                    u[0 * Fall121Model::kSeqLen + i] = std::log(ratio) / 2.0f + 0.8f;
                    u[1 * Fall121Model::kSeqLen + i] =
                        ok ? (std::min(24.0f, std::max(3.0f, w.cent0 / denom)) - 10.0f) / 5.0f : 0.0f;
                    u[2 * Fall121Model::kSeqLen + i] =
                        ok ? std::min(1.0f, std::max(0.0f, w.mid / denom)) : 0.3f;
                    u[3 * Fall121Model::kSeqLen + i] =
                        ok ? std::min(1.0f, std::max(0.0f, 1.0f - w.cent1 / e_pos)) : 0.2f;
                }
            }
            const auto t0 = std::chrono::steady_clock::now();
            d.score = model_->infer(u);
            d.infer_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            d.valid = true;
            d.hit = (d.score >= model_->limit());
            d.alarm = d.hit && (peak_local_t - quiet_until_ > 1e-9);
            if (d.alarm)
                quiet_until_ = peak_local_t + kSilentS;
        }
        out.push_back(d);
    }
}

}  // namespace fall
