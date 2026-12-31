// Multi-TX fall detection on the shared 100 Hz grid.
#include "csi_parser.hpp" // escapeJsonString
#include "fall/alarm_merge.hpp"
#include "fall/fall_detector.hpp"
#include "blynk_notifier.hpp"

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
#include <vector>

namespace {

constexpr size_t kMaxLinks = 10;
constexpr size_t kMaxEvents = 50;

struct Options {
    std::string blynk_env = ".env";
    int port = 5245;
    std::string daemon_host = "127.0.0.1";
    int daemon_port = 5243;
    std::string model="/root/defall_multi/models/fall_v131.bin";
    std::string trial="/root/defall_multi/models/fall_v131t.bin";
    std::string alternate="/root/defall_multi/models/fall_v13_10s.bin";
    std::string default_model="v131";
    std::string web_dir = "/root/defall_multi/web";
    double merge_s = 10.0;
};

std::atomic<bool> g_running{true};
void onSignal(int) { g_running = false; }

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
struct Link {
    explicit Link(const std::string &key) : mac(key) {}
    ~Link() { detector.stop(); }

    const std::string mac;
    uint64_t frames = 0, accepted = 0, rejected_shape = 0, submit_full = 0;
    std::atomic<uint64_t> windows{0}, alarms{0};
    double shared_since_t = -1.0;
    fall::FallDetector detector;
};

struct Capture {
    // Status, link ownership and ingest counters share this lock. Detector callbacks never take it.
    std::mutex m;
    std::string json = "null";
    bool daemon_ok = false, running = false, multi = false, strict_80 = false;
    std::string session_id, target_mac, profile, stopped_trace;
    std::string active_model = "v131";
    std::string links_model;
    std::vector<std::string> targets;
    std::vector<std::unique_ptr<Link>> links;
    uint64_t policy_gen = 0;
};

struct Ingest {
    std::atomic<bool> connected{false};
    std::atomic<uint64_t> bytes{0}, reconnects{0};
    uint64_t frames = 0, accepted = 0, rejected_shape = 0, rejected_mac = 0, parser_resets = 0;
    std::string last_other_mac;
};

std::atomic<bool> g_energy{false};
fall::Fall13Model g_primary, g_trial, g_alternate;
fall::FallDetector g_idle_primary, g_idle_trial, g_idle_alternate;
bool g_trial_ready = false;
Capture g_cap;
Ingest g_in;
BlynkNotifier::Names clientNames(const Options &o) {
    BlynkNotifier::Names names;
    std::string body, type;
    if (httpCall(o,"GET","/api/prober","",body,type)!=200) return names;
    size_t pos=0;
    while ((pos=body.find("\"mac\"",pos))!=std::string::npos) {
        auto end=body.find('}',pos);
        if (end==std::string::npos) break;
        auto record=body.substr(pos,end-pos);
        auto mac=jsonString(record,"mac"), name=jsonString(record,"hostname");
        if (name.empty() || name=="*") name=jsonString(record,"ip");
        if (normalizeMac(mac) && !name.empty() && name.size()<=128) names[mac]=name;
        pos=end+1;
    }
    return names;
}

class Events {
  public:
    BlynkNotifier blynk;
    explicit Events(double merge_s) : merge_s_(merge_s), active_(merge_s) {}

    void resetSession() {
        std::lock_guard<std::mutex> lk(m_);
        recent_.clear();
    }

    void add(const std::string &mac, double t, std::time_t occurred) {
        std::lock_guard<std::mutex> lk(m_);
        // A late callback can belong to a recently closed event. Use the same chip-time
        // comparison as AlarmMerger and prefer the closest matching event.
        fall::AlarmMerger *match = nullptr;
        uint64_t matchId = 0;
        double nearest = merge_s_;
        for (auto it = recent_.rbegin(); it != recent_.rend(); ++it) {
            const double distance = std::abs(t - it->events().back().t_last);
            if (distance <= merge_s_ && (!match || distance < nearest)) {
                nearest = distance;
                match = &*it;
                matchId = sequence_ - static_cast<uint64_t>(it-recent_.rbegin());
            }
        }
        if (match) {
            match->add(mac, t);
            blynk.alarm(matchId,false,mac,occurred);
            return;
        }
        active_.add(mac, t);
        blynk.alarm(++sequence_,true,mac,occurred);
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
    uint64_t sequence_ = 0;
    std::mutex m_;
    fall::AlarmMerger active_;
    std::deque<fall::AlarmMerger> recent_;
};

const fall::FallDetector &idleFor(const std::string &id) {
    if (id=="v131t") return g_idle_trial;
    return id=="v131" ? g_idle_primary : g_idle_alternate;
}

const fall::Fall13Model &modelFor(const std::string &id) {
    if (id=="v131t") return g_trial;
    return id=="v131" ? g_primary : g_alternate;
}

std::string availableModelsJsonLocked() {
    std::ostringstream oss;
    oss << ",\"active_model\":\"" << g_cap.active_model << "\",\"available_models\":[";
    for (auto m:{&g_primary,&g_trial,&g_alternate}) {
        if (m!=&g_primary) oss << ',';
        if (m==&g_trial && !g_trial_ready) {
            oss << u8"{\"id\":\"v131t\",\"name\":\"Fall 1.3.1 (bản thử C1 · không khả dụng)\",\"ready\":false}";
            continue;
        }
        oss << "{\"id\":\"" << m->id << "\",\"name\":\"" << m->name
            << "\",\"label\":\"" << (m==&g_trial ? u8"Fall 1.3.1 (bản thử C1)" : m->name)
            << "\",\"ready\":true,\"tau\":" << m->tau
            << ",\"score_unit\":\"logit\",\"carrier_mhz\":2412,\"burst\":" << (m->hold?"true":"false") << '}';
    }
    return oss.str()+"]";
}

// Caller holds g_cap.m. Keep existing workers for targets that remain selected.
void updateLinks(Events &events) {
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
    g_cap.links.clear();  // Stop departed workers before starting replacements.
    g_cap.links_model = g_cap.active_model;
    for (size_t i = 0; i < keys.size(); ++i) {
        if (next[i])
            continue;
        auto link = std::make_unique<Link>(keys[i]);
        link->detector.init(modelFor(g_cap.active_model),g_energy);
        link->detector.setWindowCallback([ptr = link.get(), &events](const fall::WindowResult &r) {
            ++ptr->windows;
            if (r.alarm) {
                ++ptr->alarms;
                // CSI timestamps are relative. Subtract the confirmation interval to estimate the peak time.
                const auto delay=std::llround(std::max(0.0,r.end-r.peak_t));
                events.add(ptr->mac, r.end, std::time(nullptr)-delay);
                std::printf("[defall_multi] ALARM mac=%s t=%.2f score=%.3f energy=%.2f\n",
                            ptr->mac.c_str(), r.end, r.score, r.energy_peak_db);
                std::fflush(stdout);
            }
        });
        link->detector.start();
        next[i] = std::move(link);
    }
    for (auto &link : next)
        if (link)
            g_cap.links.push_back(std::move(link));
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
            << "\",\"snapshot\":" << link->detector.snapshotJson(want_s) << "}";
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
                if (!running && g_cap.running)
                    g_cap.stopped_trace = traceLocked(false);
                if (running && sid != g_cap.session_id) {
                    g_cap.stopped_trace.clear();
                    g_cap.links.clear();
                    events.resetSession();
                }
                g_cap.running = running;
                g_cap.multi = multi;
                g_cap.strict_80 = strict_80;
                g_cap.session_id = sid;
                g_cap.target_mac = mac;
                g_cap.profile = profile;
                g_cap.targets = std::move(targets);
                g_cap.json = std::move(body);
                updateLinks(events);
            } else {
                g_cap.json = "null";
            }
        }
        for (int i = 0; i < 10 && g_running; ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

struct SharedRow {
    double t;
    std::array<float, fall::kCols> tones;
    fall::EnergySamples energy;
};

bool parseSharedFramesJson(const std::string &body, std::vector<SharedRow> &out) {
    out.clear();
    const size_t fpos = body.find("\"frames\"");
    // Each poll belongs to one MAC. Never mix devices in a shared batch.
    if (fpos == std::string::npos || body.find("\"frames\"", fpos + 1) != std::string::npos)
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
            if (next == p || !std::isfinite(val)) return false;
            if (col < fall::kCols)
                row[static_cast<size_t>(col)] = val;
            ++col;
            p = next;
        }
        if (col == fall::kCols)
            out.push_back({t, row, {}});
        while (p < end && *p != ']')
            ++p;
        if (p < end && *p == ']')
            ++p;
    }
    // The daemon serializes both arrays in ascending router time, at 4 decimals.
    const auto energy = body.find("\"energy_trace\"");
    if (energy == std::string::npos) return true;
    const auto start = body.find('[', energy);
    if (start == std::string::npos) return true;
    p = body.c_str() + start + 1;
    auto row = out.begin();
    while (row != out.end() && p < end && *p == '[') {
        double t = 0.0;
        float db = 0.0f;
        int used = 0;
        if (std::sscanf(p, "[%lf,%f]%n", &t, &db, &used) != 2 || used <= 0) break;
        p += used;
        if (p < end && *p == ',') ++p;
        if (!std::isfinite(t) || !std::isfinite(db) || db < 0.0f) continue;
        while (row != out.end() && row->t < t) ++row;
        // A late column travels with the next CSI row, keeping its own timestamp.
        if (row != out.end()) row->energy.emplace_back(t, db);
    }
    return true;
}

// Discard in-flight requests on a profile or capture change.
void sharedIngestLoop(const Options &o) {
    std::vector<SharedRow> rows;
    while (g_running) {
        std::vector<std::pair<std::string, double>> targets;
        std::string sid;
        bool active = false;
        uint64_t generation;
        {
            std::lock_guard<std::mutex> lk(g_cap.m);
            generation = g_cap.policy_gen;
            active = g_cap.running && g_cap.daemon_ok;
            sid = g_cap.session_id;
            if (active) {
                for (const auto &link : g_cap.links) {
                    targets.emplace_back(link->mac, link->shared_since_t);
                }
            }
        }
        if (!active || targets.empty()) {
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
            if (generation != g_cap.policy_gen || !g_cap.running || g_cap.session_id != sid)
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
                    rows.back().t + 0.5 < link.shared_since_t) {
                    link.shared_since_t = -1.0;
                } else {
                    rows.clear();
                }
            }
            for (auto &[t, r42, energy] : rows) {
                if (t <= link.shared_since_t + 1.0e-5 && link.shared_since_t >= 0.0)
                    continue;
                link.shared_since_t = t;
                ++g_in.frames;
                ++link.frames;
                ++link.accepted;
                ++g_in.accepted;
                if (!link.detector.submitShared100Hz(t, r42, std::move(energy)))
                    ++link.submit_full;
            }
        }
        g_in.connected = any_connected;
        for (int i = 0; i < 4 && g_running; ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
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
               << ",\"input_20mhz_experimental\":false"
               << availableModelsJsonLocked()
               << ",\"merge_s\":" << o.merge_s << ",\"parser_stats\":{";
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
               << "\",\"counters\":{\"frames\":" << link.frames << ",\"accepted\":" << link.accepted
               << ",\"rejected_shape\":" << link.rejected_shape << ",\"rejected_mac\":0,\"submit_full\":"
               << link.submit_full << ",\"windows\":" << link.windows << ",\"alarms\":" << link.alarms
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

    if (path.compare(0,11,"/api/blynk/")==0) {
        auto &notifier=events.blynk;
        const std::string headers=head+"\r\n";
        auto header=[&](const std::string &name) {
            auto pos=headers.find("\r\n"+name+": ");
            if (pos==std::string::npos) return std::string();
            pos+=name.size()+4;
            return headers.substr(pos,headers.find("\r\n",pos)-pos);
        };
        const auto host=header("host"), origin=header("origin");
        const bool alias=path=="/api/blynk/alias";
        const bool language=path=="/api/blynk/language";
        const auto dashboard=host.substr(0,host.rfind(':'))+":"+std::to_string(o.daemon_port);
        const bool parent=(alias || language) && !host.empty() && (origin=="http://"+dashboard || origin=="https://"+dashboard);
        if (parent && method=="OPTIONS") {
            out="HTTP/1.1 204 No Content\r\nAccess-Control-Allow-Origin: "+origin+
                "\r\nAccess-Control-Allow-Methods: POST\r\nAccess-Control-Allow-Headers: X-Fall-Control, Content-Type\r\nConnection: close\r\n\r\n";
        } else if (path=="/api/blynk/status" && method=="GET") {
            out=response("200 OK","application/json",notifier.status());
        } else if (method!="POST" || header("x-fall-control")!="1" ||
                   (!origin.empty() && !parent && origin!="http://"+host && origin!="https://"+host)) {
            out=response("403 Forbidden","text/plain","control denied");
        } else if (language) {
            if (body!="lang=vi" && body!="lang=en")
                out=response("400 Bad Request","text/plain","invalid language");
            else if (!notifier.setLanguage(body.substr(5)))
                out=response("500 Internal Server Error","text/plain","language not saved");
            else out=response("200 OK","application/json",notifier.status());
        } else if (alias) {
            auto mac=formValue(body,"mac");
            if (!normalizeMac(mac) || body.find("name=")==body.npos ||
                !notifier.setAlias(mac,formValue(body,"name"),formValue(body,"initial")=="1"))
                out=response("400 Bad Request","text/plain","alias not saved");
            else out=response("200 OK","application/json","{}");
        } else if (path=="/api/blynk/config" && (body=="enabled=1" || body=="enabled=0")) {
            notifier.enable(body=="enabled=1");
            out=response("200 OK","application/json",notifier.status());
        } else if (path=="/api/blynk/test") {
            auto mac=formValue(body,"mac");
            const auto lang=formValue(body,"lang");
            {
                std::lock_guard<std::mutex> lk(g_cap.m);
                if (mac.empty() && !g_cap.links.empty()) mac=g_cap.links.front()->mac;
                if (mac.empty()) mac=g_cap.target_mac;
            }
            if (!mac.empty() && !normalizeMac(mac)) out=response("400 Bad Request","text/plain","invalid device");
            else if (!lang.empty() && lang!="vi" && lang!="en") out=response("400 Bad Request","text/plain","invalid language");
            else {
                bool queued=notifier.test(mac,lang);
                out=response(queued?"202 Accepted":"409 Conflict","application/json",notifier.status());
            }
        } else out=response("400 Bad Request","text/plain","invalid operation");
    } else if (path == "/api/fall/model") {
        std::lock_guard<std::mutex> lk(g_cap.m);
        if (method == "POST") {
            if (head.find("\r\nx-fall-control: 1") == std::string::npos) {
                out = response("403 Forbidden", "text/plain", "missing control header");
            } else if (body == "model=v131t" && !g_trial_ready) {
                out = response("409 Conflict", "text/plain", "C1 model unavailable");
            } else if (body == "model=v131" || body == "model=v131t" || body == "model=v13_10s") {
                const std::string want = body.substr(6);
                if (want != g_cap.active_model) {
                    ++g_cap.policy_gen;
                    g_cap.active_model = want;
                    g_cap.stopped_trace.clear();
                    updateLinks(events);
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
            else if (body == "energy=1" || body == "energy=0") {
                g_energy.store(body=="energy=1");
            }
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
                                       {"/style.css", "style.css", "text/css; charset=utf-8"}};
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
        } else if (a == "--model-v131") o.model=next();
        else if (a == "--blynk-env") o.blynk_env=next();
        else if (a == "--model-v131t") o.trial=next();
        else if (a == "--model-v13-10s") o.alternate=next();
        else if (a == "--default-model") {
            const std::string dm = lower(next());
            if (dm != "v13_10s" && dm != "v131" && dm != "v131t") {
                std::fprintf(stderr, "--default-model requires v13_10s, v131 or v131t\n");
                return false;
            }
            o.default_model = dm;
        } else if (a == "--web")
            o.web_dir = next();
        else if (a == "--merge-s") {
            const std::string s = next();
            char *end;
            o.merge_s = std::strtod(s.c_str(), &end);
            if (end == s.c_str() || *end || !std::isfinite(o.merge_s) || o.merge_s < 0) {
                std::fprintf(stderr, "--merge-s requires a finite nonnegative number\n");
                return false;
            }
        } else {
            std::fprintf(stderr,
                         "usage: %s [--port 5245] [--daemon 127.0.0.1:5243] [--blynk-env PATH] [--model-v131 PATH] "
                         "[--model-v131t PATH] [--model-v13-10s PATH] [--default-model v131|v131t|v13_10s] [--web DIR] [--merge-s S]\n",
                         argv[0]);
            return false;
        }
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

    std::string error;
    if (!g_primary.load(o.model,"v131",error) || !g_alternate.load(o.alternate,"v13_10s",error)) {
        std::fprintf(stderr,"[defall_multi] %s\n",error.c_str());
        return 1;
    }
    g_idle_primary.init(g_primary,g_energy);
    g_idle_alternate.init(g_alternate,g_energy);
    g_trial_ready=g_trial.load(o.trial,"v131t",error);
    if (g_trial_ready) {
        g_idle_trial.init(g_trial,g_energy);
    } else {
        std::fprintf(stderr,"[defall_multi] C1 disabled: %s\n",error.c_str());
        if (o.default_model=="v131t") o.default_model="v131";
    }
    g_cap.active_model=o.default_model;
    Events events(o.merge_s);
    events.blynk.start(o.blynk_env,[&o]{return clientNames(o);});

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
    std::printf("[defall_multi] active=%s on :%d, Energy Gate off\n",o.default_model.c_str(),o.port);
    std::thread status(statusLoop,std::cref(o),std::ref(events));
    std::thread shared_ingest(sharedIngestLoop,std::cref(o));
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
    while (clients > 0)
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    g_cap.links.clear();
    return 0;
}
