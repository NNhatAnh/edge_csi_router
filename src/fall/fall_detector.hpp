// DeFallNet V1.0 fall detector for edge_csi_daemon.
// Mirrors Phat_hien_te_nga live_test Engine + DeFallNetV1Engine._process with the streaming
// front-end (scripts/router_port v1_stream / v1_stream_gate engines):
//   5 s windows every 0.5 s, 0.25 s lookahead, >= 200 packets, max gap 0.40 s,
//   static coherence gate 0.30 dB, 2-of-3 vote at tau, 10 s refractory.
// Optional Doppler gate: skip inference (prob = 0) when Doppler energy over the window stays
// below gate_db. Packets come in through submit() (non-blocking, bounded queue) and are processed
// on a worker thread, so the relay reader is never blocked by inference.
#ifndef FALL_FALL_DETECTOR_HPP
#define FALL_FALL_DETECTOR_HPP

#include "fall/defall_model.hpp"
#include "fall/fall121_engine.hpp"
#include "fall/stream_frontend.hpp"
#include "fall/window_preprocess.hpp"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace fall {

// Causal Doppler energy on the 100 Hz grid (scripts/router_port/doppler.py).
class DopplerGate {
  public:
    DopplerGate();
    void reset();
    // Returns true and sets db when a new STFT frame (every 8 samples) is produced.
    bool push(double t, const Row &x, int segment, double &db);

  private:
    std::array<std::array<double, 2>, 2> zi_[kCols];
    std::deque<Row> samples_;
    int segment_ = -1;
    long count_ = 0;
};

enum Gate : unsigned { Doppler = 1, Coherence = 2, Shadow = 4 };
struct FallConfig {
    const std::atomic<unsigned> *runtime_gates = nullptr;
    bool stream_preprocess = false;  // false: window-exact Python preprocessing (training path)
    bool doppler_gate = false;
    double gate_db = 4.5;  // R2: no fall alarm lost at <= 4.5 dB on the 26-session OOF replay
    double win_s = 5.0;
    double step_s = 0.5;
    double max_gap_s = 0.40;
    double segment_break_s = 1.5;
    int min_packets = 200;
    size_t queue_capacity = 2048;  // ~20 s of packets at 100 Hz
};

struct WindowResult {
    double start = 0.0, end = 0.0;
    bool valid = false;
    std::string reason;
    int packets = 0;
    double max_gap_s = 0.0;
    bool gated = false;       // Doppler gate closed: inference skipped
    double doppler_peak_db = -1.0;
    float prob_raw = 0.0f;    // ensemble mean
    float coh_peak = 0.0f;
    float score = 0.0f;       // after static coherence gate
    int votes = 0;
    bool alarm = false;
    double infer_ms = 0.0;
};

class FallDetector {
  public:
    FallDetector() = default;
    ~FallDetector();
    bool init(const std::string &model_path, const FallConfig &cfg, std::string &error);
    bool ready() const { return is_121_ ? model_121_.loaded() : model_.loaded(); }
    bool isFall121() const { return is_121_; }
    const DeFallModel &model() const { return model_; }
    const Fall121Model &model121() const { return model_121_; }

    // Thread mode
    void start();
    void stop();
    bool submit(double t, const Amp &amp);  // non-blocking; false when queue is full (counted)
    bool submitShared100Hz(double t, const std::array<float, kCols> &row);

    // Synchronous mode (replay tool): push one packet and process every ready window.
    void pushSync(double t, const Amp &amp, bool catch_up);
    void pushSyncShared100Hz(double t, const std::array<float, kCols> &row, bool catch_up);
    void drainSync(bool catch_up);
    void setWindowCallback(std::function<void(const WindowResult &)> cb) { on_window_ = std::move(cb); }
    void setAlarmFilter(std::function<bool(const WindowResult &)> cb) { alarm_filter_ = std::move(cb); }

    // trace_s > 0 adds the dashboard series: filtered RMS (last trace_s seconds) and score history (60 s).
    std::string snapshotJson(double trace_s = 0.0) const;

  private:
    struct Pending {
        bool shared = false;
        double t = 0.0;
        Amp amp{};
        std::array<float, kCols> row{};
    };
    struct SharedRec {
        double t = 0.0;
        std::array<float, kCols> row{};
    };
    struct Decisions {
        std::deque<float> history;
        double last_alarm = -1e20;
        bool has_last = false, has_max = false;
        double last_time = 0.0, max_t = 0.0;
        void reset() {
            history.clear();
            has_last = false;
        }
    };

    void run();
    void enginePush(double t, const Amp &amp);
    bool process(bool catch_up);
    bool processShared(bool catch_up);
    void applyDecision(WindowResult &r);
    void record(const WindowResult &r);

    DeFallModel model_;
    Fall121Model model_121_;
    Fall121Engine engine_121_;
    bool is_121_ = false;
    FallConfig cfg_;
    unsigned previous_gates_ = 0;
    unsigned gates() const {
        return cfg_.runtime_gates ? cfg_.runtime_gates->load()
                                  : (cfg_.doppler_gate ? Doppler | Coherence : Coherence);
    }
    StreamFrontend frontend_;
    DopplerGate doppler_;
    std::deque<std::pair<double, double>> doppler_frames_;  // (t, dB)
    double last_grid_t_ = -1e300;
    std::vector<double> tmp_t_;
    std::vector<Row> tmp_x_;
    std::vector<int> tmp_seg_;
    std::vector<float> window_;

    // engine state (worker thread only)
    std::deque<PacketRec> pkts_;
    std::deque<SharedRec> shared_pkts_;
    bool shared_mode_ = false;
    int shared_seg_ = 0;
    bool has_latest_ = false, has_next_ = false;
    double latest_t_ = 0.0, next_start_ = 0.0, segment_start_ = 0.0;
    Decisions decisions_;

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
        float score;
        uint8_t flags;  // 1 valid, 2 gated, 4 alarm
        float probability;
        int votes;
    };
    void recordFiltered(double start);
    void resetStream();             // timestamps went backwards (TSF reset): start over like the Python reset_all
    void newSession(double t);      // first packet, TSF reset or a capture pause > kNewSessionGap
    std::deque<std::pair<double, float>> filtered_;
    std::deque<HistPoint> history_;
    std::deque<double> rate_times_;  // worker-thread only
    double rate_hz_ = 0.0, stream_t_ = 0.0, session_t0_ = 0.0;
    uint64_t session_id_ = 0;
    std::deque<std::pair<double, float>> alarms_;  // (stream t, score)
    std::deque<double> alarm_session_t_;           // alarm time since its session start
    std::deque<long long> alarm_wall_ms_;
    uint64_t packets_ = 0, queue_drops_ = 0, valid_windows_ = 0, invalid_windows_ = 0, gated_windows_ = 0,
             skipped_backlog_ = 0, alarm_count_ = 0, gaps_ = 0;
    double infer_ms_sum_ = 0.0, infer_ms_max_ = 0.0;
    uint64_t infer_n_ = 0;
    size_t queue_peak_ = 0;
    uint64_t fill_timeouts_ = 0;
    std::function<void(const WindowResult &)> on_window_;
    std::function<bool(const WindowResult &)> alarm_filter_;
};

}  // namespace fall

#endif
