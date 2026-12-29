// Standalone DeFallNet V1.0 service for up to ten targets on one raw CFR stream.
#include "csi_parser.hpp"
#include "fall/alarm_merge.hpp"
#include "fall/fall_detector.hpp"
#include "fall/shadow_filter.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cctype>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <iomanip>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace {

constexpr size_t kMaxLinks = 10;
constexpr size_t kMaxEvents = 50;

struct Options {
    int port = 5245;
    std::string daemon_host = "127.0.0.1";
    int daemon_port = 5243;
    std::string model = "/root/defall_multi/models/defallnet_v1.bin";
    std::string model_v121;
    std::string default_model = "v121";
    std::string web_dir = "/root/defall_multi/web";
    bool gate = true;
    double gate_db = 4.5;
    std::string replay;    // test: play a recorded raw.bin instead of the daemon stream
    double replay_speed = 1.0;
    int replay_loops = 1;
    double merge_s = 10.0;
    bool drop_unpaired = false;
    std::vector<std::string> replay_macs;
};

std::atomic<bool> g_running{true};
void onSignal(int) { g_running = false; }

const auto g_mono_t0 = std::chrono::steady_clock::now();
double monoSec() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - g_mono_t0).count();
}

long long wallMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
        .count();
}

// ------------------------------------------------------------------ sockets
int connectTo(const std::string &host, int port, int timeout_ms) {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;
    timeval tv{timeout_ms / 1000, (timeout_ms % 1000) * 1000};
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port));
    if (::inet_pton(AF_INET, host.c_str(), &addr.sin_addr) != 1 ||
        ::connect(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

bool sendAll(int fd, const std::string &data) {
    size_t off = 0;
    while (off < data.size()) {
        const ssize_t n = ::send(fd, data.data() + off, data.size() - off, MSG_NOSIGNAL);
        if (n <= 0)
            return false;
        off += static_cast<size_t>(n);
    }
    return true;
}

// One request/response to the daemon (Connection: close). Returns the HTTP status, or 0 on failure.
int httpCall(const Options &o, const std::string &method, const std::string &path, const std::string &body,
             std::string &out_body, std::string &out_type) {
    const int fd = connectTo(o.daemon_host, o.daemon_port, 4000);
    if (fd < 0)
        return 0;
    std::string req = method + " " + path + " HTTP/1.1\r\nHost: " + o.daemon_host + "\r\nConnection: close\r\n";
    if (method == "POST")
        req += "Content-Type: application/json\r\nContent-Length: " + std::to_string(body.size()) + "\r\n";
    req += "\r\n" + body;
    std::string resp;
    if (sendAll(fd, req)) {
        char buf[8192];
        ssize_t n;
        while ((n = ::recv(fd, buf, sizeof(buf), 0)) > 0 && resp.size() < (4u << 20))
            resp.append(buf, static_cast<size_t>(n));
    }
    ::close(fd);
    const size_t hdr_end = resp.find("\r\n\r\n");
    if (resp.compare(0, 5, "HTTP/") != 0 || hdr_end == std::string::npos)
        return 0;
    const int status = std::atoi(resp.c_str() + resp.find(' ') + 1);
    out_body = resp.substr(hdr_end + 4);
    out_type = "application/json; charset=utf-8";
    const std::string head = resp.substr(0, hdr_end);
    const size_t ct = head.find("Content-Type:");
    if (ct != std::string::npos) {
        const size_t e = head.find("\r\n", ct);
        out_type = head.substr(ct + 13, e - ct - 13);
        while (!out_type.empty() && out_type[0] == ' ')
            out_type.erase(0, 1);
    }
    return status;
}

// Field readers for the daemon's status, including its array of target objects.
size_t jsonValue(const std::string &js, const std::string &key) {
    const std::string quoted = "\"" + key + "\"";
    size_t pos = js.find(quoted);
    if (pos == std::string::npos)
        return pos;
    pos = js.find_first_not_of(" \t\r\n", pos + quoted.size());
    if (pos == std::string::npos || js[pos] != ':')
        return std::string::npos;
    return js.find_first_not_of(" \t\r\n", pos + 1);
}

size_t jsonStringEnd(const std::string &js, size_t pos) {
    while (++pos < js.size()) {
        if (js[pos] == '"')
            return pos;
        if (js[pos] == '\\')
            ++pos;
    }
    return std::string::npos;
}

std::string jsonString(const std::string &js, const std::string &key) {
    const size_t pos = jsonValue(js, key);
    if (pos == std::string::npos || js[pos] != '"')
        return "";
    const size_t end = jsonStringEnd(js, pos);
    return end == std::string::npos ? "" : js.substr(pos + 1, end - pos - 1);
}

bool jsonBool(const std::string &js, const std::string &key) {
    const size_t pos = jsonValue(js, key);
    return pos != std::string::npos && js.compare(pos, 4, "true") == 0;
}

std::string lower(std::string s) {
    for (char &c : s)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    return s;
}

bool normalizeMac(std::string &mac) {
    if (mac.size() != 17)
        return false;
    for (size_t i = 0; i < mac.size(); ++i) {
        const auto c = static_cast<unsigned char>(mac[i]);
        if (i % 3 == 2 ? c != ':' : !std::isxdigit(c))
            return false;
    }
    mac = lower(mac);
    return true;
}

std::string urlDecode(const std::string &s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '+') {
            out.push_back(' ');
        } else if (s[i] == '%' && i + 2 < s.size() &&
                   std::isxdigit(static_cast<unsigned char>(s[i + 1])) &&
                   std::isxdigit(static_cast<unsigned char>(s[i + 2]))) {
            const char hex[3] = {s[i + 1], s[i + 2], '\0'};
            out.push_back(static_cast<char>(std::strtoul(hex, nullptr, 16)));
            i += 2;
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

std::string formValue(const std::string &body, const std::string &key) {
    size_t pos = 0;
    while (pos <= body.size()) {
        size_t amp = body.find('&', pos);
        if (amp == std::string::npos)
            amp = body.size();
        const size_t eq = body.find('=', pos);
        if (eq != std::string::npos && eq < amp &&
            urlDecode(body.substr(pos, eq - pos)) == key) {
            return urlDecode(body.substr(eq + 1, amp - eq - 1));
        }
        if (amp == body.size())
            break;
        pos = amp + 1;
    }
    return "";
}

bool parseRoleStrict(const std::string &raw, fall::TxElevation &out) {
    const std::string s = lower(raw);
    if (s == "auto") {
        out = fall::TxElevation::Auto;
        return true;
    }
    if (s == "high") {
        out = fall::TxElevation::High;
        return true;
    }
    if (s == "low") {
        out = fall::TxElevation::Low;
        return true;
    }
    return false;
}

std::vector<std::string> jsonTargets(const std::string &js) {
    std::vector<std::string> targets;
    size_t pos = jsonValue(js, "targets");
    if (pos == std::string::npos || js[pos] != '[')
        return targets;
    size_t start = 0, depth = 0;
    while (++pos < js.size()) {
        if (js[pos] == '"') {
            pos = jsonStringEnd(js, pos);
            if (pos == std::string::npos)
                break;
        } else if (js[pos] == '{') {
            if (depth++ == 0)
                start = pos;
        } else if (js[pos] == '}' && depth > 0) {
            if (--depth == 0) {
                std::string mac = jsonString(js.substr(start, pos + 1 - start), "mac");
                if (normalizeMac(mac) && std::find(targets.begin(), targets.end(), mac) == targets.end())
                    targets.push_back(mac);
            }
        } else if (js[pos] == ']' && depth == 0) {
            break;
        }
    }
    return targets;
}

// ------------------------------------------------------------------ shared state
struct ShadowEventRecord {
    double t_peak_s = 0.0;
    double t_eval_s = 0.0;
    long long wall_ms = 0;
    float fall_score = 0.0f;
    bool blocked = false;
    fall::ShadowInspect inspect{};
    fall::FusedShadowMetrics fused{};
};

struct Link {
    explicit Link(const std::string &key) : mac(key) {}
    ~Link() { detector.stop(); }

    const std::string mac;
    bool replay_mode = false;
    uint64_t frames = 0, accepted = 0, rejected_shape = 0, submit_full = 0;
    std::atomic<uint64_t> windows{0}, alarms{0}, shadow_blocked{0};
    double shared_since_t = -1.0;
    std::atomic<double> shared_to_wall_offset{0.0};
    std::atomic<bool> has_shared_offset{false};
    fall::FallDetector detector;
    fall::ShadowTracker shadow;

    mutable std::mutex shadow_m;
    fall::ShadowMetrics last_shadow{};
    fall::FusedShadowMetrics last_shadow_fused{};
    bool last_shadow_from_alarm = false;
    bool last_shadow_blocked = false;
    double last_shadow_eval_t = -1.0;
    std::deque<ShadowEventRecord> shadow_events;
};

std::string shadowFusedJson(const fall::FusedShadowMetrics &f, bool configured = false) {
    std::ostringstream oss;
    oss << std::fixed
        << "{\"active\":" << (f.active ? "true" : "false")
        << ",\"configured\":" << (configured ? "true" : "false")
        << ",\"pass\":" << (f.pass ? "true" : "false")
        << ",\"score\":" << std::setprecision(4) << f.score
        << ",\"low_score\":" << std::setprecision(4) << f.low_score
        << ",\"high_block\":" << std::setprecision(4) << f.high_block
        << ",\"high_clear\":" << std::setprecision(4) << f.high_clear << "}";
    return oss.str();
}

std::string shadowJsonFor(const Link &link, bool replay_mode) {
    fall::ShadowMetrics sm;
    fall::FusedShadowMetrics fused{};
    bool from_alarm = false;
    bool blocked = false;
    const double now_t = replay_mode ? link.shadow.lastTime() : monoSec();
    {
        std::lock_guard<std::mutex> lk(link.shadow_m);
        const bool recent_alarm = link.last_shadow_from_alarm && link.last_shadow_eval_t >= 0.0 &&
                                  (now_t - link.last_shadow_eval_t) <= 8.0;
        if (recent_alarm) {
            sm = link.last_shadow;
            fused = link.last_shadow_fused;
            from_alarm = true;
            blocked = link.last_shadow_blocked;
        }
    }
    if (!from_alarm && now_t > 0.0) {
        sm = link.shadow.latestPreview(now_t);
    }
    const fall::TxElevation role = sm.ready ? sm.role : link.shadow.elevation();
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(4)
        << "{\"ready\":" << (sm.ready ? "true" : "false")
        << ",\"role\":\"" << fall::txElevationToString(role) << "\""
        << ",\"score\":" << sm.score
        << ",\"rssi_drop_db\":" << std::setprecision(2) << sm.rssi_drop_db
        << ",\"los_drop\":" << std::setprecision(3) << sm.los_drop
        << ",\"tone_shift\":" << std::setprecision(3) << sm.tone_shift
        << ",\"pass\":" << (sm.pass ? "true" : "false")
        << ",\"from_alarm\":" << (from_alarm ? "true" : "false")
        << ",\"blocked\":" << (blocked ? "true" : "false")
        << ",\"blocked_count\":" << link.shadow_blocked.load()
        << ",\"fused\":" << shadowFusedJson(fused, fused.active)
        << ",\"pre_samples\":" << sm.pre_samples
        << ",\"post_samples\":" << sm.post_samples << "}";
    return oss.str();
}

struct ShadowHub {
    // Leaf lock shared only to evaluate peer High/Low links without acquiring g_cap.m.
    // updateLinks() clears this table before destroying any Link (~Link() joins detector worker).
    std::mutex m;
    std::vector<Link *> links;

    void setLinks(std::vector<Link *> next) {
        std::lock_guard<std::mutex> lk(m);
        links = std::move(next);
    }

    fall::FusedShadowMetrics evaluateFusion(const Link *self, const fall::ShadowMetrics &self_sm,
                                            double t_peak) {
        if (!self_sm.ready || self_sm.role == fall::TxElevation::Auto)
            return {};
        std::lock_guard<std::mutex> lk(m);
        bool have_peer = false;
        fall::ShadowMetrics best_peer{};
        float best_rank = -1.0f;
        for (Link *peer : links) {
            if (!peer || peer == self)
                continue;
            const fall::TxElevation pr = peer->shadow.elevation();
            if (self_sm.role == fall::TxElevation::Low && pr != fall::TxElevation::High)
                continue;
            if (self_sm.role == fall::TxElevation::High && pr != fall::TxElevation::Low)
                continue;
            const fall::ShadowMetrics pm = peer->shadow.evaluate(t_peak);
            if (!pm.ready)
                continue;
            const float rank = (pr == fall::TxElevation::Low)
                                   ? pm.score
                                   : (std::abs(pm.rssi_drop_db) + pm.tone_shift * 10.0f);
            if (!have_peer || rank > best_rank) {
                have_peer = true;
                best_peer = pm;
                best_rank = rank;
            }
        }
        if (!have_peer)
            return {};
        return (self_sm.role == fall::TxElevation::Low)
                   ? fall::ShadowTracker::fuseHighLow(self_sm, best_peer)
                   : fall::ShadowTracker::fuseHighLow(best_peer, self_sm);
    }
};

struct StoppedShadowLink {
    std::string mac;
    uint64_t shadow_blocked = 0;
    double anchor_t = -1.0;
    fall::ShadowArchive archive;
    std::deque<ShadowEventRecord> events;
};

struct Capture {
    // Status, link ownership and ingest counters share this lock. Detector callbacks never take it.
    std::mutex m;
    std::string json = "null";
    bool daemon_ok = false, running = false, multi = false, strict_80 = false;
    std::string session_id, target_mac, profile, stopped_trace, stopped_shadow;
    std::string active_model = "v121";
    std::string links_model;
    std::vector<std::string> targets;
    std::vector<std::unique_ptr<Link>> links;
    std::vector<StoppedShadowLink> stopped_shadow_links;
    std::unordered_map<std::string, fall::TxElevation> role_by_mac;
    uint64_t policy_gen = 0;
};

struct Ingest {
    std::atomic<bool> connected{false};
    std::atomic<uint64_t> bytes{0}, reconnects{0};
    uint64_t frames = 0, accepted = 0, rejected_shape = 0, rejected_mac = 0, parser_resets = 0;
    std::string last_other_mac;
    CSIParser::Stats parser_stats;
};

using ParserStat = uint64_t CSIParser::Stats::*;
constexpr std::pair<const char *, ParserStat> kParserStats[] = {
    {"frames_valid", &CSIParser::Stats::frames_valid},
    {"frames_filtered_mac", &CSIParser::Stats::frames_filtered_mac},
    {"frames_incomplete", &CSIParser::Stats::frames_incomplete},
    {"tsf_duplicates", &CSIParser::Stats::tsf_duplicates},
    {"tsf_resets", &CSIParser::Stats::tsf_resets},
    {"frame_sync_drops", &CSIParser::Stats::frame_sync_drops},
    {"frames_wmi_paired", &CSIParser::Stats::frames_wmi_paired},
    {"frames_relabelled", &CSIParser::Stats::frames_relabelled},
    {"frames_unpaired", &CSIParser::Stats::frames_unpaired},
};

Capture g_cap;
ShadowHub g_shadow_hub;
Ingest g_in;
std::atomic<unsigned> g_gates{fall::Doppler | fall::Coherence};
fall::FallDetector g_idle;
fall::FallDetector g_idle_v10;
fall::FallDetector g_idle_v121;
bool g_has_v10 = false;
bool g_has_v121 = false;

class Events {
  public:
    explicit Events(double merge_s) : merge_s_(merge_s), active_(merge_s) {}

    void add(const std::string &mac, double t) {
        std::lock_guard<std::mutex> lk(m_);
        // A late callback can belong to a recently closed event. Use the same chip-time
        // comparison as AlarmMerger and prefer the closest matching event.
        fall::AlarmMerger *match = nullptr;
        double nearest = merge_s_;
        for (auto it = recent_.rbegin(); it != recent_.rend(); ++it) {
            const double distance = std::abs(t - it->events().back().t_last);
            if (distance <= merge_s_ && (!match || distance < nearest)) {
                nearest = distance;
                match = &*it;
            }
        }
        if (match) {
            match->add(mac, t);
            return;
        }
        active_.add(mac, t);
        recent_.push_back(std::move(active_));
        active_ = fall::AlarmMerger(merge_s_);
        if (recent_.size() > kMaxEvents)
            recent_.pop_front();
    }

    std::vector<fall::AlarmMerger::Event> snapshot() {
        std::lock_guard<std::mutex> lk(m_);
        std::vector<fall::AlarmMerger::Event> result;
        for (const auto &merger : recent_)
            result.push_back(merger.events().back());
        return result;
    }

  private:
    const double merge_s_;
    std::mutex m_;
    fall::AlarmMerger active_;
    std::deque<fall::AlarmMerger> recent_;
};

fall::FallConfig detectorConfig(const Options &o) {
    fall::FallConfig cfg;
    cfg.runtime_gates = &g_gates;
    cfg.doppler_gate = o.gate;
    cfg.gate_db = o.gate_db;
    return cfg;
}

std::string modelPathFor(const Options &o, const std::string &id) {
    return (id == "v121" && !o.model_v121.empty()) ? o.model_v121 : o.model;
}

const fall::FallDetector &idleFor(const std::string &id) {
    if (id == "v121" && g_has_v121) return g_idle_v121;
    if (id == "v10" && g_has_v10) return g_idle_v10;
    return g_idle;
}

std::string availableModelsJsonLocked() {
    std::ostringstream oss;
    oss << ",\"active_model\":\"" << escapeJsonString(g_cap.active_model) << "\""
        << ",\"available_models\":["
        << "{\"id\":\"v121\",\"name\":\"Fall 1.2.1\",\"label\":\"Fall 1.2.1 (Mặc định · 2.4 GHz BW20)\","
        << "\"ready\":" << (g_has_v121 ? "true" : "false")
        << ",\"tau\":" << (g_has_v121 ? g_idle_v121.model121().limit() : 1.3098f)
        << ",\"score_unit\":\"logit\",\"carrier_mhz\":2412,\"coherence_supported\":false,\"doppler_supported\":false,\"experimental_20mhz\":false},"
        << "{\"id\":\"v10\",\"name\":\"DeFallNet V1.0\",\"label\":\"DeFallNet V1.0 (Cũ · 5 GHz 80 MHz)\","
        << "\"ready\":" << (g_has_v10 ? "true" : "false")
        << ",\"tau\":" << (g_has_v10 ? g_idle_v10.model().config().tau : 0.40f)
        << ",\"score_unit\":\"prob\",\"carrier_mhz\":5200,\"coherence_supported\":true,\"doppler_supported\":true,\"experimental_20mhz\":true}"
        << "]";
    return oss.str();
}

// Caller holds g_cap.m. Keep existing workers for targets that remain selected.
void updateLinks(const Options &o, Events &events) {
    std::vector<std::string> keys;
    if (g_cap.running) {
        if (g_cap.multi)
            keys.assign(g_cap.targets.begin(), g_cap.targets.begin() + std::min(kMaxLinks, g_cap.targets.size()));
        else
            keys.push_back(g_cap.target_mac);
    }

    const bool model_changed = (g_cap.links_model != g_cap.active_model);
    if (!model_changed && keys.size() == g_cap.links.size() &&
        std::equal(keys.begin(), keys.end(), g_cap.links.begin(),
                   [](const auto &key, const auto &link) { return key == link->mac; }))
        return;

    std::vector<std::unique_ptr<Link>> next;
    for (const auto &mac : keys) {
        if (model_changed) {
            next.push_back(nullptr);
            continue;
        }
        const auto it = std::find_if(g_cap.links.begin(), g_cap.links.end(),
                                     [&](const auto &link) { return link && link->mac == mac; });
        next.push_back(it == g_cap.links.end() ? nullptr : std::move(*it));
    }
    g_shadow_hub.setLinks({});
    g_cap.links.clear();  // Stop departed workers before starting replacements.
    g_cap.links_model = g_cap.active_model;
    const std::string mpath = modelPathFor(o, g_cap.active_model);
    for (size_t i = 0; i < keys.size(); ++i) {
        if (next[i])
            continue;
        auto link = std::make_unique<Link>(keys[i]);
        link->replay_mode = !o.replay.empty();
        if (const auto it = g_cap.role_by_mac.find(keys[i]); it != g_cap.role_by_mac.end())
            link->shadow.setElevation(it->second);
        std::string err;
        if (!link->detector.init(mpath, detectorConfig(o), err)) {
            std::fprintf(stderr, "[defall_multi] cannot load %s for %s: %s\n", mpath.c_str(),
                         link->mac.c_str(), err.c_str());
            continue;
        }
        const bool replay_mode = !o.replay.empty();
        link->detector.setAlarmFilter([ptr = link.get(), replay_mode](const fall::WindowResult &r) {
            const bool is_121 = ptr->detector.isFall121();
            const double now_t = replay_mode ? r.end : monoSec();
            double t_peak = 0.0;
            if (replay_mode) {
                t_peak = is_121 ? (r.start + 5.0) : (r.end - 2.5);
            } else if (is_121 && ptr->has_shared_offset.load()) {
                t_peak = (r.start + 5.0) + ptr->shared_to_wall_offset.load();
            } else {
                const double back_s = is_121 ? std::max(0.0, r.end - (r.start + 5.0)) : 2.5;
                t_peak = now_t - back_s;
            }
            const fall::ShadowInspect si = ptr->shadow.inspect(t_peak);
            const fall::ShadowMetrics &sm = si.metrics;
            const fall::FusedShadowMetrics fused = g_shadow_hub.evaluateFusion(ptr, sm, t_peak);
            const bool shadow_gate_on = (g_gates.load() & fall::Shadow) != 0;
            const bool eval_pass = fused.active ? fused.pass : sm.pass;
            const bool blocked = shadow_gate_on && sm.ready && !eval_pass;
            {
                std::lock_guard<std::mutex> lk(ptr->shadow_m);
                ptr->last_shadow = sm;
                ptr->last_shadow_fused = fused;
                ptr->last_shadow_from_alarm = true;
                ptr->last_shadow_blocked = blocked;
                ptr->last_shadow_eval_t = now_t;
                ShadowEventRecord ev;
                ev.t_peak_s = t_peak;
                ev.t_eval_s = now_t;
                ev.wall_ms = wallMs();
                ev.fall_score = r.score;
                ev.blocked = blocked;
                ev.inspect = si;
                ev.fused = fused;
                ptr->shadow_events.push_back(std::move(ev));
                while (ptr->shadow_events.size() > 20)
                    ptr->shadow_events.pop_front();
            }
            if (blocked) {
                ++ptr->shadow_blocked;
                std::printf("[defall_multi] SHADOW_FILTERED mac=%s role=%s t=%.2f fall_score=%.3f shadow=%.3f fused=%.3f(active=%d) tone=%.2f rssi_drop=%.2fdB\n",
                            ptr->mac.c_str(), fall::txElevationToString(sm.role), r.end, r.score,
                            sm.score, fused.score, fused.active ? 1 : 0, sm.tone_shift, sm.rssi_drop_db);
                std::fflush(stdout);
                return false;
            }
            return true;
        });
        link->detector.setWindowCallback([ptr = link.get(), &events](const fall::WindowResult &r) {
            ++ptr->windows;
            if (r.alarm) {
                ++ptr->alarms;
                events.add(ptr->mac, r.end);
                std::printf("[defall_multi] ALARM mac=%s t=%.2f score=%.3f votes=%d\n",
                            ptr->mac.c_str(), r.end, r.score, r.votes);
                std::fflush(stdout);
            }
        });
        link->detector.start();
        next[i] = std::move(link);
    }
    std::vector<Link *> active_ptrs;
    for (auto &link : next) {
        if (link) {
            active_ptrs.push_back(link.get());
            g_cap.links.push_back(std::move(link));
        }
    }
    g_shadow_hub.setLinks(std::move(active_ptrs));
}

std::string shadowInspectJson(const fall::ShadowInspect &si) {
    const fall::ShadowMetrics &m = si.metrics;
    std::ostringstream oss;
    oss << std::fixed
        << "{\"ready\":" << (m.ready ? "true" : "false")
        << ",\"role\":\"" << fall::txElevationToString(m.role) << "\""
        << ",\"score\":" << std::setprecision(4) << m.score
        << ",\"rssi_drop_db\":" << std::setprecision(2) << m.rssi_drop_db
        << ",\"los_drop\":" << std::setprecision(3) << m.los_drop
        << ",\"tone_shift\":" << std::setprecision(3) << m.tone_shift
        << ",\"pass\":" << (m.pass ? "true" : "false")
        << ",\"pre_samples\":" << m.pre_samples
        << ",\"post_samples\":" << m.post_samples
        << ",\"pre_rssi_dbm\":" << std::setprecision(2) << si.pre_rssi_dbm
        << ",\"post_rssi_dbm\":" << std::setprecision(2) << si.post_rssi_dbm
        << ",\"pre_los_ratio\":" << std::setprecision(3) << si.pre_los_ratio
        << ",\"post_los_ratio\":" << std::setprecision(3) << si.post_los_ratio
        << ",\"pre_shape\":[";
    for (size_t i = 0; i < si.shape_len; ++i)
        oss << (i ? "," : "") << std::setprecision(3) << si.pre_shape[i];
    oss << "],\"post_shape\":[";
    for (size_t i = 0; i < si.shape_len; ++i)
        oss << (i ? "," : "") << std::setprecision(3) << si.post_shape[i];
    oss << "]}";
    return oss.str();
}

void captureStoppedShadowsLocked() {
    g_cap.stopped_shadow_links.clear();
    for (const auto &link : g_cap.links) {
        if (!link)
            continue;
        StoppedShadowLink sl;
        sl.mac = link->mac;
        sl.shadow_blocked = link->shadow_blocked.load();
        sl.archive = link->shadow.exportArchive();
        sl.anchor_t = link->replay_mode ? link->shadow.lastTime() : monoSec();
        if (sl.anchor_t <= 0.0)
            sl.anchor_t = sl.archive.last_t;
        {
            std::lock_guard<std::mutex> lk(link->shadow_m);
            sl.events = link->shadow_events;
        }
        g_cap.stopped_shadow_links.push_back(std::move(sl));
    }
}

fall::FusedShadowMetrics fusedShadowAtLocked(const std::string &self_mac, fall::TxElevation self_role,
                                             const fall::ShadowMetrics &self_sm, double t_peak) {
    bool has_low_role = (self_role == fall::TxElevation::Low);
    bool has_high_role = (self_role == fall::TxElevation::High);
    bool have_low_ready = (self_role == fall::TxElevation::Low && self_sm.ready);
    bool have_high_ready = (self_role == fall::TxElevation::High && self_sm.ready);
    fall::ShadowMetrics best_low = have_low_ready ? self_sm : fall::ShadowMetrics{};
    fall::ShadowMetrics best_high = have_high_ready ? self_sm : fall::ShadowMetrics{};
    float best_low_score = have_low_ready ? self_sm.score : -1.0f;
    float best_high_rank = have_high_ready
                               ? (std::abs(self_sm.rssi_drop_db) + self_sm.tone_shift * 10.0f)
                               : -1.0f;

    auto considerPeer = [&](const std::string &mac, fall::TxElevation pr, const fall::ShadowMetrics &pm) {
        if (mac == self_mac)
            return;
        if (pr == fall::TxElevation::Low) {
            has_low_role = true;
            if (pm.ready && (!have_low_ready || pm.score > best_low_score)) {
                have_low_ready = true;
                best_low = pm;
                best_low_score = pm.score;
            }
        } else if (pr == fall::TxElevation::High) {
            has_high_role = true;
            if (pm.ready) {
                const float rank = std::abs(pm.rssi_drop_db) + pm.tone_shift * 10.0f;
                if (!have_high_ready || rank > best_high_rank) {
                    have_high_ready = true;
                    best_high = pm;
                    best_high_rank = rank;
                }
            }
        }
    };

    if (!g_cap.links.empty()) {
        for (const auto &link : g_cap.links) {
            if (!link)
                continue;
            const fall::TxElevation pr = link->shadow.elevation();
            const fall::ShadowMetrics pm = (t_peak > 0.0) ? link->shadow.evaluate(t_peak) : fall::ShadowMetrics{};
            considerPeer(link->mac, pr, pm);
        }
    } else {
        for (const auto &sl : g_cap.stopped_shadow_links) {
            const fall::ShadowMetrics pm =
                (t_peak > 0.0) ? fall::ShadowTracker::evaluateArchive(sl.archive, t_peak) : fall::ShadowMetrics{};
            considerPeer(sl.mac, sl.archive.role, pm);
        }
    }
    if (!have_low_ready || !have_high_ready)
        return {};
    (void)has_low_role;
    (void)has_high_role;
    return fall::ShadowTracker::fuseHighLow(best_low, best_high);
}

std::string shadowDetailLocked(bool running, double span_s = 18.0) {
    span_s = std::clamp(span_s, 18.0, fall::ShadowTracker::kHistorySpanS);
    const size_t max_pts = (span_s > 65.0) ? 420 : ((span_s > 25.0) ? 240 : 120);

    bool has_low_role = false, has_high_role = false;
    bool have_low_ready = false, have_high_ready = false;
    fall::ShadowMetrics best_low{}, best_high{};
    float best_low_score = -1.0f, best_high_rank = -1.0f;
    double top_anchor = 0.0;

    std::ostringstream links_out;
    bool first = true;

    auto emitLink = [&](const std::string &mac, fall::TxElevation link_role, uint64_t blocked_cnt,
                        double now_t, double min_rel, const fall::ShadowInspect &live_insp_in,
                        const std::vector<fall::ShadowSeriesPoint> &series,
                        const std::deque<ShadowEventRecord> &evs) {
        if (link_role == fall::TxElevation::Low) has_low_role = true;
        if (link_role == fall::TxElevation::High) has_high_role = true;
        if (now_t > top_anchor) top_anchor = now_t;

        fall::ShadowInspect live_insp = live_insp_in;
        live_insp.metrics.role = link_role;
        if (live_insp.metrics.ready) {
            if (link_role == fall::TxElevation::Low && (!have_low_ready || live_insp.metrics.score > best_low_score)) {
                have_low_ready = true;
                best_low = live_insp.metrics;
                best_low_score = live_insp.metrics.score;
            }
            if (link_role == fall::TxElevation::High) {
                const float rank = std::abs(live_insp.metrics.rssi_drop_db) + live_insp.metrics.tone_shift * 10.0f;
                if (!have_high_ready || rank > best_high_rank) {
                    have_high_ready = true;
                    best_high = live_insp.metrics;
                    best_high_rank = rank;
                }
            }
        }
        links_out << (first ? "" : ",") << "{\"mac\":\"" << escapeJsonString(mac)
                  << "\",\"role\":\"" << fall::txElevationToString(link_role) << "\""
                  << ",\"shadow_blocked\":" << blocked_cnt
                  << ",\"t_anchor\":" << std::setprecision(4) << now_t
                  << ",\"min_rel\":" << std::setprecision(2) << min_rel
                  << ",\"inspect\":" << shadowInspectJson(live_insp)
                  << ",\"series\":[";
        for (size_t i = 0; i < series.size(); ++i) {
            const auto &p = series[i];
            links_out << (i ? "," : "") << "[" << std::setprecision(2) << (p.t_s - now_t)
                      << "," << std::setprecision(2) << p.rssi_dbm
                      << "," << std::setprecision(3) << p.los_ratio
                      << "," << std::setprecision(3) << p.score
                      << "," << std::setprecision(3) << p.tone_shift << "]";
        }
        links_out << "],\"events\":[";
        bool first_ev = true;
        for (const auto &ev : evs) {
            links_out << (first_ev ? "" : ",") << "{\"t_rel\":" << std::setprecision(2) << (ev.t_peak_s - now_t)
                      << ",\"wall_ms\":" << ev.wall_ms
                      << ",\"fall_score\":" << std::setprecision(3) << ev.fall_score
                      << ",\"blocked\":" << (ev.blocked ? "true" : "false")
                      << ",\"inspect\":" << shadowInspectJson(ev.inspect)
                      << ",\"fused\":" << shadowFusedJson(ev.fused, ev.fused.active) << "}";
            first_ev = false;
        }
        links_out << "]}";
        first = false;
    };

    if (!g_cap.links.empty()) {
        for (const auto &link : g_cap.links) {
            const double now_t = link->replay_mode ? link->shadow.lastTime() : monoSec();
            const auto bounds = link->shadow.timeBounds();
            const double min_rel = (now_t > 0.0 && bounds.first >= 0.0)
                                       ? std::max(-span_s, std::min(0.0, bounds.first - now_t))
                                       : 0.0;
            const fall::ShadowInspect live_insp =
                (now_t > 0.0) ? link->shadow.latestInspect(now_t) : fall::ShadowInspect{};
            const auto series = (now_t > 0.0) ? link->shadow.recentSeries(now_t, span_s, max_pts)
                                              : std::vector<fall::ShadowSeriesPoint>{};
            std::deque<ShadowEventRecord> evs;
            {
                std::lock_guard<std::mutex> lk(link->shadow_m);
                evs = link->shadow_events;
            }
            emitLink(link->mac, link->shadow.elevation(), link->shadow_blocked.load(),
                     now_t, min_rel, live_insp, series, evs);
        }
    } else if (!running && !g_cap.stopped_shadow_links.empty()) {
        for (const auto &sl : g_cap.stopped_shadow_links) {
            const double now_t = (sl.anchor_t > 0.0) ? sl.anchor_t : sl.archive.last_t;
            const double first_t = sl.archive.samples.empty() ? now_t : sl.archive.samples.front().t_s;
            const double min_rel = (now_t > 0.0)
                                       ? std::max(-span_s, std::min(0.0, first_t - now_t))
                                       : 0.0;
            const fall::ShadowInspect live_insp =
                (now_t > 0.0) ? fall::ShadowTracker::inspectArchive(sl.archive, now_t - 4.5)
                              : fall::ShadowInspect{};
            const auto series = (now_t > 0.0) ? fall::ShadowTracker::archiveSeries(sl.archive, now_t, span_s, max_pts)
                                              : std::vector<fall::ShadowSeriesPoint>{};
            emitLink(sl.mac, sl.archive.role, sl.shadow_blocked,
                     now_t, min_rel, live_insp, series, sl.events);
        }
    }

    const fall::FusedShadowMetrics fused =
        (have_low_ready && have_high_ready)
            ? fall::ShadowTracker::fuseHighLow(best_low, best_high)
            : fall::FusedShadowMetrics{};

    std::ostringstream out;
    out << std::fixed
        << "{\"session_id\":\"" << escapeJsonString(g_cap.session_id)
        << "\",\"running\":" << (running ? "true" : "false")
        << ",\"active_model\":\"" << escapeJsonString(g_cap.active_model)
        << "\",\"shadow_gate\":" << ((g_gates.load() & fall::Shadow) ? "true" : "false")
        << ",\"threshold\":" << std::setprecision(2) << fall::ShadowTracker::kDefaultThreshold
        << ",\"span_s\":" << std::setprecision(1) << span_s
        << ",\"max_span_s\":" << std::setprecision(1) << fall::ShadowTracker::kHistorySpanS
        << ",\"t_anchor\":" << std::setprecision(4) << top_anchor
        << ",\"fused\":" << shadowFusedJson(fused, has_low_role && has_high_role)
        << ",\"links\":[" << links_out.str() << "]}";
    return out.str();
}

// g_cap.m protects link lifetimes. Retain the final display buffer on stop
// without retaining workers or touching the detector decision path.
std::string traceLocked(bool running, double trace_s = -1.0) {
    const double want_s = (trace_s > 0.0) ? std::clamp(trace_s, 12.0, 60.0) : (running ? 12.0 : 60.0);
    std::ostringstream out;
    out << "{\"session_id\":\"" << escapeJsonString(g_cap.session_id)
        << "\",\"running\":" << (running ? "true" : "false")
        << availableModelsJsonLocked() << ",\"links\":[";
    bool first = true;
    for (const auto &link : g_cap.links) {
        out << (first ? "" : ",") << "{\"mac\":\"" << escapeJsonString(link->mac)
            << "\",\"shadow\":" << shadowJsonFor(*link, link->replay_mode)
            << ",\"snapshot\":" << link->detector.snapshotJson(want_s) << "}";
        first = false;
    }
    out << "]}";
    return out.str();
}

void statusLoop(const Options &o, Events &events) {
    while (g_running) {
        std::string body, type;
        const int st = httpCall(o, "GET", "/api/cfr", "", body, type);
        {
            std::lock_guard<std::mutex> lk(g_cap.m);
            g_cap.daemon_ok = (st == 200);
            if (st == 200 && !body.empty() && body[0] == '{') {
                const bool running = jsonBool(body, "running");
                const bool multi = jsonString(body, "capture_mode") == "multi";
                const bool strict_80 = jsonBool(body, "strict_80mhz");
                const std::string sid = jsonString(body, "session_id");
                const std::string mac = lower(jsonString(body, "target_mac"));
                const std::string profile = jsonString(body, "profile");
                auto targets = jsonTargets(body);
                if (running != g_cap.running || multi != g_cap.multi || sid != g_cap.session_id ||
                    mac != g_cap.target_mac || targets != g_cap.targets || profile != g_cap.profile ||
                    strict_80 != g_cap.strict_80)
                    ++g_cap.policy_gen;
                if (!running && g_cap.running) {
                    g_cap.stopped_trace = traceLocked(false);
                    captureStoppedShadowsLocked();
                    g_cap.stopped_shadow = shadowDetailLocked(false, 60.0);
                }
                if (running && sid != g_cap.session_id) {
                    g_cap.stopped_trace.clear();
                    g_cap.stopped_shadow.clear();
                    g_cap.stopped_shadow_links.clear();
                    g_cap.links.clear();
                }
                g_cap.running = running;
                g_cap.multi = multi;
                g_cap.strict_80 = strict_80;
                g_cap.session_id = sid;
                g_cap.target_mac = mac;
                g_cap.profile = profile;
                g_cap.targets = std::move(targets);
                g_cap.json = std::move(body);
                updateLinks(o, events);
            } else {
                g_cap.json = "null";
            }
        }
        for (int i = 0; i < 10 && g_running; ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

// Used on one input thread. Hold g_cap.m while configuring, parsing or accounting for drops.
class InputParser {
  public:
    void updatePolicy(const Options &o, bool replay = false) {
        if (generation_ == g_cap.policy_gen)
            return;
        generation_ = g_cap.policy_gen;
        parser_.reset();
        last_stats_ = {};
        ++g_in.parser_resets;
        CSIParser::Policy policy;
        if (g_cap.multi) {
            policy.target_macs = g_cap.targets;
            policy.require_target_mac = true;
        }
        (void)o; (void)replay;
        policy.recover_aux = true;
        policy.require_80mhz_3x212 = g_cap.strict_80;
        policy.require_complete_meta = g_cap.profile == "dataset";
        policy.deduplicate_tsf = g_cap.profile == "dataset";
        parser_.setPolicy(policy);
    }

    void feed(const uint8_t *data, size_t size, std::vector<CSIData> &frames) {
        if (parser_.feed(data, size, frames)) {
            accountStats();
        } else {
            // CSIParser resets its own stats on a pending-buffer overflow.
            ++g_in.parser_stats.frame_sync_drops;
            ++g_in.parser_resets;
            last_stats_ = {};
        }
    }

    void flush(std::vector<CSIData> &frames) {
        parser_.flush(frames);
        accountStats();
    }

  private:
    void accountStats() {
        const auto stats = parser_.getStats();
        for (const auto &[name, counter] : kParserStats)
            g_in.parser_stats.*counter += stats.*counter - last_stats_.*counter;
        const uint64_t filtered = stats.frames_filtered_mac - last_stats_.frames_filtered_mac;
        g_in.frames += filtered;
        g_in.rejected_mac += filtered;
        last_stats_ = stats;
    }

    CSIParser parser_;
    CSIParser::Stats last_stats_;
    uint64_t generation_ = ~0ull;
};

// 20 MHz adaptation is experimental. The 80 MHz model has not been retrained.
bool prepareAmp(const CSIData &f, fall::Amp &amp) {
    if (f.chains.empty() || f.chains.size() > 3 || f.invalid_iq) return false;
    const size_t tones = f.tonesPerChain();
    const bool native = f.channel_bw == 2 && tones == 212 && f.chains.size() == 3;
    const bool narrow = f.channel_bw == 0 && tones == 54;
    if (!native && !narrow) return false;
    for (size_t c = 0; c < 3; ++c) {
        // Missing receive chains reuse the last measured chain (experimental).
        const auto &src = f.chains[std::min(c, f.chains.size() - 1)].amplitudes;
        if (src.size() != tones || std::any_of(src.begin(), src.end(),
                [](float v) { return !std::isfinite(v); })) return false;
        if (native) std::copy(src.begin(), src.end(), amp[c].begin());
        else {
            // Preserve the measured 20 MHz spectrum in each 53-tone block.
            // This supplies the existing fixed model layout without mixing TXs.
            for (size_t t = 0; t < 53; ++t) {
                const double x = t * (tones - 1.0) / 52.0;
                const size_t lo = static_cast<size_t>(x), hi = std::min(lo + 1, tones - 1);
                const float v = src[lo] + (src[hi] - src[lo]) * (x - lo);
                for (size_t block = 0; block < 4; ++block) amp[c][block * 53 + t] = v;
            }
        }
    }
    return true;
}

// Caller holds g_cap.m, so a target cannot disappear between routing and submit.
void routeFrame(const CSIData &f, bool replay_mode = false) {
    const auto it = g_cap.multi
        ? std::find_if(g_cap.links.begin(), g_cap.links.end(),
                       [&](const auto &link) { return link->mac == f.peer_mac; })
        : g_cap.links.begin();
    if (it == g_cap.links.end()) {
        if (replay_mode || g_cap.active_model == "v10") {
            ++g_in.frames;
            ++g_in.rejected_mac;
            g_in.last_other_mac = f.peer_mac;
        }
        return;
    }

    Link &link = **it;
    const double t_shadow = replay_mode ? (static_cast<double>(f.chip_tsf_us) * 1e-6) : monoSec();
    link.shadow.pushFrame(t_shadow, f);

    if (!replay_mode && g_cap.active_model != "v10")
        return;

    ++g_in.frames;
    ++link.frames;
    fall::Amp amp;
    if (!prepareAmp(f, amp)) {
        ++link.rejected_shape;
        ++g_in.rejected_shape;
        return;
    }

    ++link.accepted;
    ++g_in.accepted;
    if (!link.detector.submit(static_cast<double>(f.chip_tsf_us) * 1e-6, amp))
        ++link.submit_full;
}

// Keep one passive raw subscription open while running to feed V1.0 and ShadowTracker.
void ingestLoop(const Options &o) {
    std::vector<uint8_t> buf(32768);
    std::vector<CSIData> frames;
    while (g_running) {
        bool daemon_ready;
        bool want_raw;
        {
            std::lock_guard<std::mutex> lk(g_cap.m);
            daemon_ready = g_cap.json != "null";
            want_raw = g_cap.running;
        }
        if (!daemon_ready || !want_raw) {
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
            continue;
        }
        const int fd = connectTo(o.daemon_host, o.daemon_port, 1000);
        if (fd < 0) {
            std::this_thread::sleep_for(std::chrono::seconds(2));
            continue;
        }
        const std::string req = "GET /api/cfr/raw HTTP/1.1\r\nHost: " + o.daemon_host + "\r\nConnection: close\r\n\r\n";
        std::string head;
        bool ok = sendAll(fd, req);
        size_t pending = 0;
        while (ok && g_running) {
            const ssize_t n = ::recv(fd, buf.data(), buf.size(), 0);
            if (n <= 0) {
                if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
                    continue;
                ok = false;
                break;
            }
            head.append(reinterpret_cast<char *>(buf.data()), static_cast<size_t>(n));
            const size_t end = head.find("\r\n\r\n");
            if (end != std::string::npos) {
                ok = head.compare(0, 12, "HTTP/1.1 200") == 0;
                pending = head.size() - (end + 4);
                std::memmove(buf.data(), head.data() + end + 4, pending);
                break;
            }
            if (head.size() > 16384)
                ok = false;
        }
        if (!ok || !g_running) {
            ::close(fd);
            if (g_running)
                std::this_thread::sleep_for(std::chrono::seconds(2));
            continue;
        }

        g_in.connected = true;
        InputParser input;
        while (g_running) {
            ssize_t n = static_cast<ssize_t>(pending);
            pending = 0;
            if (n == 0)
                n = ::recv(fd, buf.data(), buf.size(), 0);
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
                continue;
            if (n < 0)
                break;
            if (n > 0)
                g_in.bytes += static_cast<uint64_t>(n);
            {
                std::lock_guard<std::mutex> lk(g_cap.m);
                if (!g_cap.running) {
                    break;
                }
                input.updatePolicy(o);
                if (g_cap.running && (!g_cap.multi || !g_cap.targets.empty())) {
                    if (n > 0)
                        input.feed(buf.data(), static_cast<size_t>(n), frames);
                    else
                        input.flush(frames);
                    for (const auto &frame : frames)
                        routeFrame(frame);
                }
            }
            if (n == 0)
                break;
        }
        ::close(fd);
        g_in.connected = false;
        ++g_in.reconnects;
        if (g_running)
            std::this_thread::sleep_for(std::chrono::seconds(1));
    }
}

bool parseSharedFramesJson(const std::string &body,
                           std::vector<std::pair<double, std::array<float, fall::kCols>>> &out) {
    out.clear();
    const size_t fpos = body.find("\"frames\"");
    if (fpos == std::string::npos)
        return false;
    const size_t arr = body.find('[', fpos);
    if (arr == std::string::npos)
        return false;
    const char *p = body.c_str() + arr + 1;
    const char *end = body.c_str() + body.size();
    while (p < end) {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == ','))
            ++p;
        if (p >= end || *p == ']')
            break;
        if (*p != '[') {
            ++p;
            continue;
        }
        ++p;
        char *next = nullptr;
        const double t = std::strtod(p, &next);
        if (next == p || !std::isfinite(t))
            break;
        p = next;
        std::array<float, fall::kCols> row{};
        int col = 0;
        while (p < end && *p != ']') {
            if (*p == ',' || *p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
                ++p;
                continue;
            }
            const float val = std::strtof(p, &next);
            if (next == p)
                break;
            if (col < fall::kCols)
                row[static_cast<size_t>(col)] = std::isfinite(val) ? val : 0.0f;
            ++col;
            p = next;
        }
        if (col == fall::kCols)
            out.emplace_back(t, row);
        while (p < end && *p != ']')
            ++p;
        if (p < end && *p == ']')
            ++p;
    }
    return true;
}

// Poll shared_100hz_ deltas from edge_csi_daemon (:5243) when Fall 1.2.1 is active.
void sharedIngestLoop(const Options &o) {
    std::vector<std::pair<double, std::array<float, fall::kCols>>> rows;
    while (g_running) {
        std::vector<std::pair<std::string, double>> targets;
        std::string sid;
        bool active_121 = false;
        {
            std::lock_guard<std::mutex> lk(g_cap.m);
            active_121 = (g_cap.active_model == "v121") && g_cap.running && g_cap.daemon_ok;
            sid = g_cap.session_id;
            if (active_121) {
                for (const auto &link : g_cap.links) {
                    targets.emplace_back(link->mac, link->shared_since_t);
                }
            }
        }
        if (!active_121 || targets.empty()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            continue;
        }

        bool any_connected = false;
        for (const auto &[mac, since_t] : targets) {
            if (!g_running)
                break;
            std::string path = "/api/shared100hz";
            char sep = '?';
            if (!mac.empty()) {
                path += sep;
                path += "mac=" + mac;
                sep = '&';
            }
            if (since_t >= 0.0) {
                char sb[48];
                std::snprintf(sb, sizeof(sb), "%.4f", since_t);
                path += sep;
                path += "since=";
                path += sb;
                sep = '&';
            }
            path += sep;
            path += "span=5.5";

            std::string body, type;
            const int st = httpCall(o, "GET", path, "", body, type);
            if (st != 200 || body.empty())
                continue;
            any_connected = true;
            if (!parseSharedFramesJson(body, rows))
                continue;

            std::lock_guard<std::mutex> lk(g_cap.m);
            if (g_cap.active_model != "v121" || !g_cap.running || g_cap.session_id != sid)
                break;
            auto it = std::find_if(g_cap.links.begin(), g_cap.links.end(),
                                   [&](const auto &link) { return link->mac == mac; });
            if (it == g_cap.links.end())
                continue;
            Link &link = **it;
            if (rows.empty() && since_t >= 0.0) {
                // Re-sync if daemon recalibrated back to t_sec=0
                std::string chk_body, chk_type;
                std::string full_path = "/api/shared100hz?span=5.5";
                if (!mac.empty()) full_path += "&mac=" + mac;
                if (httpCall(o, "GET", full_path, "", chk_body, chk_type) == 200 &&
                    parseSharedFramesJson(chk_body, rows) && !rows.empty() &&
                    rows.back().first + 0.5 < link.shared_since_t) {
                    link.shared_since_t = -1.0;
                } else {
                    rows.clear();
                }
            }
            if (!rows.empty()) {
                link.shared_to_wall_offset.store((monoSec() - 0.35) - rows.back().first);
                link.has_shared_offset.store(true);
            }
            for (const auto &[t, r42] : rows) {
                if (t <= link.shared_since_t + 1.0e-5 && link.shared_since_t >= 0.0)
                    continue;
                link.shared_since_t = t;
                ++g_in.frames;
                ++link.frames;
                ++link.accepted;
                ++g_in.accepted;
                if (!link.detector.submitShared100Hz(t, r42))
                    ++link.submit_full;
            }
        }
        g_in.connected = any_connected;
        for (int i = 0; i < 4 && g_running; ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}

void replayLoop(const Options &o) {
    using Clock = std::chrono::steady_clock;
    std::vector<uint8_t> buf(16384);
    std::vector<CSIData> frames;
    for (int loop = 0; loop < o.replay_loops && g_running; ++loop) {
        std::ifstream in(o.replay, std::ios::binary);
        if (!in) {
            std::fprintf(stderr, "[defall_multi] cannot read %s\n", o.replay.c_str());
            return;
        }
        InputParser input;
        {
            std::lock_guard<std::mutex> lk(g_cap.m);
            input.updatePolicy(o, true);
        }
        g_in.connected = true;
        auto wall0 = Clock::now();
        double tsf0 = 0.0;
        bool have0 = false;
        while (g_running) {
            in.read(reinterpret_cast<char *>(buf.data()), static_cast<std::streamsize>(buf.size()));
            const size_t n = static_cast<size_t>(in.gcount());
            g_in.bytes += n;
            {
                std::lock_guard<std::mutex> lk(g_cap.m);
                if (n > 0)
                    input.feed(buf.data(), n, frames);
                else
                    input.flush(frames);
            }
            for (const auto &frame : frames) {
                fall::Amp replay_amp;
                if (prepareAmp(frame, replay_amp)) {
                    const double t = static_cast<double>(frame.chip_tsf_us) * 1e-6;
                    if (!have0) {
                        have0 = true;
                        tsf0 = t;
                        wall0 = Clock::now();
                    }
                    const double due = (t - tsf0) / o.replay_speed;
                    while (g_running) {
                        const double left = due - std::chrono::duration<double>(Clock::now() - wall0).count();
                        if (left <= 0)
                            break;
                        std::this_thread::sleep_for(std::chrono::duration<double>(std::min(left, 0.1)));
                    }
                }
                if (!g_running)
                    break;
                std::lock_guard<std::mutex> lk(g_cap.m);
                routeFrame(frame, true);
            }
            if (n == 0)
                break;
        }
        g_in.connected = false;
        std::printf("[defall_multi] replay loop %d done\n", loop + 1);
        std::fflush(stdout);
        for (int i = 0; i < 120 && g_running && loop + 1 < o.replay_loops; ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

// ------------------------------------------------------------------ web server
std::string response(const std::string &status, const std::string &type, const std::string &body,
                     const std::string &cache = "no-store") {
    return "HTTP/1.1 " + status + "\r\nContent-Type: " + type + "\r\nContent-Length: " + std::to_string(body.size()) +
           "\r\nAccess-Control-Allow-Origin: *\r\nCache-Control: " + cache + "\r\nConnection: close\r\n\r\n" + body;
}

std::string liveJson(const Options &o, Events &events, bool live, bool links_only) {
    std::string js = "{}";
    std::ostringstream ex;
    {
        std::lock_guard<std::mutex> lk(g_cap.m);
        if (!links_only) {
            js = idleFor(g_cap.active_model).snapshotJson(live ? 10.0 : 0.0);
            ex << ",\"service\":{\"daemon\":\"" << escapeJsonString(o.daemon_host) << ':' << o.daemon_port
               << "\",\"stream_connected\":" << (g_in.connected ? "true" : "false")
               << ",\"bytes\":" << g_in.bytes << ",\"frames\":" << g_in.frames << ",\"accepted\":" << g_in.accepted
               << ",\"rejected_shape\":" << g_in.rejected_shape << ",\"rejected_mac\":" << g_in.rejected_mac
               << ",\"reconnects\":" << g_in.reconnects << ",\"parser_resets\":" << g_in.parser_resets
               << ",\"wall_ms\":" << wallMs() << '}';
            ex << ",\"rejected_frames\":" << g_in.rejected_shape
               << ",\"daemon_ok\":" << (g_cap.daemon_ok ? "true" : "false")
               << ",\"other_mac\":\"" << escapeJsonString(g_in.last_other_mac) << "\",\"capture\":" << g_cap.json
               << ",\"capture_mode\":\"" << (g_cap.multi ? "multi" : "single") << '"'
               << ",\"input_20mhz_experimental\":" << (g_cap.active_model == "v121" ? "false" : "true")
               << availableModelsJsonLocked()
               << ",\"merge_s\":" << o.merge_s << ",\"parser_stats\":{";
            const char *separator = "";
            for (const auto &[name, counter] : kParserStats) {
                ex << separator << '"' << name << "\":" << g_in.parser_stats.*counter;
                separator = ",";
            }
            ex << "},";
        }

        ex << "\"links\":[";
        for (size_t i = 0; i < g_cap.links.size(); ++i) {
            const Link &link = *g_cap.links[i];
            const std::string snapshot = link.detector.snapshotJson(live ? 10.0 : 0.0);
            if (i == 0 && !links_only)
                js = snapshot;
            // MAC rejections occur before a detector is selected and are counted at service level.
            ex << (i ? "," : "") << "{\"mac\":\"" << escapeJsonString(link.mac)
               << "\",\"shadow\":" << shadowJsonFor(link, !o.replay.empty())
               << ",\"counters\":{\"frames\":" << link.frames << ",\"accepted\":" << link.accepted
               << ",\"rejected_shape\":" << link.rejected_shape << ",\"rejected_mac\":0,\"submit_full\":"
               << link.submit_full << ",\"windows\":" << link.windows << ",\"alarms\":" << link.alarms
               << ",\"shadow_blocked\":" << link.shadow_blocked.load()
               << "},\"snapshot\":" << snapshot << '}';
        }
        ex << ']';
    }

    ex << ",\"events\":[" << std::fixed << std::setprecision(6);
    const char *separator = "";
    for (const auto &event : events.snapshot()) {
        ex << separator << "{\"t_first\":" << event.t_first << ",\"t_last\":" << event.t_last << ",\"macs\":[";
        for (size_t i = 0; i < event.macs.size(); ++i)
            ex << (i ? "," : "") << '"' << escapeJsonString(event.macs[i]) << '"';
        ex << "],\"duplicates\":" << event.duplicates << '}';
        separator = ",";
    }
    ex << ']';
    js.insert(js.size() - 1, ex.str());
    return js;
}

bool readFile(const std::string &path, std::string &out) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

void handleClient(int fd, const Options &o, Events &events) {
    timeval tv{5, 0};
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    std::string req;
    char buf[4096];
    size_t hdr_end = std::string::npos;
    while (hdr_end == std::string::npos && req.size() < 65536) {
        const ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
        if (n <= 0) {
            ::close(fd);
            return;
        }
        req.append(buf, static_cast<size_t>(n));
        hdr_end = req.find("\r\n\r\n");
    }
    if (hdr_end == std::string::npos) {
        ::close(fd);
        return;
    }
    std::istringstream line(req.substr(0, req.find("\r\n")));
    std::string method, target;
    line >> method >> target;
    std::string body = req.substr(hdr_end + 4);
    std::string head = lower(req.substr(0, hdr_end));
    const size_t cl = head.find("content-length:");
    if (cl != std::string::npos) {
        const size_t want = static_cast<size_t>(std::strtoul(head.c_str() + cl + 15, nullptr, 10));
        while (body.size() < want && want < 65536) {
            const ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
            if (n <= 0)
                break;
            body.append(buf, static_cast<size_t>(n));
        }
    } else if (head.find("transfer-encoding: chunked") != std::string::npos) {
        // OpenWrt's wget (uclient-fetch) posts chunked bodies: read to the last chunk and decode.
        while (body.find("\r\n0\r\n\r\n") == std::string::npos && body.compare(0, 5, "0\r\n\r\n") != 0 &&
               body.size() < 65536) {
            const ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
            if (n <= 0)
                break;
            body.append(buf, static_cast<size_t>(n));
        }
        std::string plain;
        size_t pos = 0;
        while (pos < body.size()) {
            const size_t eol = body.find("\r\n", pos);
            if (eol == std::string::npos)
                break;
            const size_t len = static_cast<size_t>(std::strtoul(body.c_str() + pos, nullptr, 16));
            if (len == 0 || eol + 2 + len > body.size())
                break;
            plain.append(body, eol + 2, len);
            pos = eol + 2 + len + 2;
        }
        body = plain;
    }
    const size_t qpos = target.find('?');
    const std::string path = target.substr(0, qpos);
    const std::string query = (qpos == std::string::npos) ? "" : target.substr(qpos + 1);
    auto parseQueryDouble = [&](const std::string &key, double def_val) -> double {
        const std::string raw = formValue(query, key);
        if (raw.empty())
            return def_val;
        char *endp = nullptr;
        const double v = std::strtod(raw.c_str(), &endp);
        return (endp != raw.c_str() && std::isfinite(v)) ? v : def_val;
    };
    std::string out;

    if (path == "/api/fall/model") {
        std::lock_guard<std::mutex> lk(g_cap.m);
        if (method == "POST") {
            if (head.find("\r\nx-fall-control: 1") == std::string::npos) {
                out = response("403 Forbidden", "text/plain", "missing control header");
            } else if (body == "model=v10" || body == "model=v121") {
                const std::string want = body.substr(6);
                if ((want == "v121" && !g_has_v121) || (want == "v10" && !g_has_v10)) {
                    out = response("400 Bad Request", "text/plain", "requested model not loaded");
                } else if (want != g_cap.active_model) {
                    g_cap.active_model = want;
                    g_cap.stopped_trace.clear();
                    g_cap.stopped_shadow.clear();
                    g_cap.stopped_shadow_links.clear();
                    updateLinks(o, events);
                    std::printf("[defall_multi] switched active model -> %s\n", want.c_str());
                    std::fflush(stdout);
                }
            } else {
                out = response("400 Bad Request", "text/plain", "invalid model");
            }
        } else if (method != "GET") {
            out = response("405 Method Not Allowed", "text/plain", "method");
        }
        if (out.empty()) {
            std::string snap = idleFor(g_cap.active_model).snapshotJson();
            snap.insert(snap.size() - 1, availableModelsJsonLocked());
            out = response("200 OK", "application/json; charset=utf-8", snap);
        }
    } else if (path == "/api/fall/gates") {
        std::lock_guard<std::mutex> lk(g_cap.m);
        if (method == "POST") {
            if (head.find("\r\nx-fall-control: 1") == std::string::npos)
                out = response("403 Forbidden", "text/plain", "missing control header");
            else if (body == "doppler=1") g_gates.fetch_or(fall::Doppler);
            else if (body == "doppler=0") g_gates.fetch_and(~fall::Doppler);
            else if (body == "coherence=1") g_gates.fetch_or(fall::Coherence);
            else if (body == "coherence=0") g_gates.fetch_and(~fall::Coherence);
            else if (body == "shadow=1") g_gates.fetch_or(fall::Shadow);
            else if (body == "shadow=0") g_gates.fetch_and(~fall::Shadow);
            else out = response("400 Bad Request", "text/plain", "invalid gate");
        } else if (method != "GET") out = response("405 Method Not Allowed", "text/plain", "method");
        if (out.empty()) {
            std::string snap = idleFor(g_cap.active_model).snapshotJson();
            snap.insert(snap.size() - 1, availableModelsJsonLocked());
            out = response("200 OK", "application/json; charset=utf-8", snap);
        }
    } else if (path == "/api/fall/trace" && method == "GET") {
        std::lock_guard<std::mutex> lk(g_cap.m);
        const double trace_s = parseQueryDouble("trace_s", -1.0);
        out = response("200 OK", "application/json; charset=utf-8",
                       !g_cap.running && !g_cap.stopped_trace.empty()
                           ? g_cap.stopped_trace : traceLocked(g_cap.running, trace_s));
    } else if (path == "/api/fall/shadow" && method == "GET") {
        std::lock_guard<std::mutex> lk(g_cap.m);
        const double span_s = parseQueryDouble("span", 18.0);
        const bool have_archives = !g_cap.links.empty() || !g_cap.stopped_shadow_links.empty();
        std::string payload = (!g_cap.running && !g_cap.stopped_shadow.empty() && !have_archives)
                                  ? g_cap.stopped_shadow
                                  : shadowDetailLocked(g_cap.running, span_s);
        out = response("200 OK", "application/json; charset=utf-8", payload);
    } else if (path == "/api/fall/shadow/inspect" && method == "GET") {
        std::string mac = formValue(query, "mac");
        const double t_rel = parseQueryDouble("t_rel", 0.0);
        const double anchor_q = parseQueryDouble("anchor", -1.0);
        if (!normalizeMac(mac)) {
            out = response("400 Bad Request", "text/plain", "invalid mac");
        } else {
            std::lock_guard<std::mutex> lk(g_cap.m);
            bool found = false;
            double now_t = -1.0;
            fall::TxElevation role = fall::TxElevation::Auto;
            fall::ShadowInspect insp{};
            if (!g_cap.links.empty()) {
                for (const auto &link : g_cap.links) {
                    if (link && link->mac == mac) {
                        found = true;
                        role = link->shadow.elevation();
                        now_t = (anchor_q > 0.0)
                                    ? anchor_q
                                    : (link->replay_mode ? link->shadow.lastTime() : monoSec());
                        insp = (now_t > 0.0) ? link->shadow.inspect(now_t + t_rel) : fall::ShadowInspect{};
                        break;
                    }
                }
            } else {
                for (const auto &sl : g_cap.stopped_shadow_links) {
                    if (sl.mac == mac) {
                        found = true;
                        role = sl.archive.role;
                        now_t = (anchor_q > 0.0) ? anchor_q : sl.anchor_t;
                        insp = (now_t > 0.0)
                                   ? fall::ShadowTracker::inspectArchive(sl.archive, now_t + t_rel)
                                   : fall::ShadowInspect{};
                        break;
                    }
                }
            }
            if (!found) {
                out = response("404 Not Found", "text/plain", "link not found");
            } else {
                const double t_peak = (now_t > 0.0) ? (now_t + t_rel) : -1.0;
                const fall::FusedShadowMetrics fused =
                    (t_peak > 0.0) ? fusedShadowAtLocked(mac, role, insp.metrics, t_peak)
                                   : fall::FusedShadowMetrics{};
                std::ostringstream oss;
                oss << std::fixed
                    << "{\"ok\":true,\"mac\":\"" << escapeJsonString(mac)
                    << "\",\"t_rel\":" << std::setprecision(2) << t_rel
                    << ",\"t_peak\":" << std::setprecision(4) << t_peak
                    << ",\"inspect\":" << shadowInspectJson(insp)
                    << ",\"fused\":" << shadowFusedJson(fused, fused.active) << "}";
                out = response("200 OK", "application/json; charset=utf-8", oss.str());
            }
        }
    } else if (path == "/api/fall/shadow_role") {
        if (method != "POST") {
            out = response("405 Method Not Allowed", "text/plain", "method");
        } else if (head.find("\r\nx-fall-control: 1") == std::string::npos) {
            out = response("403 Forbidden", "text/plain", "missing control header");
        } else {
            std::string mac = formValue(body, "mac");
            const std::string role_str = formValue(body, "role");
            fall::TxElevation role = fall::TxElevation::Auto;
            if (!normalizeMac(mac) || !parseRoleStrict(role_str, role)) {
                out = response("400 Bad Request", "text/plain", "invalid mac or role");
            } else {
                std::lock_guard<std::mutex> lk(g_cap.m);
                g_cap.role_by_mac[mac] = role;
                for (auto &link : g_cap.links) {
                    if (link && link->mac == mac)
                        link->shadow.setElevation(role);
                }
                for (auto &sl : g_cap.stopped_shadow_links) {
                    if (sl.mac == mac)
                        sl.archive.role = role;
                }
                const bool have_archives = !g_cap.links.empty() || !g_cap.stopped_shadow_links.empty();
                std::string payload = (!g_cap.running && !g_cap.stopped_shadow.empty() && !have_archives)
                                          ? g_cap.stopped_shadow
                                          : shadowDetailLocked(g_cap.running, 60.0);
                out = response("200 OK", "application/json; charset=utf-8", payload);
            }
        }
    } else if (path == "/api/fall" || path == "/api/fall/live" || path == "/api/fall/links") {
        out = response("200 OK", "application/json; charset=utf-8",
                       liveJson(o, events, path == "/api/fall/live", path == "/api/fall/links"));
    } else if (path == "/api/cfr" || path == "/api/prober") {
        // Capture control goes to the daemon unchanged, so this page and the 5243 dashboard share one capture.
        if (method != "GET" && method != "POST") {
            out = response("405 Method Not Allowed", "text/plain", "method");
        } else if (method == "POST" && body.empty()) {
            // The daemon treats a POST without "action" as start: never forward an empty body.
            std::string one = head;
            for (char &c : one)
                if (c == '\r' || c == '\n')
                    c = '|';
            std::printf("[defall_multi] empty POST body (%zu bytes read), headers: %s\n", req.size(), one.c_str());
            std::fflush(stdout);
            out = response("400 Bad Request", "application/json; charset=utf-8", "{\"error\":\"empty body\"}");
        } else {
            std::string rb, rt;
            const int st = httpCall(o, method, target, body, rb, rt);
            out = st ? response(std::to_string(st) + (st == 200 ? " OK" : " Error"), rt, rb)
                     : response("502 Bad Gateway", "application/json; charset=utf-8",
                                "{\"error\":\"edge_csi_daemon (" + o.daemon_host + ":" +
                                    std::to_string(o.daemon_port) + ") không phản hồi\"}");
        }
    } else if (method == "GET") {
        struct Static {
            const char *url, *file, *type;
        };
        static const Static files[] = {{"/", "index.html", "text/html; charset=utf-8"},
                                       {"/index.html", "index.html", "text/html; charset=utf-8"},
                                       {"/app.js", "app.js", "application/javascript; charset=utf-8"},
                                       {"/style.css", "style.css", "text/css; charset=utf-8"},
                                       {"/shadow.html", "shadow.html", "text/html; charset=utf-8"},
                                       {"/shadow.js", "shadow.js", "application/javascript; charset=utf-8"}};
        out = response("404 Not Found", "text/plain; charset=utf-8", "not found");
        for (const Static &s : files) {
            std::string data;
            if (path == s.url && readFile(o.web_dir + "/" + s.file, data)) {
                out = response("200 OK", s.type, data, "no-cache");
                break;
            }
        }
    } else {
        out = response("405 Method Not Allowed", "text/plain", "method");
    }
    sendAll(fd, out);
    ::close(fd);
}

bool parseArgs(int argc, char **argv, Options &o) {
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "%s needs a value\n", a.c_str());
                std::exit(2);
            }
            return argv[++i];
        };
        if (a == "--port")
            o.port = std::atoi(next().c_str());
        else if (a == "--daemon") {
            const std::string v = next();
            const size_t c = v.find(':');
            o.daemon_host = v.substr(0, c);
            if (c != std::string::npos)
                o.daemon_port = std::atoi(v.c_str() + c + 1);
        } else if (a == "--model")
            o.model = next();
        else if (a == "--model-v121" || a == "--model-v11")
            o.model_v121 = next();
        else if (a == "--default-model") {
            const std::string dm = lower(next());
            if (dm != "v10" && dm != "v121") {
                std::fprintf(stderr, "--default-model requires v10 or v121\n");
                return false;
            }
            o.default_model = dm;
        } else if (a == "--web")
            o.web_dir = next();
        else if (a == "--gate")
            o.gate_db = std::atof(next().c_str());
        else if (a == "--no-gate")
            o.gate = false;
        else if (a == "--replay")
            o.replay = next();
        else if (a == "--replay-speed")
            o.replay_speed = std::max(0.1, std::atof(next().c_str()));
        else if (a == "--replay-loops")
            o.replay_loops = std::max(1, std::atoi(next().c_str()));
        else if (a == "--drop-unpaired")
            o.drop_unpaired = true;
        else if (a == "--merge-s") {
            const std::string s = next();
            char *end;
            o.merge_s = std::strtod(s.c_str(), &end);
            if (end == s.c_str() || *end || !std::isfinite(o.merge_s) || o.merge_s < 0) {
                std::fprintf(stderr, "--merge-s requires a finite nonnegative number\n");
                return false;
            }
        } else if (a == "--mac") {
            std::string mac = next();
            if (!normalizeMac(mac) || o.replay_macs.size() == kMaxLinks ||
                std::find(o.replay_macs.begin(), o.replay_macs.end(), mac) != o.replay_macs.end()) {
                std::fprintf(stderr, "--mac requires up to ten distinct colon-separated MAC addresses\n");
                return false;
            }
            o.replay_macs.push_back(std::move(mac));
        } else {
            std::fprintf(stderr,
                         "usage: %s [--port 5245] [--daemon 127.0.0.1:5243] [--model PATH] [--model-v121 PATH] "
                         "[--default-model v121|v10] [--gate DB | --no-gate] "
                         "[--web DIR] [--merge-s S] [--drop-unpaired] "
                         "[--replay FILE [--replay-speed X] [--replay-loops N] [--mac MAC]...]\n",
                         argv[0]);
            return false;
        }
    }
    if (o.replay.empty() && !o.replay_macs.empty()) {
        std::fprintf(stderr, "--mac requires --replay\n");
        return false;
    }
    return o.port > 0 && o.port < 65536 && o.daemon_port > 0 && o.daemon_port < 65536;
}

}  // namespace

int main(int argc, char **argv) {
    Options o;
    if (!parseArgs(argc, argv, o))
        return 2;
    std::signal(SIGPIPE, SIG_IGN);
    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);

    if (o.model_v121.empty()) {
        const size_t slash = o.model.find_last_of("/\\");
        o.model_v121 = (slash != std::string::npos) ? (o.model.substr(0, slash + 1) + "fall_v121.bin")
                                                    : "fall_v121.bin";
    }
    if (!o.replay.empty() && o.default_model != "v10") {
        // Standalone raw replay always uses V1.0 unless V1.0 file is absent
        o.default_model = "v10";
    }

    {
        g_gates.store(o.gate ? fall::Doppler | fall::Coherence : fall::Coherence);
        std::string err10, err121;
        g_has_v10 = g_idle_v10.init(o.model, detectorConfig(o), err10);
        g_has_v121 = g_idle_v121.init(o.model_v121, detectorConfig(o), err121);
        if (!g_has_v10 && !g_has_v121) {
            std::fprintf(stderr, "[defall_multi] cannot load any model (%s: %s | %s: %s)\n",
                         o.model.c_str(), err10.c_str(), o.model_v121.c_str(), err121.c_str());
            return 1;
        }
        g_cap.active_model = (o.default_model == "v121" && g_has_v121) ? "v121" : (g_has_v10 ? "v10" : "v121");
        if (!g_idle.init(modelPathFor(o, g_cap.active_model), detectorConfig(o), err10)) {
            std::fprintf(stderr, "[defall_multi] cannot init active model: %s\n", err10.c_str());
            return 1;
        }
        // Optional one-time handoff of the most recent stopped session on upgrade.
        std::string saved;
        if (!o.replay.size() && readFile("/tmp/defall_multi.stopped.json", saved) &&
            !saved.empty() && saved.front() == '{' && !jsonBool(saved, "running")) {
            g_cap.stopped_trace = std::move(saved);
            ::unlink("/tmp/defall_multi.stopped.json");
        }
    }
    Events events(o.merge_s);

    const int srv = ::socket(AF_INET, SOCK_STREAM, 0);
    const int one = 1;
    ::setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(static_cast<uint16_t>(o.port));
    if (srv < 0 || ::bind(srv, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0 || ::listen(srv, 16) != 0) {
        std::fprintf(stderr, "[defall_multi] cannot listen on port %d: %s\n", o.port, std::strerror(errno));
        return 1;
    }
    timeval tv{1, 0};
    ::setsockopt(srv, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    std::printf("[defall_multi] active=%s (v10=%s v121=%s) on :%d, CSI %s:%d, Doppler gate %s\n",
                g_cap.active_model.c_str(), g_has_v10 ? "ok" : "no", g_has_v121 ? "ok" : "no", o.port,
                o.daemon_host.c_str(), o.daemon_port, o.gate ? std::to_string(o.gate_db).c_str() : "off");
    std::fflush(stdout);

    std::thread status, ingest, shared_ingest;
    if (o.replay.empty()) {
        status = std::thread(statusLoop, std::cref(o), std::ref(events));
        ingest = std::thread(ingestLoop, std::cref(o));
        shared_ingest = std::thread(sharedIngestLoop, std::cref(o));
    } else {
        {
            std::lock_guard<std::mutex> lk(g_cap.m);
            g_cap.running = true;
            g_cap.multi = !o.replay_macs.empty();
            g_cap.targets = o.replay_macs;
            updateLinks(o, events);
        }
        ingest = std::thread(replayLoop, std::cref(o));
    }
    std::atomic<int> clients{0};
    while (g_running) {
        const int fd = ::accept(srv, nullptr, nullptr);
        if (fd < 0)
            continue;
        if (clients >= 16) {
            ::close(fd);
            continue;
        }
        ++clients;
        std::thread([fd, &o, &events, &clients] {
            handleClient(fd, o, events);
            --clients;
        }).detach();
    }
    ::close(srv);
    if (status.joinable())
        status.join();
    if (shared_ingest.joinable())
        shared_ingest.join();
    ingest.join();
    while (clients > 0)
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    g_cap.links.clear();
    return 0;
}
