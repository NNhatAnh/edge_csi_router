// Fall 1.2.1 inference & peak-based streaming engine in plain C++17.
// Mirrors LongAnh/model Fall 1.2.1 (src/motion24_features.py + live_test/fall_pilot.py).
#ifndef FALL_FALL121_ENGINE_HPP
#define FALL_FALL121_ENGINE_HPP

#include "fall/window_preprocess.hpp"

#include <array>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace fall {

class Fall121Model {
  public:
    static constexpr int kChannels = 4;
    static constexpr int kBefore = 100;
    static constexpr int kAfter = 94;
    static constexpr int kSeqLen = kBefore + kAfter + 1;  // 195

    bool load(const std::string &path, std::string &error);
    bool loaded() const { return !seeds_.empty(); }
    size_t ensembleSize() const { return seeds_.size(); }
    float limit() const { return limit_; }

    // Input u: channel-major (4 x 195). Returns mean logit across ensemble seeds.
    float infer(const std::array<float, kChannels * kSeqLen> &u) const;

  private:
    struct Seed {
        int c1_out = 0, c1_in = 0, c1_k = 0;
        std::vector<float> c1_w, c1_b;
        int c2_out = 0, c2_in = 0, c2_k = 0;
        std::vector<float> c2_w, c2_b;
        int fc_out = 0, fc_in = 0;
        std::vector<float> fc_w, fc_b;
    };

    std::vector<Seed> seeds_;
    float limit_ = 1.309847f;
};

class Fall121Engine {
  public:
    static constexpr int kWin = 50;
    static constexpr int kHop = 5;
    static constexpr int kMinRows = 40;
    static constexpr int kNms = 40;
    static constexpr float kSnrMin = 3.0f;
    static constexpr float kLow = 0.25f;
    static constexpr double kMaxHoleS = 0.5;
    static constexpr double kSilentS = 10.0;

    struct Decision {
        double peak_router_t = 0.0;
        double eval_router_t = 0.0;
        double peak_local_t = 0.0;
        int frame_idx = 0;
        float snr = 0.0f;
        bool valid = false;
        float score = 0.0f;
        bool hit = false;
        bool alarm = false;
        double infer_ms = 0.0;
    };

    explicit Fall121Engine(const Fall121Model *model = nullptr) : model_(model) { resetAll(); }
    void setModel(const Fall121Model *model) { model_ = model; }
    void resetAll();
    void resetBuffer();

    // Push one 100 Hz 42-dB row at router timestamp t (seconds).
    void push(double t, const std::array<float, kCols> &row, std::vector<Decision> &out);

  private:
    struct Frame {
        float E = 0.0f;
        float Es = 0.0f;
        float cent0 = 0.0f;
        float cent1 = 0.0f;
        float snr = 0.0f;
        float mid = 0.0f;
        bool good = false;
        double router_t = 0.0;
    };

    void pushRow(const std::array<float, kCols> &row, bool ok, double router_t, std::vector<Decision> &out);
    Frame computeFrame() const;
    void step(int k, double eval_router_t, std::vector<Decision> &out);
    float frameEsOrNeg1(int frame_idx) const;

    const Fall121Model *model_ = nullptr;
    std::array<std::array<float, kCols>, kWin> rows_{};
    std::array<bool, kWin> ok_{};
    int n_ = 0;
    bool has_last_ = false;
    double last_t_ = 0.0;
    double quiet_until_ = -1e30;
    int first_ = 0;
    std::deque<Frame> fr_;
    std::deque<int> peaks_;
};

}  // namespace fall

#endif
