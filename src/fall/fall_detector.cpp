#include "fall/fall_detector.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace fall {
namespace {
constexpr double kLookahead = 0.25;
constexpr double kLeftContext = 1.0;
constexpr int kFrameN = 64;
constexpr int kHop = 8;
constexpr int kBinLo = 2, kBinHi = 28;  // 2.5 .. 45 Hz at 100/64 Hz resolution
constexpr double kFloorDb = -31.0;
constexpr double kPi = 3.14159265358979323846;
// scipy.signal.butter(4, 2.0, 'highpass', fs=100, output='sos')
constexpr double kSos[2][6] = {
    {0.848475295524359, -1.696950591048718, 0.848475295524359, 1.0, -1.778313488139435, 0.7924474718329468},
    {1.0, -2.0, 1.0, 1.0, -1.8934156010225003, 0.9084644129492953},
};

struct DftTables {
    double c[kBinHi - kBinLo + 1][kFrameN];
    double s[kBinHi - kBinLo + 1][kFrameN];
    double norm;
};
const DftTables &dft() {
    static const DftTables tb = [] {
        DftTables t{};
        double hsum = 0.0;
        for (int n = 0; n < kFrameN; ++n) {
            const double h = 0.5 - 0.5 * std::cos(2.0 * kPi * n / kFrameN);  // periodic Hann
            hsum += h;
            for (int k = kBinLo; k <= kBinHi; ++k) {
                t.c[k - kBinLo][n] = h * std::cos(2.0 * kPi * k * n / kFrameN);
                t.s[k - kBinLo][n] = h * std::sin(2.0 * kPi * k * n / kFrameN);
            }
        }
        t.norm = hsum * hsum;
        return t;
    }();
    return tb;
}

long long wallMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
        .count();
}

std::string num(double v, int prec = 4) {
    if (!std::isfinite(v))
        return "null";
    char b[48];
    std::snprintf(b, sizeof(b), "%.*f", prec, v);
    return b;
}
}  // namespace

// ---------------------------------------------------------------- Doppler gate
DopplerGate::DopplerGate() { reset(); }

void DopplerGate::reset() {
    for (auto &z : zi_)
        z = {};
    samples_.clear();
    count_ = 0;
}

bool DopplerGate::push(double t, const Row &x, int segment, double &db) {
    (void)t;
    if (segment != segment_) {
        segment_ = segment;
        reset();
    }
    ++count_;
    for (double v : x)
        if (!std::isfinite(v)) {
            samples_.clear();
            for (auto &z : zi_)
                z = {};
            return false;
        }
    Row hp{};
    for (int c = 0; c < kCols; ++c) {
        double v = x[c];
        for (int s = 0; s < 2; ++s) {
            const double *q = kSos[s];
            auto &z = zi_[c][s];
            const double y = q[0] * v + z[0];
            z[0] = q[1] * v - q[4] * y + z[1];
            z[1] = q[2] * v - q[5] * y;
            v = y;
        }
        hp[c] = v;
    }
    samples_.push_back(hp);
    if (samples_.size() > static_cast<size_t>(kFrameN))
        samples_.pop_front();
    if (samples_.size() < static_cast<size_t>(kFrameN) || count_ % kHop)
        return false;
    const DftTables &tb = dft();
    double total = 0.0;
    for (int c = 0; c < kCols; ++c) {
        for (int k = 0; k <= kBinHi - kBinLo; ++k) {
            double re = 0.0, im = 0.0;
            for (int n = 0; n < kFrameN; ++n) {
                re += tb.c[k][n] * samples_[n][c];
                im -= tb.s[k][n] * samples_[n][c];
            }
            total += (re * re + im * im) / tb.norm;
        }
    }
    const double power = total / static_cast<double>(kCols * (kBinHi - kBinLo + 1));
    const double v = power > 0 ? 10.0 * std::log10(power) - kFloorDb : 0.0;
    db = std::min(std::max(v, 0.0), 35.0);
    return true;
}

// ---------------------------------------------------------------- detector
FallDetector::~FallDetector() { stop(); }

bool FallDetector::init(const std::string &model_path, const FallConfig &cfg, std::string &error) {
    cfg_ = cfg;
    is_121_ = false;
    char magic[4]{};
    {
        std::ifstream f(model_path, std::ios::binary);
        if (f.read(magic, 4) && std::string(magic, 4) == "F121")
            is_121_ = true;
    }
    if (is_121_) {
        engine_121_.setModel(&model_121_);
        engine_121_.resetAll();
        return model_121_.load(model_path, error);
    }
    return model_.load(model_path, error);
}

void FallDetector::start() {
    if (!ready() || running_.exchange(true))
        return;
    worker_ = std::thread([this] { run(); });
}

void FallDetector::stop() {
    if (!running_.exchange(false))
        return;
    q_cv_.notify_all();
    if (worker_.joinable())
        worker_.join();
}

bool FallDetector::submit(double t, const Amp &amp) {
    {
        std::lock_guard<std::mutex> lk(q_mutex_);
        if (queue_.size() >= cfg_.queue_capacity) {
            std::lock_guard<std::mutex> sl(s_mutex_);
            ++queue_drops_;
            return false;
        }
        Pending p;
        p.shared = false;
        p.t = t;
        p.amp = amp;
        queue_.push_back(std::move(p));
        if (queue_.size() > queue_peak_) {
            std::lock_guard<std::mutex> sl(s_mutex_);
            queue_peak_ = std::max(queue_peak_, queue_.size());
        }
    }
    q_cv_.notify_one();
    return true;
}

bool FallDetector::submitShared100Hz(double t, const std::array<float, kCols> &row) {
    {
        std::lock_guard<std::mutex> lk(q_mutex_);
        if (queue_.size() >= cfg_.queue_capacity) {
            std::lock_guard<std::mutex> sl(s_mutex_);
            ++queue_drops_;
            return false;
        }
        Pending p;
        p.shared = true;
        p.t = t;
        p.row = row;
        queue_.push_back(std::move(p));
        if (queue_.size() > queue_peak_) {
            std::lock_guard<std::mutex> sl(s_mutex_);
            queue_peak_ = std::max(queue_peak_, queue_.size());
        }
    }
    q_cv_.notify_one();
    return true;
}

void FallDetector::run() {
    std::deque<Pending> batch;
    while (true) {
        {
            std::unique_lock<std::mutex> lk(q_mutex_);
            q_cv_.wait(lk, [&] { return !queue_.empty() || !running_; });
            if (!running_ && queue_.empty())
                return;
            batch.swap(queue_);
        }
        for (const Pending &p : batch) {
            if (!running_)
                return;
            if (p.shared)
                pushSyncShared100Hz(p.t, p.row, false);
            else
                pushSync(p.t, p.amp, false);
        }
        batch.clear();
    }
}

namespace {
constexpr double kBackwardsResetS = 1.0;  // older timestamps beyond this mean the chip TSF restarted
constexpr double kNewSessionGapS = 10.0;  // capture paused this long: new session for the dashboard
}  // namespace

void FallDetector::resetStream() {
    frontend_.reset();
    doppler_.reset();
    doppler_frames_.clear();
    last_grid_t_ = -1e300;
    pkts_.clear();
    shared_pkts_.clear();
    shared_seg_ = 0;
    has_latest_ = has_next_ = false;
    decisions_ = Decisions{};
    engine_121_.resetAll();
    rate_times_.clear();
}

void FallDetector::newSession(double t) {
    std::lock_guard<std::mutex> sl(s_mutex_);
    session_t0_ = t;
    ++session_id_;
    filtered_.clear();
    history_.clear();
    has_last_ = false;
}

void FallDetector::pushSync(double t, const Amp &amp, bool catch_up) {
    shared_mode_ = false;
    if (has_latest_ && t <= latest_t_) {
        if (latest_t_ - t <= kBackwardsResetS)
            return;  // duplicate / slightly out of order: drop, as the Python decoder does
        resetStream();
    }
    if (!has_latest_ || t - latest_t_ > kNewSessionGapS)
        newSession(t);
    // Keep the Doppler buffer warm for switching back on mid-session.
    if (cfg_.stream_preprocess || cfg_.doppler_gate || cfg_.runtime_gates)
        frontend_.push(t, amp);
    if (cfg_.doppler_gate || cfg_.runtime_gates) {
        frontend_.samplesSince(last_grid_t_, tmp_t_, tmp_x_, tmp_seg_);
        for (size_t i = 0; i < tmp_t_.size(); ++i) {
            double db = 0.0;
            if (doppler_.push(tmp_t_[i], tmp_x_[i], tmp_seg_[i], db))
                doppler_frames_.emplace_back(tmp_t_[i], db);
            last_grid_t_ = tmp_t_[i];
        }
        while (!doppler_frames_.empty() && doppler_frames_.front().first < t - 30.0)
            doppler_frames_.pop_front();
    }
    enginePush(t, amp);
    drainSync(catch_up);
}

void FallDetector::pushSyncShared100Hz(double t, const std::array<float, kCols> &row, bool catch_up) {
    shared_mode_ = true;
    for (float v : row) {
        if (!std::isfinite(v))
            return;
    }
    if (has_latest_ && t <= latest_t_) {
        if (latest_t_ - t <= kBackwardsResetS)
            return;
        resetStream();
    }
    if (!has_latest_ || t - latest_t_ > kNewSessionGapS)
        newSession(t);
    if (is_121_) {
        has_latest_ = true;
        latest_t_ = t;
        rate_times_.push_back(t);
        while (rate_times_.front() < t - 2.0)
            rate_times_.pop_front();
        const double span = rate_times_.back() - rate_times_.front();
        uint64_t pkt_idx = 0;
        {
            std::lock_guard<std::mutex> sl(s_mutex_);
            pkt_idx = ++packets_;
            stream_t_ = t;
            rate_hz_ = span > 0.2 ? static_cast<double>(rate_times_.size() - 1) / span : 0.0;
            if ((pkt_idx % 2) == 0) {
                double acc = 0.0;
                for (float v : row)
                    acc += static_cast<double>(v) * v;
                filtered_.emplace_back(t, static_cast<float>(std::sqrt(acc / kCols)));
                while (!filtered_.empty() && filtered_.front().first < stream_t_ - 70.0)
                    filtered_.pop_front();
            }
        }
        std::vector<Fall121Engine::Decision> decs;
        engine_121_.push(t, row, decs);
        for (const auto &d : decs) {
            WindowResult r;
            r.start = d.peak_router_t - 5.0;
            r.end = d.eval_router_t;
            r.valid = d.valid;
            r.reason = d.valid ? "" : "not_ready";
            r.packets = 195;
            r.prob_raw = d.score;
            r.score = d.score;
            r.votes = d.hit ? 1 : 0;
            r.alarm = d.alarm;
            if (r.alarm && alarm_filter_ && !alarm_filter_(r))
                r.alarm = false;
            r.infer_ms = d.infer_ms;
            record(r);
        }
        return;
    }
    if (has_latest_ && t - latest_t_ > cfg_.max_gap_s) {
        decisions_.reset();
        {
            std::lock_guard<std::mutex> sl(s_mutex_);
            ++gaps_;
        }
        if (t - latest_t_ > cfg_.segment_break_s) {
            shared_pkts_.clear();
            next_start_ = segment_start_ = t;
            has_next_ = true;
            ++shared_seg_;
        }
    }
    if (!has_next_) {
        next_start_ = segment_start_ = t;
        has_next_ = true;
    }
    if (cfg_.doppler_gate || cfg_.runtime_gates) {
        Row rx{};
        for (int c = 0; c < kCols; ++c)
            rx[c] = static_cast<double>(row[c]);
        double db = 0.0;
        if (doppler_.push(t, rx, shared_seg_, db))
            doppler_frames_.emplace_back(t, db);
        while (!doppler_frames_.empty() && doppler_frames_.front().first < t - 30.0)
            doppler_frames_.pop_front();
    }
    shared_pkts_.push_back(SharedRec{t, row});
    has_latest_ = true;
    latest_t_ = t;
    rate_times_.push_back(t);
    while (rate_times_.front() < t - 2.0)
        rate_times_.pop_front();
    const double span = rate_times_.back() - rate_times_.front();
    {
        std::lock_guard<std::mutex> sl(s_mutex_);
        ++packets_;
        stream_t_ = t;
        rate_hz_ = span > 0.2 ? static_cast<double>(rate_times_.size() - 1) / span : 0.0;
    }
    while (!shared_pkts_.empty() && shared_pkts_.front().t < t - (cfg_.win_s + 3.0))
        shared_pkts_.pop_front();
    drainSync(catch_up);
}

void FallDetector::drainSync(bool catch_up) {
    while (shared_mode_ ? processShared(catch_up) : process(catch_up)) {
    }
}

void FallDetector::enginePush(double t, const Amp &amp) {
    if (has_latest_ && t - latest_t_ > cfg_.max_gap_s) {
        decisions_.reset();
        {
            std::lock_guard<std::mutex> sl(s_mutex_);
            ++gaps_;
        }
        if (t - latest_t_ > cfg_.segment_break_s) {
            pkts_.clear();
            next_start_ = segment_start_ = t;
            has_next_ = true;
        }
    }
    if (!has_next_) {
        next_start_ = segment_start_ = t;
        has_next_ = true;
    }
    pkts_.emplace_back();
    if (cfg_.stream_preprocess)
        pkts_.back().t = t;
    else
        makePacketRecord(t, amp, pkts_.back());
    has_latest_ = true;
    latest_t_ = t;
    rate_times_.push_back(t);
    while (rate_times_.front() < t - 2.0)
        rate_times_.pop_front();
    const double span = rate_times_.back() - rate_times_.front();
    {
        std::lock_guard<std::mutex> sl(s_mutex_);
        ++packets_;
        stream_t_ = t;
        rate_hz_ = span > 0.2 ? static_cast<double>(rate_times_.size() - 1) / span : 0.0;
    }
    while (!pkts_.empty() && pkts_.front().t < t - (cfg_.win_s + 2.0 * kLeftContext + 1.0))
        pkts_.pop_front();
}

bool FallDetector::process(bool catch_up) {
    if (!has_latest_ || !has_next_)
        return false;
    const double available_start = latest_t_ - cfg_.win_s - kLookahead;
    if (next_start_ > available_start + 1e-9)
        return false;
    if (!catch_up && available_start - next_start_ > 1.0) {
        const long skipped = static_cast<long>((available_start - next_start_) / cfg_.step_s);
        next_start_ += static_cast<double>(skipped) * cfg_.step_s;
        decisions_.reset();
        std::lock_guard<std::mutex> sl(s_mutex_);
        skipped_backlog_ += static_cast<uint64_t>(skipped);
    }
    WindowResult r;
    r.start = next_start_;
    next_start_ += cfg_.step_s;
    r.end = r.start + cfg_.win_s;

    const double sel_lo = std::max(segment_start_, r.start - kLeftContext) - 1e-9;
    const double sel_hi = r.end + kLookahead + 1e-9;
    int selected = 0, n = 0;
    double prev = r.start, gap = 0.0;
    for (const PacketRec &pr : pkts_) {
        const double pt = pr.t;
        if (pt >= sel_lo && pt <= sel_hi)
            ++selected;
        if (pt >= r.start - 1e-9 && pt <= r.end + 1e-9) {
            ++n;
            gap = std::max(gap, pt - prev);
            prev = pt;
        }
    }
    gap = n ? std::max(gap, r.end - prev) : 5.0;
    r.packets = n;
    r.max_gap_s = gap;
    if (selected < 2) {
        r.reason = "too_few_packets";
    } else if (n < cfg_.min_packets) {
        r.reason = "min_packets";
    } else if (gap > cfg_.max_gap_s + 1e-9) {
        r.reason = "max_gap";
    } else if (cfg_.stream_preprocess && !frontend_.window(r.end, kWinSamples, window_)) {
        r.reason = "frontend_not_ready";
    } else if (!cfg_.stream_preprocess && !preprocessWindow(pkts_, segment_start_, r.start, r.end, window_, r.reason)) {
        // reason set by preprocessWindow
    } else {
        r.valid = true;
    }
    if (!r.valid) {
        record(r);
        return true;
    }
    recordFiltered(r.start);
    const unsigned mode = gates();
    if (mode != previous_gates_) {
        decisions_.reset(); // Don't mix votes across settings. Preserve cooldown.
        previous_gates_ = mode;
    }
    if (mode & Doppler) {
        double peak = -1.0;
        bool any = false;
        for (const auto &fr : doppler_frames_)
            if (fr.first >= r.end - cfg_.win_s && fr.first <= r.end) {
                peak = any ? std::max(peak, fr.second) : fr.second;
                any = true;
            }
        r.doppler_peak_db = peak;
        r.gated = !(any && peak >= cfg_.gate_db);
    }
    if (!r.gated) {
        const auto t0 = std::chrono::steady_clock::now();
        WindowFeatures feat;
        extractWindowFeatures(window_, model_.aux(), feat, model_.carrierHz());
        r.prob_raw = model_.infer(feat);
        r.coh_peak = feat.coh_peak;
        r.infer_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        r.score = (!model_.supportsCoherenceGate() || !(mode & Coherence) ||
                   r.coh_peak >= model_.config().gate_coh_db)
            ? r.prob_raw
            : 0.0f;
    }
    applyDecision(r);
    record(r);
    return true;
}

bool FallDetector::processShared(bool catch_up) {
    if (!has_latest_ || !has_next_)
        return false;
    const double available_start = latest_t_ - cfg_.win_s;
    if (next_start_ > available_start + 1e-9)
        return false;
    if (!catch_up && available_start - next_start_ > 1.0) {
        const long skipped = static_cast<long>((available_start - next_start_) / cfg_.step_s);
        next_start_ += static_cast<double>(skipped) * cfg_.step_s;
        decisions_.reset();
        std::lock_guard<std::mutex> sl(s_mutex_);
        skipped_backlog_ += static_cast<uint64_t>(skipped);
    }

    WindowResult r;
    r.start = next_start_;
    next_start_ += cfg_.step_s;
    r.end = r.start + cfg_.win_s;

    int n = 0;
    double prev = r.start, gap = 0.0;
    size_t first_idx = shared_pkts_.size(), last_idx = 0;
    for (size_t i = 0; i < shared_pkts_.size(); ++i) {
        const double pt = shared_pkts_[i].t;
        if (pt >= r.start - 0.02 && pt <= r.end + 0.02) {
            if (first_idx == shared_pkts_.size())
                first_idx = i;
            last_idx = i;
        }
        if (pt >= r.start - 1e-6 && pt <= r.end + 1e-6) {
            ++n;
            gap = std::max(gap, pt - prev);
            prev = pt;
        }
    }
    gap = n ? std::max(gap, r.end - prev) : 5.0;
    r.packets = n;
    r.max_gap_s = gap;
    const int min_shared_samples = std::max(cfg_.min_packets, 400);
    if (n < min_shared_samples) {
        r.reason = "min_packets";
    } else if (gap > cfg_.max_gap_s + 1e-9) {
        r.reason = "max_gap";
    } else if (first_idx >= shared_pkts_.size() || last_idx <= first_idx) {
        r.reason = "too_few_packets";
    } else {
        window_.assign(static_cast<size_t>(kWinSamples * kCols), 0.0f);
        size_t cur = first_idx;
        for (int gi = 0; gi < kWinSamples; ++gi) {
            const double tq = r.start + static_cast<double>(gi) * 0.01;
            while (cur + 1 <= last_idx && shared_pkts_[cur + 1].t < tq)
                ++cur;
            const size_t nxt = (cur + 1 <= last_idx) ? (cur + 1) : cur;
            const double t0 = shared_pkts_[cur].t;
            const double t1 = shared_pkts_[nxt].t;
            const double w = (nxt > cur && t1 > t0) ? std::min(1.0, std::max(0.0, (tq - t0) / (t1 - t0))) : 0.0;
            float *dst = &window_[static_cast<size_t>(gi * kCols)];
            for (int c = 0; c < kCols; ++c) {
                dst[c] = static_cast<float>((1.0 - w) * shared_pkts_[cur].row[c] +
                                            w * shared_pkts_[nxt].row[c]);
            }
        }
        r.valid = true;
    }

    if (!r.valid) {
        record(r);
        return true;
    }
    recordFiltered(r.start);
    const unsigned mode = gates();
    if (mode != previous_gates_) {
        decisions_.reset();
        previous_gates_ = mode;
    }
    if (mode & Doppler) {
        double peak = -1.0;
        bool any = false;
        for (const auto &fr : doppler_frames_)
            if (fr.first >= r.end - cfg_.win_s && fr.first <= r.end) {
                peak = any ? std::max(peak, fr.second) : fr.second;
                any = true;
            }
        r.doppler_peak_db = peak;
        r.gated = !(any && peak >= cfg_.gate_db);
    }
    if (!r.gated) {
        const auto t0 = std::chrono::steady_clock::now();
        WindowFeatures feat;
        extractWindowFeatures(window_, model_.aux(), feat, model_.carrierHz());
        r.prob_raw = model_.infer(feat);
        r.coh_peak = feat.coh_peak;
        r.infer_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        r.score = (!model_.supportsCoherenceGate() || !(mode & Coherence) ||
                   r.coh_peak >= model_.config().gate_coh_db)
            ? r.prob_raw
            : 0.0f;
    }
    applyDecision(r);
    record(r);
    return true;
}

void FallDetector::applyDecision(WindowResult &r) {
    const DecisionConfig &dc = model_.config();
    Decisions &d = decisions_;
    const double t = r.end;
    if (d.has_max && t < d.max_t - 1e-9) {
        d.reset();
        d.last_alarm = -1e20;
        d.has_max = false;
    } else if (d.has_last && t - d.last_time > dc.stream_break_s) {
        d.reset();
    }
    d.has_last = true;
    d.last_time = t;
    d.max_t = d.has_max ? std::max(d.max_t, t) : t;
    d.has_max = true;
    d.history.push_back(r.score);
    while (static_cast<int>(d.history.size()) > dc.rule_n)
        d.history.pop_front();
    int high = 0;
    for (float p : d.history)
        if (p >= dc.tau)
            ++high;
    r.votes = high;
    const bool qualified = static_cast<int>(d.history.size()) >= dc.rule_m && high >= dc.rule_m && r.score >= dc.tau;
    const bool in_refractory = t - d.last_alarm < dc.refractory_s - 1e-9;
    r.alarm = qualified && !in_refractory;
    if (r.alarm && alarm_filter_ && !alarm_filter_(r))
        r.alarm = false;
    if (r.alarm)
        d.last_alarm = t;
}

void FallDetector::recordFiltered(double start) {
    // RMS over the 42 preprocessed columns, every 2nd sample (50 Hz), like the PC live engine.
    std::lock_guard<std::mutex> sl(s_mutex_);
    const double last = filtered_.empty() ? -1e20 : filtered_.back().first;
    for (int i = 0; i < kWinSamples; i += 2) {
        const double t = start + static_cast<double>(i) / 100.0;
        if (t <= last + 1e-8)
            continue;
        double acc = 0.0;
        const float *row = &window_[static_cast<size_t>(i) * kCols];
        for (int c = 0; c < kCols; ++c)
            acc += static_cast<double>(row[c]) * row[c];
        filtered_.emplace_back(t, static_cast<float>(std::sqrt(acc / kCols)));
    }
    while (!filtered_.empty() && filtered_.front().first < stream_t_ - 70.0)
        filtered_.pop_front();
}

void FallDetector::record(const WindowResult &r) {
    {
        std::lock_guard<std::mutex> sl(s_mutex_);
        last_ = r;
        has_last_ = true;
        history_.push_back(HistPoint{r.end, r.valid && !r.gated ? r.score : 0.0f,
                                     static_cast<uint8_t>((r.valid ? 1 : 0) | (r.gated ? 2 : 0) | (r.alarm ? 4 : 0)), r.prob_raw, r.votes});
        while (!history_.empty() && history_.front().t < r.end - 120.0)
            history_.pop_front();
        fill_timeouts_ = frontend_.fillTimeouts();
        if (!r.valid) {
            ++invalid_windows_;
        } else {
            ++valid_windows_;
            if (r.gated)
                ++gated_windows_;
            else {
                infer_ms_sum_ += r.infer_ms;
                infer_ms_max_ = std::max(infer_ms_max_, r.infer_ms);
                ++infer_n_;
            }
            if (r.alarm) {
                ++alarm_count_;
                alarms_.emplace_back(r.end, r.score);
                alarm_wall_ms_.push_back(wallMs());
                alarm_session_t_.push_back(r.end - session_t0_);
                while (alarms_.size() > 20) {
                    alarms_.pop_front();
                    alarm_wall_ms_.pop_front();
                    alarm_session_t_.pop_front();
                }
            }
        }
    }
    if (on_window_)
        on_window_(r);
}

std::string FallDetector::snapshotJson(double trace_s) const {
    size_t qdepth = 0;
    {
        std::lock_guard<std::mutex> lk(q_mutex_);
        qdepth = queue_.size();
    }
    std::lock_guard<std::mutex> sl(s_mutex_);
    const DecisionConfig &dc = model_.config();
    const bool is_v11 = !is_121_ && (model_.modelVersion() >= 2);
    const char *mid = is_121_ ? "v121" : (is_v11 ? "v11" : "v10");
    const char *mname = is_121_ ? "Fall 1.2.1" : (is_v11 ? "DeFallNet V1.1" : "DeFallNet V1.0");
    const double tau_val = is_121_ ? static_cast<double>(model_121_.limit()) : static_cast<double>(dc.tau);
    const bool coh_sup = !is_121_ && model_.supportsCoherenceGate();
    const bool dop_sup = !is_121_;
    std::ostringstream o;
    o << "{\"enabled\":" << (ready() ? "true" : "false") << ",\"running\":" << (running_ ? "true" : "false")
      << ",\"model_id\":\"" << mid << "\""
      << ",\"model\":\"" << mname << "\""
      << ",\"score_unit\":\"" << (is_121_ ? "logit" : "prob") << "\""
      << ",\"carrier_hz\":" << num(is_121_ ? 2.412e9 : model_.carrierHz(), 0)
      << ",\"coherence_supported\":" << (coh_sup ? "true" : "false")
      << ",\"doppler_supported\":" << (dop_sup ? "true" : "false")
      << ",\"shadow_supported\":true"
      << ",\"tau\":" << num(tau_val, is_121_ ? 4 : 2) << ",\"gate_coh_db\":" << num(dc.gate_coh_db, 2)
      << ",\"rule\":\"" << (is_121_ ? "peak" : (std::to_string(dc.rule_m) + "/" + std::to_string(dc.rule_n)))
      << "\",\"refractory_s\":" << num(is_121_ ? Fall121Engine::kSilentS : dc.refractory_s, 1)
      << ",\"coherence_gate\":" << ((coh_sup && (gates() & Coherence)) ? "true" : "false")
      << ",\"doppler_gate\":" << ((dop_sup && (gates() & Doppler)) ? "true" : "false")
      << ",\"shadow_gate\":" << ((gates() & Shadow) ? "true" : "false")
      << ",\"doppler_gate_db\":" << num(cfg_.gate_db, 1);
    if (has_last_) {
        o << ",\"last\":{\"t_end\":" << num(last_.end, 3) << ",\"valid\":" << (last_.valid ? "true" : "false")
          << ",\"reason\":\"" << last_.reason << "\",\"packets\":" << last_.packets
          << ",\"max_gap_s\":" << num(last_.max_gap_s, 3) << ",\"gated\":" << (last_.gated ? "true" : "false")
          << ",\"doppler_peak_db\":" << num(last_.doppler_peak_db, 2) << ",\"prob\":" << num(last_.prob_raw)
          << ",\"score\":" << num(last_.score) << ",\"coh_peak_db\":" << num(last_.coh_peak, 3)
          << ",\"votes\":" << last_.votes << ",\"alarm\":" << (last_.alarm ? "true" : "false")
          << ",\"infer_ms\":" << num(last_.infer_ms, 2) << "}";
    } else {
        o << ",\"last\":null";
    }
    o << ",\"alarms\":[";
    for (size_t i = 0; i < alarms_.size(); ++i)
        o << (i ? "," : "") << "{\"t\":" << num(alarms_[i].first, 3) << ",\"score\":" << num(alarms_[i].second)
          << ",\"wall_ms\":" << alarm_wall_ms_[i] << ",\"session_t\":" << num(alarm_session_t_[i], 2) << "}";
    o << "],\"stats\":{\"packets\":" << packets_ << ",\"queue_depth\":" << qdepth << ",\"queue_peak\":" << queue_peak_
      << ",\"queue_drops\":" << queue_drops_ << ",\"valid_windows\":" << valid_windows_
      << ",\"invalid_windows\":" << invalid_windows_ << ",\"gated_windows\":" << gated_windows_
      << ",\"inferences\":" << infer_n_ << ",\"skipped_backlog\":" << skipped_backlog_ << ",\"gaps\":" << gaps_
      << ",\"alarms\":" << alarm_count_ << ",\"infer_ms_avg\":" << num(infer_n_ ? infer_ms_sum_ / infer_n_ : 0.0, 2)
      << ",\"infer_ms_max\":" << num(infer_ms_max_, 2) << ",\"frontend_fill_timeouts\":" << fill_timeouts_
      << "}";
    if (trace_s > 0.0) {
        o << ",\"t\":" << num(stream_t_, 3) << ",\"t0\":" << num(session_t0_, 3) << ",\"session\":" << session_id_
          << ",\"rate_hz\":" << num(rate_hz_, 1) << ",\"filtered\":[";
        bool first = true;
        for (const auto &p : filtered_) {
            if (p.first < stream_t_ - trace_s)
                continue;
            o << (first ? "" : ",") << "[" << num(p.first, 2) << "," << num(p.second, 3) << "]";
            first = false;
        }
        o << "],\"history\":[";
        first = true;
        for (const HistPoint &h : history_) {
            if (h.t < stream_t_ - 60.0)
                continue;
            o << (first ? "" : ",") << "[" << num(h.t, 2) << "," << num(h.score, 4) << "," << int(h.flags) << "]";
            first = false;
        }
        // Keep history compatible with older dashboards. Each point in predictions
        // contains chip time, probability, score after coherence, flags and votes.
        o << "],\"predictions\":[";
        first = true;
        for (const auto &h : history_) {
            if (h.t < stream_t_ - 60.0) continue;
            o << (first ? "" : ",") << "[" << num(h.t, 3) << ",";
            if ((h.flags & 3) == 1)
                o << num(h.probability, 5) << "," << num(h.score, 5);
            else
                o << "null,null";
            o << "," << int(h.flags) << "," << h.votes << "]";
            first = false;
        }
        o << "]";
    }
    o << "}";
    return o.str();
}

}  // namespace fall
