#include "fall/defall_model.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace fall {
namespace {
constexpr float kBnEps = 1e-5f;
constexpr int kGruH = 48;

class Reader {
  public:
    explicit Reader(std::vector<char> buf) : buf_(std::move(buf)) {}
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
    void doubles(double *dst, size_t n) {
        need(n * 8);
        std::memcpy(dst, buf_.data() + pos_, n * 8);
        pos_ += n * 8;
    }
    bool atEnd() const { return pos_ == buf_.size(); }

  private:
    void need(size_t n) const {
        if (pos_ + n > buf_.size())
            throw std::runtime_error("truncated model file");
    }
    std::vector<char> buf_;
    size_t pos_ = 0;
};

inline float silu(float x) { return x / (1.0f + std::exp(-x)); }
inline float sigm(float x) { return 1.0f / (1.0f + std::exp(-x)); }

// x: C x L (channel-major). BatchNorm in eval mode.
void batchNorm(std::vector<float> &x, int C, int L, const Tensor &g, const Tensor &b, const Tensor &rm,
               const Tensor &rv) {
    for (int c = 0; c < C; ++c) {
        const float s = g.data[c] / std::sqrt(rv.data[c] + kBnEps);
        const float o = b.data[c] - rm.data[c] * s;
        for (int i = 0; i < L; ++i)
            x[c * L + i] = x[c * L + i] * s + o;
    }
}

void siluInplace(std::vector<float> &x) {
    for (float &v : x)
        v = silu(v);
}

// 3x3 conv, stride 1, padding 1, no bias. in: Ci x H x W -> out: Co x H x W
void conv3x3(const std::vector<float> &in, int Ci, int H, int W, const Tensor &wt, std::vector<float> &out) {
    const int Co = wt.dims[0];
    out.assign(static_cast<size_t>(Co * H * W), 0.0f);
    for (int o = 0; o < Co; ++o) {
        float *dst = &out[static_cast<size_t>(o * H * W)];
        for (int ci = 0; ci < Ci; ++ci) {
            const float *src = &in[static_cast<size_t>(ci * H * W)];
            const float *k = &wt.data[static_cast<size_t>((o * Ci + ci) * 9)];
            for (int y = 0; y < H; ++y) {
                for (int dy = -1; dy <= 1; ++dy) {
                    const int yy = y + dy;
                    if (yy < 0 || yy >= H)
                        continue;
                    const float *srow = src + yy * W;
                    float *drow = dst + y * W;
                    for (int dx = -1; dx <= 1; ++dx) {
                        const float kv = k[(dy + 1) * 3 + (dx + 1)];
                        const int x0 = std::max(0, -dx), x1 = std::min(W, W - dx);
                        for (int x = x0; x < x1; ++x)
                            drow[x] += kv * srow[x + dx];
                    }
                }
            }
        }
    }
}

void maxPool(const std::vector<float> &in, int C, int H, int W, int kh, int kw, std::vector<float> &out) {
    const int Ho = H / kh, Wo = W / kw;
    out.assign(static_cast<size_t>(C * Ho * Wo), 0.0f);
    for (int c = 0; c < C; ++c)
        for (int y = 0; y < Ho; ++y)
            for (int x = 0; x < Wo; ++x) {
                float m = -INFINITY;
                for (int i = 0; i < kh; ++i)
                    for (int j = 0; j < kw; ++j)
                        m = std::max(m, in[static_cast<size_t>((c * H + y * kh + i) * W + x * kw + j)]);
                out[static_cast<size_t>((c * Ho + y) * Wo + x)] = m;
            }
}

// 1D conv, kernel K, padding K/2, given stride, no bias. in: Ci x L -> out: Co x Lo
void conv1d(const std::vector<float> &in, int Ci, int L, const Tensor &wt, int stride, std::vector<float> &out,
            int &Lo) {
    const int Co = wt.dims[0], K = wt.dims[2], pad = K / 2;
    Lo = (L + 2 * pad - K) / stride + 1;
    out.assign(static_cast<size_t>(Co * Lo), 0.0f);
    for (int o = 0; o < Co; ++o)
        for (int t = 0; t < Lo; ++t) {
            float acc = 0.0f;
            for (int ci = 0; ci < Ci; ++ci)
                for (int k = 0; k < K; ++k) {
                    const int src = t * stride + k - pad;
                    if (src >= 0 && src < L)
                        acc += wt.data[static_cast<size_t>((o * Ci + ci) * K + k)] * in[static_cast<size_t>(ci * L + src)];
                }
            out[static_cast<size_t>(o * Lo + t)] = acc;
        }
}

void linear(const float *x, int in, const Tensor &W, const Tensor *b, float *y) {
    const int out = W.dims[0];
    for (int o = 0; o < out; ++o) {
        float acc = b ? b->data[o] : 0.0f;
        const float *row = &W.data[static_cast<size_t>(o * in)];
        for (int i = 0; i < in; ++i)
            acc += row[i] * x[i];
        y[o] = acc;
    }
}

// One GRU direction over seq (T x In). Writes h_t into out (T x 96) at column offset `off`.
void gruDir(const std::vector<float> &seq, int T, int In, const Tensor &Wih, const Tensor &Whh, const Tensor &bih,
            const Tensor &bhh, bool reverse, std::vector<float> &out, int off) {
    std::array<float, kGruH> h{};
    std::array<float, 3 * kGruH> gi{}, gh{};
    for (int s = 0; s < T; ++s) {
        const int t = reverse ? T - 1 - s : s;
        linear(&seq[static_cast<size_t>(t * In)], In, Wih, &bih, gi.data());
        linear(h.data(), kGruH, Whh, &bhh, gh.data());
        for (int j = 0; j < kGruH; ++j) {
            const float r = sigm(gi[j] + gh[j]);
            const float z = sigm(gi[kGruH + j] + gh[kGruH + j]);
            const float n = std::tanh(gi[2 * kGruH + j] + r * gh[2 * kGruH + j]);
            h[j] = (1.0f - z) * n + z * h[j];
        }
        std::copy(h.begin(), h.end(), out.begin() + t * 2 * kGruH + off);
    }
}
}  // namespace

bool DeFallModel::load(const std::string &path, std::string &error) {
    models_.clear();
    templates_.clear();
    try {
        std::ifstream f(path, std::ios::binary);
        if (!f)
            throw std::runtime_error("cannot open " + path);
        std::vector<char> buf((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        Reader r(std::move(buf));
        if (r.str(4) != "DFN1")
            throw std::runtime_error("bad magic");
        const uint32_t version = r.get<uint32_t>();
        const uint32_t n_models = r.get<uint32_t>();
        scalar_dim_ = static_cast<int>(r.get<uint32_t>());
        if ((version != 1 && version != 2) || n_models == 0 || n_models > 8 || scalar_dim_ != kScalarDim)
            throw std::runtime_error("unsupported model header");
        model_version_ = version;
        cfg_.tau = r.get<float>();
        cfg_.refractory_s = r.get<float>();
        cfg_.gate_coh_db = r.get<float>();
        cfg_.stream_break_s = r.get<float>();
        cfg_.rule_m = static_cast<int>(r.get<uint32_t>());
        cfg_.rule_n = static_cast<int>(r.get<uint32_t>());
        carrier_hz_ = (version == 2) ? static_cast<double>(r.get<float>()) : 5.2e9;
        templates_.resize(n_models);
        for (auto &tm : templates_)
            for (auto &row : tm)
                r.floats(row.data(), kSegLen);
        models_.resize(n_models);
        for (auto &m : models_) {
            const uint32_t n_t = r.get<uint32_t>();
            for (uint32_t i = 0; i < n_t; ++i) {
                const std::string name = r.str(r.get<uint32_t>());
                Tensor t;
                const uint32_t nd = r.get<uint32_t>();
                size_t total = 1;
                for (uint32_t d = 0; d < nd; ++d) {
                    t.dims.push_back(static_cast<int>(r.get<uint32_t>()));
                    total *= static_cast<size_t>(t.dims.back());
                }
                t.data.resize(total);
                r.floats(t.data.data(), total);
                m[name] = std::move(t);
            }
        }
        if (r.str(4) != "AUX1")
            throw std::runtime_error("missing AUX1 section");
        for (auto &row : aux_.acf_interp)
            r.doubles(row.data(), kRawLags);
        for (auto &row : aux_.sg_head)
            r.doubles(row.data(), 7);
        for (auto &row : aux_.sg_tail)
            r.doubles(row.data(), 7);
        if (!r.atEnd())
            throw std::runtime_error("trailing bytes in model file");
        // shape sanity checks on one model
        if (w(0, "gru.weight_hh_l0").dims != std::vector<int>{3 * kGruH, kGruH} ||
            w(0, "acf_encoder.0.weight").dims != std::vector<int>{16, 2, 3, 3} ||
            w(0, "head.4.weight").dims != std::vector<int>{2, 32})
            throw std::runtime_error("unexpected tensor shapes");
    } catch (const std::exception &e) {
        models_.clear();
        error = e.what();
        return false;
    }
    return true;
}

const Tensor &DeFallModel::w(size_t m, const std::string &name) const {
    const auto it = models_[m].find(name);
    if (it == models_[m].end())
        throw std::runtime_error("missing tensor " + name);
    return it->second;
}

void DeFallModel::forward(size_t m, const std::vector<float> &acf_2d, const std::vector<float> &kin_1d,
                          const std::array<float, kScalarDim> &scalars, float logits[2]) const {
    auto bn = [&](std::vector<float> &x, int C, int L, const std::string &p) {
        batchNorm(x, C, L, w(m, p + ".weight"), w(m, p + ".bias"), w(m, p + ".running_mean"), w(m, p + ".running_var"));
    };
    // ---- ACF encoder: (2,24,90) -> (32,45)
    std::vector<float> a = acf_2d, b;
    conv3x3(a, 2, 24, 90, w(m, "acf_encoder.0.weight"), b);
    bn(b, 16, 24 * 90, "acf_encoder.1");
    siluInplace(b);
    maxPool(b, 16, 24, 90, 2, 1, a);  // (16,12,90)
    conv3x3(a, 16, 12, 90, w(m, "acf_encoder.4.weight"), b);
    bn(b, 24, 12 * 90, "acf_encoder.5");
    siluInplace(b);
    maxPool(b, 24, 12, 90, 2, 2, a);  // (24,6,45)
    conv3x3(a, 24, 6, 45, w(m, "acf_encoder.8.weight"), b);
    bn(b, 32, 6 * 45, "acf_encoder.9");
    siluInplace(b);
    std::vector<float> acf_seq(32 * 45, 0.0f);  // adaptive avg pool over H=6
    for (int c = 0; c < 32; ++c)
        for (int x = 0; x < 45; ++x) {
            float s = 0.0f;
            for (int y = 0; y < 6; ++y)
                s += b[static_cast<size_t>((c * 6 + y) * 45 + x)];
            acf_seq[static_cast<size_t>(c * 45 + x)] = s / 6.0f;
        }
    // ---- kinematics encoder: (5,90) -> (24,45)
    std::vector<float> k = kin_1d, k2;
    bn(k, 5, 90, "kin_inorm");
    int L = 0;
    conv1d(k, 5, 90, w(m, "kin_encoder.0.weight"), 1, k2, L);
    bn(k2, 16, L, "kin_encoder.1");
    siluInplace(k2);
    int L2 = 0;
    conv1d(k2, 16, L, w(m, "kin_encoder.3.weight"), 2, k, L2);
    bn(k, 24, L2, "kin_encoder.4");
    siluInplace(k);
    if (L2 != 45)
        throw std::runtime_error("kin encoder length mismatch");
    // ---- BiGRU over (45, 56)
    const int T = 45, In = 56;
    std::vector<float> seq(static_cast<size_t>(T * In));
    for (int t = 0; t < T; ++t) {
        for (int c = 0; c < 32; ++c)
            seq[static_cast<size_t>(t * In + c)] = acf_seq[static_cast<size_t>(c * 45 + t)];
        for (int c = 0; c < 24; ++c)
            seq[static_cast<size_t>(t * In + 32 + c)] = k[static_cast<size_t>(c * 45 + t)];
    }
    std::vector<float> hseq(static_cast<size_t>(T * 2 * kGruH), 0.0f);
    gruDir(seq, T, In, w(m, "gru.weight_ih_l0"), w(m, "gru.weight_hh_l0"), w(m, "gru.bias_ih_l0"),
           w(m, "gru.bias_hh_l0"), false, hseq, 0);
    gruDir(seq, T, In, w(m, "gru.weight_ih_l0_reverse"), w(m, "gru.weight_hh_l0_reverse"),
           w(m, "gru.bias_ih_l0_reverse"), w(m, "gru.bias_hh_l0_reverse"), true, hseq, kGruH);
    // ---- temporal attention pool
    std::array<float, 45> score{};
    std::array<float, 32> hid{};
    float smax = -INFINITY;
    for (int t = 0; t < T; ++t) {
        linear(&hseq[static_cast<size_t>(t * 2 * kGruH)], 2 * kGruH, w(m, "attn.proj.0.weight"), &w(m, "attn.proj.0.bias"),
               hid.data());
        for (float &v : hid)
            v = std::tanh(v);
        linear(hid.data(), 32, w(m, "attn.proj.2.weight"), &w(m, "attn.proj.2.bias"), &score[t]);
        smax = std::max(smax, score[t]);
    }
    float zsum = 0.0f;
    for (int t = 0; t < T; ++t) {
        score[t] = std::exp(score[t] - smax);
        zsum += score[t];
    }
    std::array<float, 120> fused{};
    for (int t = 0; t < T; ++t) {
        const float wt = score[t] / zsum;
        for (int j = 0; j < 2 * kGruH; ++j)
            fused[j] += wt * hseq[static_cast<size_t>(t * 2 * kGruH + j)];
    }
    // ---- scalar branch: BN -> Linear(22,24) -> LayerNorm -> SiLU
    std::vector<float> sc(scalars.begin(), scalars.end());
    bn(sc, kScalarDim, 1, "scalar_inorm");
    std::array<float, 24> s1{};
    linear(sc.data(), kScalarDim, w(m, "scalar_mlp.0.weight"), &w(m, "scalar_mlp.0.bias"), s1.data());
    float mu = 0.0f, var = 0.0f;
    for (float v : s1)
        mu += v;
    mu /= 24.0f;
    for (float v : s1)
        var += (v - mu) * (v - mu);
    var /= 24.0f;
    const Tensor &lnw = w(m, "scalar_mlp.1.weight"), &lnb = w(m, "scalar_mlp.1.bias");
    for (int i = 0; i < 24; ++i)
        fused[2 * kGruH + i] = silu((s1[i] - mu) / std::sqrt(var + kBnEps) * lnw.data[i] + lnb.data[i]);
    // ---- head
    std::array<float, 32> h1{};
    linear(fused.data(), 120, w(m, "head.1.weight"), &w(m, "head.1.bias"), h1.data());
    for (float &v : h1)
        v = silu(v);
    linear(h1.data(), 32, w(m, "head.4.weight"), &w(m, "head.4.bias"), logits);
}

float DeFallModel::infer(const WindowFeatures &feat, std::vector<float> *logits_out,
                         std::vector<float> *scalars_out) const {
    if (logits_out)
        logits_out->clear();
    if (scalars_out)
        scalars_out->clear();
    double psum = 0.0;
    for (size_t m = 0; m < models_.size(); ++m) {
        const std::array<float, 10> base = base10Features(feat.kin_1d, templates_[m]);
        std::array<float, kScalarDim> sc{};
        std::copy(base.begin(), base.end(), sc.begin());
        std::copy(feat.ctx.begin(), feat.ctx.end(), sc.begin() + 10);
        float lg[2];
        forward(m, feat.acf_2d, feat.kin_1d, sc, lg);
        const float mx = std::max(lg[0], lg[1]);
        const double e0 = std::exp(static_cast<double>(lg[0] - mx)), e1 = std::exp(static_cast<double>(lg[1] - mx));
        psum += e1 / (e0 + e1);
        if (logits_out)
            logits_out->insert(logits_out->end(), lg, lg + 2);
        if (scalars_out)
            scalars_out->insert(scalars_out->end(), sc.begin(), sc.end());
    }
    return static_cast<float>(psum / static_cast<double>(models_.size()));
}

}  // namespace fall
