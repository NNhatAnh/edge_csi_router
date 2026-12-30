#pragma once
#include "fall/fall13_engine.hpp"
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace fall {
class FallDetector {
  public:
    ~FallDetector() { stop(); }
    void init(const Fall13Model &m, const std::atomic<bool> &gate) {
        model_=&m;
        gate_=&gate;
    }
    void start();
    void stop();
    bool submitShared100Hz(double t, const Row &row, EnergySamples energy);
    void setWindowCallback(std::function<void(const WindowResult &)> cb) { on_window_=std::move(cb); }
    std::string snapshotJson(double trace_s=0) const;
  private:
    const Fall13Model *model_{};
    const std::atomic<bool> *gate_{};
    struct Pending { double t; Row row; EnergySamples energy; };
    struct EnergyEvent { long long wall_ms; WindowResult result; };
    std::deque<EnergyEvent> energy_events_;
    void run();
    void record(const WindowResult &r);
    size_t pending_=0;
    double pending_score_=0;
    // queue
    mutable std::mutex q_mutex_;
    std::condition_variable q_cv_;
    std::deque<Pending> queue_;
    std::thread worker_;
    std::atomic<bool> running_{false};

    // stats / snapshot
    mutable std::mutex s_mutex_;
    WindowResult last_{};
    bool has_last_ = false;
    // Dashboard tab (mirrors the PC live UI): RMS of the preprocessed 42-tone window, decimated to
    // 50 Hz, plus per-window score history and the received CSI rate.
    struct HistPoint {
        double t;
        double score;
        uint8_t flags;  // 1 valid, 2 gated, 4 alarm
        double probability;
        int votes;
    };
    std::deque<std::pair<double, float>> filtered_;
    std::deque<HistPoint> history_;
    std::deque<double> rate_times_;  // worker-thread only
    double rate_hz_ = 0.0, stream_t_ = 0.0, session_t0_ = 0.0;
    uint64_t session_id_ = 0;
    std::deque<std::pair<double, float>> alarms_;  // (stream t, score)
    std::deque<double> alarm_session_t_;           // alarm time since its session start
    std::deque<long long> alarm_wall_ms_;
    uint64_t packets_ = 0, valid_windows_ = 0, invalid_windows_ = 0, gated_windows_ = 0,
             skipped_backlog_ = 0, alarm_count_ = 0, gaps_ = 0;
    double infer_ms_sum_ = 0.0, infer_ms_max_ = 0.0;
    uint64_t infer_n_ = 0;
    std::atomic<size_t> queue_peak_ = 0;
    std::atomic<uint64_t> queue_drops_{0};
    std::function<void(const WindowResult &)> on_window_;
};
} // namespace fall
