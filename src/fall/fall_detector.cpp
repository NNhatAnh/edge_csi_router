#include "fall/fall_detector.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace fall {
namespace {
long long wallMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}
std::string num(double v, int prec = 4) {
    if (!std::isfinite(v))
        return "null";
    char b[48];
    std::snprintf(b, sizeof(b), "%.*f", prec, v);
    return b;
}
}  // namespace

void FallDetector::start() {
    running_=true;
    worker_=std::thread(&FallDetector::run,this);
}

void FallDetector::stop() {
    {
        std::lock_guard<std::mutex> lock(q_mutex_);
        running_=false;
    }
    q_cv_.notify_all();
    if (worker_.joinable()) worker_.join();
}

bool FallDetector::submitShared100Hz(double t, const Row &row, EnergySamples energy) {
    std::lock_guard<std::mutex> lock(q_mutex_);
    if (!running_ || queue_.size()>=2048) { ++queue_drops_; return false; }
    queue_.push_back({t,row,std::move(energy)});
    if (queue_.size()>queue_peak_) queue_peak_=queue_.size();
    q_cv_.notify_one();
    return true;
}

void FallDetector::run() {
    Fall13Engine engine(*model_,*gate_);
    while (running_) {
        Pending item;
        {
            std::unique_lock<std::mutex> lock(q_mutex_);
            q_cv_.wait(lock,[this]{return !running_ || !queue_.empty();});
            if (!running_) return;
            item=std::move(queue_.front());
            queue_.pop_front();
        }
        auto &[t,row,energy]=item;
        auto decisions=engine.push(t,row,energy);
        if (!rate_times_.empty() && t<rate_times_.back()) rate_times_.clear();
        rate_times_.push_back(t);
        while (rate_times_.front() < t - 2.0)
            rate_times_.pop_front();
        const double span = rate_times_.back() - rate_times_.front();
        uint64_t pkt_idx = 0;
        {
            std::lock_guard<std::mutex> sl(s_mutex_);
            if (packets_ && std::abs(t-stream_t_-.01)>.005) ++gaps_;
            if (!packets_ || t<stream_t_) {
                session_t0_=t;
                ++session_id_;
                history_.clear();
                filtered_.clear();
            }
            pending_=engine.waiting();
            pending_score_=engine.pendingScore();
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
        for (const auto &r:decisions) record(r);
    }
}

void FallDetector::record(const WindowResult &r) {
    {
        std::lock_guard<std::mutex> sl(s_mutex_);
        last_ = r;
        has_last_ = true;
        history_.push_back({r.end,r.score,uint8_t((r.valid?1:0)|(r.alarm?4:0)),r.score,0});
        while (!history_.empty() && history_.front().t < r.end - 120.0)
            history_.pop_front();
        if (r.valid) ++valid_windows_;
        else ++invalid_windows_;
        if (r.reason=="energy_low" || r.reason=="energy_missing") ++gated_windows_;
        infer_ms_sum_+=r.infer_ms;
        infer_ms_max_=std::max(infer_ms_max_,r.infer_ms);
        ++infer_n_;
        const auto event_ms = (r.model_hit || r.alarm) ? wallMs() : 0;
        if (r.model_hit) {
            energy_events_.push_back({event_ms, r});
            if (energy_events_.size() > 20) energy_events_.pop_front();
        }
        if (r.alarm) {
            ++alarm_count_;
            alarms_.emplace_back(r.end, r.score);
            alarm_wall_ms_.push_back(event_ms);
            alarm_session_t_.push_back(r.end - session_t0_);
            while (alarms_.size() > 20) {
                alarms_.pop_front();
                alarm_wall_ms_.pop_front();
                alarm_session_t_.pop_front();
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
    std::ostringstream o;
    o << std::boolalpha << "{\"enabled\":true,\"running\":" << running_.load()
      << ",\"model_id\":\"" << model_->id << "\",\"model\":\"" << model_->name
      << "\",\"score_unit\":\"logit\",\"tau\":" << num(model_->tau,6)
      << ",\"rule\":\"peak\",\"refractory_s\":" << model_->silence
      << ",\"pending\":" << pending_ << ",\"pending_score\":" << (pending_?num(pending_score_):"null")
      << ",\"decision_after_peak_s\":" << model_->delay
      << ",\"energy_gate\":" << gate_->load();
    auto appendEnergy = [&](const WindowResult &r) {
        o << ",\"model_hit\":" << (r.model_hit ? "true" : "false")
          << ",\"peak_t\":" << num(r.peak_t, 4)
          << ",\"energy_db\":" << (r.energy_peak_db < 0 ? "null" : num(r.energy_peak_db, 7))
          << ",\"energy_gate\":" << r.energy_gate
          << ",\"still_share\":" << (r.still_share<0?"null":num(r.still_share))
          << ",\"burst_s\":" << (r.burst_s<0?"null":num(r.burst_s,1))
          << ",\"before_db\":" << (r.burst_s<0?"null":num(r.before_db,2))
          << ",\"energy_pass\":" << (r.energy_peak_db >= kEnergyDb ? "true" : "false");
    };
    {
        o << ",\"energy_threshold_db\":" << num(kEnergyDb, 1)
          << ",\"energy_radius_s\":" << num(0.5, 1)
          << ",\"energy_events\":[";
        bool first = true;
        for (const auto &ev : energy_events_) {
            const auto &r = ev.result;
            if (!first) o << ',';
            first = false;
            o << "{\"wall_ms\":" << ev.wall_ms << ",\"t\":" << num(r.end, 4)
              << ",\"score\":" << num(r.score) << ",\"alarm\":" << (r.alarm ? "true" : "false")
              << ",\"reason\":\"" << r.reason << "\"";
            appendEnergy(r);
            o << '}';
        }
        o << ']';
    }
    if (has_last_) {
        o << ",\"last\":{\"t_end\":" << num(last_.end, 3) << ",\"valid\":" << (last_.valid ? "true" : "false")
          << ",\"reason\":\"" << last_.reason << "\",\"score\":" << num(last_.score)
          << ",\"prob\":" << num(last_.score) << ",\"alarm\":" << last_.alarm
          << ",\"infer_ms\":" << num(last_.infer_ms, 2);
        appendEnergy(last_);
        o << "}";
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
      << ",\"infer_ms_max\":" << num(infer_ms_max_, 2)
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
