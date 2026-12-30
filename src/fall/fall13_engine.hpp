#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <deque>
#include <string>
#include <utility>
#include <vector>

namespace fall {
constexpr int kCols = 42;
using Row = std::array<float, kCols>;
using EnergySamples = std::vector<std::pair<double, float>>;
constexpr double kEnergyDb = 10.0;

struct Fall13Model {
    std::string id, name;
    double tau{}, silence{}, delay{}, still_start{}, still_min{}, still_ratio{};
    double rise{}, hold{}, moving{};
    std::vector<float> weights;
    bool load(const std::string &path, const std::string &profile, std::string &error);
    double score(const std::vector<float> &image) const;
};

struct WindowResult {
    double start{}, end{}, peak_t{}, score{}, infer_ms{};
    double energy_peak_db = -1, still_share = -1, burst_s = -1, before_db = -1;
    bool model_hit{}, alarm{}, energy_gate{}, valid = true;
    std::string reason;
};

class Fall13Engine {
    using Spectrum = std::array<Row,20>;
    struct Frame {
        Spectrum power{};
        double energy{}, snr{}, smooth{}, total{};
        double t{};
    };
    struct Candidate {
        int p;
        WindowResult result;
        Spectrum bg;
    };
    const Fall13Model &model;
    const std::atomic<bool> &gate;
    std::deque<Row> rows;
    std::deque<Frame> frames;
    std::deque<int> peaks;
    std::deque<Candidate> pending;
    std::deque<std::pair<double,float>> energy;
    int count{}, base{}, next{}, first = -1, best{};
    double last{}, last_alarm = -1e30;
    Frame &frame(int i) { return frames.at(i-base); }
    const Spectrum &spec(int start) const { return frames.at(start/5-base).power; }
    void makeFrame();
    void findMovement(int i);
    Spectrum background(int p) const;
    std::vector<float> picture(int p, const Spectrum &bg) const;
    void burst(Candidate &c) const;
    void decide(Candidate &c);
  public:
    Fall13Engine(const Fall13Model &m, const std::atomic<bool> &g) : model(m), gate(g) {}
    std::vector<WindowResult> push(double t, const Row &row, const EnergySamples &samples);
    size_t waiting() const { return pending.size(); }
    double pendingScore() const { return pending.empty() ? 0 : pending.back().result.score; }
};
} // namespace fall
