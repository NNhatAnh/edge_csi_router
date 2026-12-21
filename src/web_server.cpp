#include "web_server.hpp"

#include <algorithm>
#include <arpa/inet.h>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

namespace {
constexpr size_t kMaximumClientWorkers = 64;

// Định tuyến lại theo shape chỉ là workaround trước khi có WMI peer pairing trong CSIParser.
// Shape bám theo AGC máy thu nhiều hơn trạm nên giữ tắt để tránh đẩy nhầm frame đã gắn đúng MAC.
constexpr bool kShapeReassign = false;

[[maybe_unused]] bool extractChannelShape(const CSIData &frame, std::array<float, 208> &out) {
    if (frame.is_partial_bw || frame.chains.size() < 2 || frame.tonesPerChain() != 212) {
        return false;
    }
    size_t k = 0;
    double sq_sum = 0.0;
    for (int c = 0; c < 2; ++c) {
        const auto &amps = frame.chains[c].amplitudes;
        if (amps.size() != 212) return false;
        double mean_c = 0.0;
        std::array<float, 104> tmp{};
        size_t j = 0;
        for (int t = 106; t < 212; ++t) {
            if (t % 53 == 26) continue;
            const float v = std::log1pf(std::max(0.0f, amps[t]));
            tmp[j++] = v;
            mean_c += v;
        }
        mean_c /= 104.0;
        for (size_t i = 0; i < 104; ++i) {
            const float d = tmp[i] - static_cast<float>(mean_c);
            out[k++] = d;
            sq_sum += static_cast<double>(d) * static_cast<double>(d);
        }
    }
    if (sq_sum <= 1.0e-8) return false;
    const float inv = static_cast<float>(1.0 / std::sqrt(sq_sum));
    for (float &v : out) v *= inv;
    return true;
}

[[maybe_unused]] float dotShape(const std::array<float, 208> &a, const std::array<float, 208> &b) {
    double s = 0.0;
    for (size_t i = 0; i < 208; ++i) {
        s += static_cast<double>(a[i]) * static_cast<double>(b[i]);
    }
    return static_cast<float>(s);
}

[[maybe_unused]] void computeShapeQuantiles(const std::array<float, 208> &shape,
                           const std::deque<std::array<float, 208>> &hist,
                           float &out_q75, float &out_q70, float &out_med) {
    if (hist.empty()) {
        out_q75 = out_q70 = out_med = 0.0f;
        return;
    }
    std::array<float, 64> sims{};
    const size_t n = std::min(hist.size(), sims.size());
    for (size_t i = 0; i < n; ++i) {
        sims[i] = dotShape(shape, hist[i]);
    }
    std::sort(sims.begin(), sims.begin() + static_cast<std::ptrdiff_t>(n), std::greater<float>());
    out_q75 = sims[n / 4];
    out_q70 = sims[(n * 3) / 10];
    out_med = sims[n / 2];
}

bool isSocketClosed(int fd) {
    if (fd < 0) return true;
    pollfd pfd{};
    pfd.fd = fd;
    pfd.events = POLLIN | POLLHUP | POLLERR;
    const int ret = poll(&pfd, 1, 0);
    if (ret > 0) {
        if (pfd.revents & (POLLHUP | POLLERR | POLLNVAL)) {
            return true;
        }
        if (pfd.revents & POLLIN) {
            char peek_buf;
            const ssize_t n = recv(fd, &peek_buf, 1, MSG_PEEK | MSG_DONTWAIT);
            if (n == 0) {
                // EOF: Client đã chủ động ngắt/đóng kết nối TCP (FIN)
                return true;
            }
            if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
                return true;
            }
        }
    }
    return false;
}

bool equalsIgnoreCase(const std::string &a, const std::string &b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

bool endsWith(const std::string &str, const std::string &suffix) {
    return str.size() >= suffix.size() &&
           str.compare(str.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool sendAll(int socket_fd, const std::string &data) {
    size_t sent = 0;
    while (sent < data.size()) {
        const ssize_t result = send(socket_fd, data.data() + sent,
                                    data.size() - sent, MSG_NOSIGNAL);
        if (result < 0) {
            if (errno == EINTR)
                continue;
            return false;
        }
        if (result == 0)
            return false;
        sent += static_cast<size_t>(result);
    }
    return true;
}

bool sendAllBytes(int socket_fd, const char *data, size_t size) {
    size_t sent = 0;
    while (sent < size) {
        const ssize_t result = send(socket_fd, data + sent,
                                    size - sent, MSG_NOSIGNAL);
        if (result < 0) {
            if (errno == EINTR)
                continue;
            return false;
        }
        if (result == 0)
            return false;
        sent += static_cast<size_t>(result);
    }
    return true;
}

int createListener(int port, int backlog) {
    const int socket_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_fd < 0)
        return -1;

    int reuse = 1;
    setsockopt(socket_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(static_cast<uint16_t>(port));
    if (bind(socket_fd, reinterpret_cast<sockaddr *>(&address),
             sizeof(address)) < 0 ||
        listen(socket_fd, backlog) < 0) {
        const int saved_errno = errno;
        close(socket_fd);
        errno = saved_errno;
        return -1;
    }
    return socket_fd;
}

std::string httpResponse(const std::string &status,
                         const std::string &content_type,
                         const std::string &body,
                         const std::string &cache_control = "no-store") {
    return "HTTP/1.1 " + status +
           "\r\n"
           "Content-Type: " +
           content_type +
           "\r\n"
           "Content-Length: " +
           std::to_string(body.size()) +
           "\r\n"
           "Access-Control-Allow-Origin: *\r\n"
           "Access-Control-Allow-Methods: GET, POST, OPTIONS, PUT, DELETE\r\n"
           "Access-Control-Allow-Headers: Content-Type, Authorization, X-Requested-With, X-Wake-Token\r\n"
           "Cache-Control: " + cache_control + "\r\n"
           "Connection: close\r\n\r\n" +
           body;
}

bool extractJsonString(const std::string &body, const std::string &key, std::string &out) {
    const std::string needle = "\"" + key + "\"";
    const size_t pos = body.find(needle);
    if (pos == std::string::npos) return false;
    const size_t colon = body.find(':', pos + needle.size());
    if (colon == std::string::npos) return false;
    const size_t q1 = body.find('\"', colon + 1);
    if (q1 == std::string::npos) return false;
    const size_t q2 = body.find('\"', q1 + 1);
    if (q2 == std::string::npos) return false;
    out = body.substr(q1 + 1, q2 - q1 - 1);
    return true;
}

bool extractJsonBool(const std::string &body, const std::string &key, bool &out) {
    const std::string needle = "\"" + key + "\"";
    const size_t pos = body.find(needle);
    if (pos == std::string::npos) return false;
    const size_t colon = body.find(':', pos + needle.size());
    if (colon == std::string::npos) return false;
    const std::string sub = body.substr(colon + 1, 16);
    if (sub.find("true") != std::string::npos) { out = true; return true; }
    if (sub.find("false") != std::string::npos) { out = false; return true; }
    return false;
}

bool extractJsonInt(const std::string &body, const std::string &key, int &out) {
    const std::string needle = "\"" + key + "\"";
    const size_t pos = body.find(needle);
    if (pos == std::string::npos) return false;
    const size_t colon = body.find(':', pos + needle.size());
    if (colon == std::string::npos) return false;
    try {
        out = std::stoi(body.substr(colon + 1, 16));
        return true;
    } catch (...) {
        return false;
    }
}

std::string normalizeMacLowerStr(std::string mac) {
    std::transform(mac.begin(), mac.end(), mac.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return mac;
}

std::string normalizeMacUpperStr(std::string mac) {
    std::transform(mac.begin(), mac.end(), mac.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return mac;
}

uint64_t steadyNowNs() {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

void extractJsonStringArray(const std::string &body, const std::string &key,
                            std::vector<std::string> &out) {
    out.clear();
    const std::string needle = "\"" + key + "\"";
    const size_t pos = body.find(needle);
    if (pos == std::string::npos) return;
    const size_t arr_start = body.find('[', pos + needle.size());
    if (arr_start == std::string::npos) return;
    const size_t arr_end = body.find(']', arr_start + 1);
    if (arr_end == std::string::npos) return;

    size_t cur = arr_start + 1;
    while (cur < arr_end) {
        const size_t q1 = body.find('\"', cur);
        if (q1 == std::string::npos || q1 >= arr_end) break;
        const size_t q2 = body.find('\"', q1 + 1);
        if (q2 == std::string::npos || q2 > arr_end) break;
        std::string val = body.substr(q1 + 1, q2 - q1 - 1);
        if (!val.empty()) out.push_back(std::move(val));
        cur = q2 + 1;
    }
}

void extractCfrTargetsFromJson(const std::string &body,
                               std::vector<CaptureTargetConfig> &out) {
    out.clear();
    const std::string needle = "\"targets\"";
    const size_t pos = body.find(needle);
    if (pos == std::string::npos) return;
    const size_t arr_start = body.find('[', pos + needle.size());
    if (arr_start == std::string::npos) return;
    const size_t arr_end = body.find(']', arr_start + 1);
    if (arr_end == std::string::npos) return;

    size_t cur = arr_start + 1;
    while (cur < arr_end) {
        const size_t obj_start = body.find('{', cur);
        if (obj_start == std::string::npos || obj_start >= arr_end) break;
        const size_t obj_end = body.find('}', obj_start + 1);
        if (obj_end == std::string::npos || obj_end > arr_end) break;

        const std::string obj = body.substr(obj_start, obj_end - obj_start + 1);
        CaptureTargetConfig t;
        t.bandwidth = -1;
        extractJsonString(obj, "mac", t.mac);
        extractJsonString(obj, "ip", t.ip);
        extractJsonInt(obj, "bandwidth", t.bandwidth);
        if (!t.mac.empty()) {
            out.push_back(std::move(t));
        }
        cur = obj_end + 1;
    }
}

std::string getQueryParam(const std::string &raw_target, const std::string &key) {
    const size_t qpos = raw_target.find('?');
    if (qpos == std::string::npos) return "";
    const std::string qs = raw_target.substr(qpos + 1);
    const std::string needle = key + "=";
    size_t pos = 0;
    while (pos < qs.size()) {
        if (qs.compare(pos, needle.size(), needle) == 0) {
            const size_t vstart = pos + needle.size();
            const size_t amp = qs.find('&', vstart);
            return (amp == std::string::npos) ? qs.substr(vstart) : qs.substr(vstart, amp - vstart);
        }
        const size_t next = qs.find('&', pos);
        if (next == std::string::npos) break;
        pos = next + 1;
    }
    return "";
}

void appendCfrStatusJson(std::ostringstream &ss,
                         const CFRCaptureStatus &status,
                         const ProberStatus &pstat,
                         const CSIParser::Stats &pstats,
                         bool include_error) {
    ss << "\"running\":" << (status.running ? "true" : "false")
       << ",\"capture_mode\":\"" << status.capture_mode << "\""
       << ",\"max_multi_targets\":" << status.max_multi_targets
       << ",\"profile\":\"" << status.profile << "\""
       << ",\"target_mac\":\"" << status.target_mac << "\""
       << ",\"target_ip\":\"" << status.target_ip << "\""
       << ",\"targets\":[";
    for (size_t i = 0; i < status.targets.size(); ++i) {
        if (i > 0) ss << ",";
        const auto &t = status.targets[i];
        ss << "{\"mac\":\"" << escapeJsonString(t.mac) << "\""
           << ",\"ip\":\"" << escapeJsonString(t.ip) << "\""
           << ",\"bandwidth\":" << t.bandwidth
           << ",\"requested_bandwidth\":" << t.requested_bandwidth
           << ",\"bandwidth_fallback\":" << (t.bandwidth_fallback ? "true" : "false")
           << ",\"cfr_enabled\":" << (t.cfr_enabled ? "true" : "false")
           << ",\"connected\":" << (t.connected ? "true" : "false")
           << ",\"error\":\"" << escapeJsonString(t.error) << "\"}";
    }
    ss << "]"
       << ",\"iface\":\"" << status.iface << "\""
       << ",\"phy\":\"" << status.phy << "\""
       << ",\"hw\":\"" << status.hw << "\""
       << ",\"mac_dev\":\"" << status.mac_dev << "\""
       << ",\"bandwidth\":" << status.bandwidth
       << ",\"requested_bandwidth\":" << status.requested_bandwidth
       << ",\"bandwidth_fallback\":" << (status.bandwidth_fallback ? "true" : "false")
       << ",\"period\":" << status.period
       << ",\"probe_interval_ms\":" << status.probe_interval_ms
       << ",\"probe_protocol\":\"" << status.probe_protocol << "\""
       << ",\"record_raw\":" << (status.record_raw ? "true" : "false")
       << ",\"recording_active\":" << (status.recording_active ? "true" : "false")
       << ",\"strict_80mhz\":" << (status.strict_80mhz ? "true" : "false")
       << ",\"filter_mac\":" << (status.filter_mac ? "true" : "false")
       << ",\"lease_sec\":" << status.lease_sec
       << ",\"session_id\":\"" << status.session_id << "\""
       << ",\"sha256\":\"" << status.sha256 << "\""
       << ",\"raw_bytes\":" << status.raw_bytes
       << ",\"latest_file\":\"" << status.latest_file << "\""
       << ",\"latest_file_size\":" << status.latest_file_size
       << ",\"stimulus_available\":" << (!status.stimulus_file.empty() ? "true" : "false")
       << ",\"session_available\":" << (!status.session_file.empty() ? "true" : "false")
       << ",\"pid\":" << status.pid
       << ",\"uptime_sec\":" << status.uptime_sec;
    if (include_error) {
        ss << ",\"last_error\":\"" << escapeJsonString(status.last_error) << "\"";
    }
    ss << ",\"stimulus\":" << pstat.toStimulusJson()
       << ",\"parser\":{\"frames_valid\":" << pstats.frames_valid
       << ",\"frames_filtered_mac\":" << pstats.frames_filtered_mac
       << ",\"frames_incomplete\":" << pstats.frames_incomplete
       << ",\"tsf_duplicates\":" << pstats.tsf_duplicates
       << ",\"tsf_resets\":" << pstats.tsf_resets
       << ",\"tsf_out_of_order\":" << pstats.tsf_out_of_order
       << ",\"frame_sync_drops\":" << pstats.frame_sync_drops
       << ",\"frames_zero_rxmeta\":" << pstats.frames_zero_rxmeta
       << ",\"frames_partial_bw\":" << pstats.frames_partial_bw
       << ",\"frames_partial_bw_mask\":" << pstats.frames_partial_bw_mask
       << ",\"frames_partial_bw_amp\":" << pstats.frames_partial_bw_amp
       << ",\"frames_partial_bw_dup\":" << pstats.frames_partial_bw_dup
       << ",\"frames_partial_bw_b23_rescued\":" << pstats.frames_partial_bw_b23_rescued
       << ",\"frames_partial_bw_single_sb_rescued\":" << pstats.frames_partial_bw_single_sb_rescued
       << ",\"frames_wmi_paired\":" << pstats.frames_wmi_paired
       << ",\"frames_relabelled\":" << pstats.frames_relabelled
       << ",\"frames_unpaired\":" << pstats.frames_unpaired << "}"
       << ",\"available_bandwidths\":[";
    for (size_t b = 0; b < status.available_bandwidths.size(); ++b) {
        if (b > 0) ss << ",";
        ss << status.available_bandwidths[b];
    }
    ss << "]";
}
} // namespace

WebServer::WebServer(int web_port, int ingest_port, std::string web_root,
                     ActiveProber *prober, CFRController *cfr_controller)
    : web_port_(web_port), ingest_port_(ingest_port),
      web_root_(std::move(web_root)), prober_(prober),
      cfr_controller_(cfr_controller), web_fd_(-1), ingest_fd_(-1),
      is_running_(false) {}

WebServer::~WebServer() { stop(); }

bool WebServer::start() {
    if (is_running_)
        return true;

    const int web_socket = createListener(web_port_, 64);
    if (web_socket < 0) {
        std::cerr << "[Web] Cannot listen on port " << web_port_ << ": "
                  << std::strerror(errno) << '\n';
        return false;
    }

    const int ingest_socket = createListener(ingest_port_, 8);
    if (ingest_socket < 0) {
        std::cerr << "[Ingest] Cannot listen on port " << ingest_port_ << ": "
                  << std::strerror(errno) << '\n';
        close(web_socket);
        return false;
    }

    web_fd_ = web_socket;
    ingest_fd_ = ingest_socket;
    is_running_ = true;

    try {
        web_thread_ = std::thread(&WebServer::runWebServer, this);
        ingest_thread_ = std::thread(&WebServer::runIngestServer, this);
    } catch (const std::exception &error) {
        std::cerr << "[Server] Cannot start listener threads: " << error.what()
                  << '\n';
        stop();
        return false;
    }

    std::cout << "[Edge CSI] Web dashboard: http://" << getLocalIP() << ':'
              << web_port_ << "/\n"
              << "[Edge CSI] SSE stream:    http://" << getLocalIP() << ':'
              << web_port_ << "/events\n"
              << "[Edge CSI] Relay ingest:  tcp://" << getLocalIP() << ':'
              << ingest_port_ << '\n';
    return true;
}

void WebServer::stop() {
    {
        std::lock_guard<std::mutex> lock(workers_mutex_);
        if (!is_running_.exchange(false))
            return;
    }
    sse_cv_.notify_all();
    stopAndResetDeviceContexts();
    {
        std::lock_guard<std::mutex> rlock(raw_subs_mutex_);
        for (auto &sub : raw_subscribers_) {
            std::lock_guard<std::mutex> slock(sub->mutex);
            sub->closed = true;
            sub->cv.notify_all();
        }
    }

    const int web_socket = web_fd_.exchange(-1);
    if (web_socket >= 0) {
        shutdown(web_socket, SHUT_RDWR);
        close(web_socket);
    }
    const int ingest_socket = ingest_fd_.exchange(-1);
    if (ingest_socket >= 0) {
        shutdown(ingest_socket, SHUT_RDWR);
        close(ingest_socket);
    }

    {
        std::lock_guard<std::mutex> lock(workers_mutex_);
        for (const int client_fd : clients_)
            shutdown(client_fd, SHUT_RDWR);
    }

    if (web_thread_.joinable())
        web_thread_.join();
    if (ingest_thread_.joinable())
        ingest_thread_.join();

    {
        std::unique_lock<std::mutex> lock(workers_mutex_);
        workers_changed_.wait(lock, [this] { return active_workers_ == 0; });
    }
}

std::shared_ptr<WebServer::DeviceContext> WebServer::findDeviceContext(const std::string &mac_raw) const {
    const std::string key = normalizeMacLowerStr(mac_raw);
    std::lock_guard<std::mutex> lock(devices_mutex_);
    if (!key.empty()) {
        auto it = devices_.find(key);
        if (it != devices_.end()) return it->second;
    }
    if (!primary_mac_key_.empty()) {
        auto it = devices_.find(primary_mac_key_);
        if (it != devices_.end()) return it->second;
    }
    if (!device_order_.empty()) {
        auto it = devices_.find(device_order_.front());
        if (it != devices_.end()) return it->second;
    }
    return nullptr;
}

std::shared_ptr<WebServer::DeviceContext> WebServer::getOrCreateDeviceContext(
    const std::string &mac_raw, const std::string &ip,
    const std::string &iface, const std::string &hostname) {
    const std::string key = normalizeMacLowerStr(mac_raw.empty() ? "default" : mac_raw);
    std::shared_ptr<DeviceContext> ctx;
    {
        std::lock_guard<std::mutex> lock(devices_mutex_);
        auto it = devices_.find(key);
        if (it != devices_.end()) {
            ctx = it->second;
            std::lock_guard<std::mutex> slock(ctx->state_mutex);
            if (!ip.empty() && ctx->ip.empty()) ctx->ip = ip;
            if (!iface.empty() && ctx->iface.empty()) ctx->iface = iface;
            if (!hostname.empty()) ctx->hostname = hostname;
        } else {
            ctx = std::make_shared<DeviceContext>();
            ctx->mac_key = key;
            ctx->mac_upper = normalizeMacUpperStr(mac_raw.empty() ? "DEFAULT" : mac_raw);
            ctx->ip = ip;
            ctx->iface = iface.empty() ? "phy00.0-0" : iface;
            ctx->hostname = hostname;
            devices_[key] = ctx;
            device_order_.push_back(key);
            if (primary_mac_key_.empty()) {
                primary_mac_key_ = key;
            }
            if ((!cfr_controller_ || !cfr_controller_->isCapturingLive()) && device_order_.size() > 1) {
                capture_mode_ = "multi";
            }
        }
    }
    startDeviceWorker(ctx);
    return ctx;
}

void WebServer::startDeviceWorker(const std::shared_ptr<DeviceContext> &ctx) {
    if (!ctx) return;
    std::lock_guard<std::mutex> lock(ctx->inbox_mutex);
    if (ctx->worker_running) return;
    ctx->stop_worker = false;
    ctx->worker_running = true;
    ctx->worker = std::thread([this, ctx]() {
        while (true) {
            CSIData frame;
            {
                std::unique_lock<std::mutex> qlock(ctx->inbox_mutex);
                ctx->inbox_cv.wait(qlock, [&] {
                    return ctx->stop_worker || !ctx->inbox.empty();
                });
                if (ctx->stop_worker) break;
                frame = std::move(ctx->inbox.front());
                ctx->inbox.pop_front();
            }
            processDeviceFrame(ctx, std::move(frame));
        }
    });
}

double WebServer::computeSlidingFps(std::deque<uint64_t> &frame_times_ns, uint64_t now_ns) {
    constexpr uint64_t kWindowNs = 2000000000ULL; // 2.0 s
    while (!frame_times_ns.empty() && now_ns >= frame_times_ns.front() &&
           (now_ns - frame_times_ns.front()) > kWindowNs) {
        frame_times_ns.pop_front();
    }
    if (frame_times_ns.empty()) {
        return 0.0;
    }
    const double raw_span_s = (now_ns >= frame_times_ns.front())
        ? static_cast<double>(now_ns - frame_times_ns.front()) * 1.0e-9
        : 0.0;
    if (frame_times_ns.size() == 1) {
        const double span_s = std::max(1.0, raw_span_s);
        return 1.0 / span_s;
    }
    const double span_s = std::clamp(raw_span_s, 0.1, 2.0);
    return static_cast<double>(frame_times_ns.size()) / span_s;
}

void WebServer::stopAndResetDeviceContexts() {
    std::unordered_map<std::string, std::shared_ptr<DeviceContext>> old_devices;
    {
        std::lock_guard<std::mutex> lock(devices_mutex_);
        old_devices.swap(devices_);
        device_order_.clear();
        primary_mac_key_.clear();
        capture_mode_ = "single";
        session_origin_ready_ = false;
        session_tsf_origin_us_ = 0;
        session_host_origin_ns_ = 0;
        reassigned_frames_total_ = 0;
    }
    for (auto &kv : old_devices) {
        auto &ctx = kv.second;
        if (!ctx) continue;
        {
            std::lock_guard<std::mutex> qlock(ctx->inbox_mutex);
            ctx->stop_worker = true;
        }
        ctx->inbox_cv.notify_all();
        if (ctx->worker.joinable()) {
            ctx->worker.join();
        }
    }
    {
        std::lock_guard<std::mutex> slock(sse_mutex_);
        ++global_sequence_;
    }
    sse_cv_.notify_all();
}

void WebServer::configureReplayDevices(const std::vector<std::string> &macs) {
    stopAndResetDeviceContexts();
    std::lock_guard<std::mutex> lock(devices_mutex_);
    capture_mode_ = (macs.size() > 1) ? "multi" : "single";
    for (const auto &m : macs) {
        const std::string key = normalizeMacLowerStr(m);
        if (key.empty() || devices_.count(key)) continue;
        auto ctx = std::make_shared<DeviceContext>();
        ctx->mac_key = key;
        ctx->mac_upper = normalizeMacUpperStr(m);
        ctx->iface = "phy00.0-0";
        devices_[key] = ctx;
        device_order_.push_back(key);
        if (primary_mac_key_.empty()) primary_mac_key_ = key;
    }
}

void WebServer::processDeviceFrame(const std::shared_ptr<DeviceContext> &ctx, CSIData frame) {
    if (!ctx) return;
    const uint64_t now_ns = steadyNowNs();

    int fallback_rssi = 0;
    std::string target_mac_upper;
    std::string target_hostname;
    bool need_sync_profile = false;
    float spectral_spread = 0.0f;
    {
        std::lock_guard<std::mutex> lock(ctx->state_mutex);
        const std::string cap_iface = !ctx->iface.empty()
            ? ctx->iface
            : (cfr_controller_ ? cfr_controller_->getCaptureIface() : "phy00.0-0");
        if (cap_iface != ctx->last_capture_iface && !cap_iface.empty()) {
            ctx->last_capture_iface = cap_iface;
            const float f_mhz = cfr_controller_
                ? CFRController::getFrequencyFromIface(cap_iface)
                : 5210.0f;
            ctx->distance_estimator.setFrequencyMHz(f_mhz);
            ctx->capture_frequency_mhz = f_mhz;
        }
        frame.csi_frequency_mhz = ctx->capture_frequency_mhz;

        if (ctx->has_shared_origin) {
            ctx->motion_detector.setSharedOrigin(ctx->shared_tsf_origin_us, ctx->shared_host_origin_ns);
        }
        ctx->motion_detector.update(frame);
        spectral_spread = ctx->motion_detector.getLatestSpectralSpread(1.2);
        // Nếu đang thu chế độ mở (!strict_80mhz) và phần cứng đóng vỏ 3x212 nhưng chỉ có 1 subband 20 MHz sạch:
        // cắt gọn thành 54 tone trước khi vào DistanceEstimator, LinkStabilityEstimator và /latest_csi.json
        const bool strict_80 = (cfr_controller_ && cfr_controller_->isStrict80Mhz());
        if (!strict_80 && frame.channel_bw == 2 && frame.tonesPerChain() == 212 &&
            !frame.doppler_b23_usable && frame.usable_20mhz_block >= 0 && frame.usable_20mhz_block < 4) {
            frame = makeRescued20MHzSubbandFrame(frame, frame.usable_20mhz_block);
        }
        // WaveDetector RF trong daemon đã chuyển sang wake_native; bỏ qua cập nhật rỗng để giảm tải CPU ở 3 ms
        ctx->distance_estimator.setChannelBandwidth(frame.channel_bw);

        if (!ctx->target_profile_synced && !ctx->mac_upper.empty()) {
            ctx->target_profile_synced = true;
            need_sync_profile = true;
            target_mac_upper = ctx->mac_upper;
            target_hostname = ctx->hostname;
        }
        fallback_rssi = ctx->cached_fallback_rssi;
    }

    if (need_sync_profile) {
        if (target_hostname.empty() && prober_) {
            ProberStatus pstat = prober_->getStatus(false);
            for (const auto &c : pstat.clients) {
                if (equalsIgnoreCase(c.mac, target_mac_upper)) {
                    target_hostname = c.hostname;
                    break;
                }
            }
        }
        std::lock_guard<std::mutex> lock(ctx->state_mutex);
        ctx->hostname = target_hostname;
        ctx->distance_estimator.setTargetDevice(target_mac_upper, target_hostname);
    }

    // Cache RSSI từ kernel station dump tối đa mỗi 500ms
    const auto now_tp = std::chrono::steady_clock::now();
    bool check_rssi = false;
    {
        std::lock_guard<std::mutex> lock(ctx->state_mutex);
        if (prober_ && !ctx->mac_upper.empty() &&
            std::chrono::duration_cast<std::chrono::milliseconds>(now_tp - ctx->last_rssi_check_time).count() >= 500) {
            ctx->last_rssi_check_time = now_tp;
            check_rssi = true;
            target_mac_upper = ctx->mac_upper;
        }
    }
    if (check_rssi) {
        ProberStatus pstat = prober_->getStatus(false);
        for (const auto &c : pstat.clients) {
            if (equalsIgnoreCase(c.mac, target_mac_upper)) {
                int sig = std::atoi(c.signal_dbm.c_str());
                if (sig < 0 && sig > -100) {
                    std::lock_guard<std::mutex> lock(ctx->state_mutex);
                    ctx->cached_fallback_rssi = sig;
                    fallback_rssi = sig;
                }
                break;
            }
        }
    }

    {
        std::lock_guard<std::mutex> lock(ctx->state_mutex);
        ctx->distance_estimator.process(frame, fallback_rssi);
        ctx->link_stability_estimator.process(frame);

        const bool is_macro_moving =
            (frame.motion_calibrated && frame.presence_detected) ||
            frame.wave_detected;
        frame.presence_detected = is_macro_moving;
        ctx->pet_human_classifier.update(frame, spectral_spread);

        if (!frame.motion_calibrated && !frame.wave_detected) {
            frame.presence_status = "calibrating";
            frame.macro_activity = "none";
        } else if (is_macro_moving) {
            if (frame.wave_detected) {
                frame.presence_status = "human_moving";
                frame.macro_activity = "waving";
            } else if (frame.target_class == "pet") {
                frame.presence_status = "pet_moving";
                frame.macro_activity = "moving";
            } else {
                frame.presence_status = "human_moving";
                frame.macro_activity = "moving";
            }
        } else {
            frame.presence_status = "empty_room";
            frame.macro_activity = "none";
        }

        ctx->frame_times_ns.push_back(now_ns);
        ctx->fps_ema = computeSlidingFps(ctx->frame_times_ns, now_ns);
        ctx->last_frame_mono_ns = now_ns;
        ctx->latest_frame = std::move(frame);
        ctx->has_frame = true;
        ++ctx->valid_frames;
        ++ctx->sequence;
    }

    if (prober_) {
        std::string mac_notify;
        std::string ip_notify;
        {
            std::lock_guard<std::mutex> lock(ctx->state_mutex);
            mac_notify = ctx->mac_upper;
            ip_notify = ctx->ip;
        }
        prober_->notifyCsiActivity(mac_notify, ip_notify);
    }

    {
        std::lock_guard<std::mutex> slock(sse_mutex_);
        ++global_sequence_;
    }
    sse_cv_.notify_all();
}

void WebServer::publish(const CSIData &frame) {
    CSIData routed_frame = frame;
    const std::string raw_mac = !routed_frame.peer_mac.empty() ? routed_frame.peer_mac : routed_frame.ap_mac;
    std::string target_key = normalizeMacLowerStr(raw_mac);
    std::shared_ptr<DeviceContext> ctx;

    {
        std::lock_guard<std::mutex> lock(devices_mutex_);
        if (!target_key.empty()) {
            auto it = devices_.find(target_key);
            if (it != devices_.end()) {
                ctx = it->second;
            }
        }
        // Ở chế độ thu 1 thiết bị đang chạy live (hoặc frame thiếu MAC): đẩy vào thiết bị chính
        if (!ctx && capture_mode_ == "single" && !primary_mac_key_.empty() &&
            ((cfr_controller_ && cfr_controller_->isCapturingLive()) || target_key.empty())) {
            auto it = devices_.find(primary_mac_key_);
            if (it != devices_.end()) {
                ctx = it->second;
            }
        }
        // Ở chế độ multi live: bỏ qua MAC lạ không nằm trong danh sách targets đã đăng ký
        if (!ctx && capture_mode_ == "multi" && cfr_controller_ && cfr_controller_->isCapturingLive()) {
            return;
        }
    }

    if (!ctx) {
        ctx = getOrCreateDeviceContext(raw_mac);
    }
    if (!ctx) return;

    // Định tuyến lại theo shape chỉ chạy khi bật kShapeReassign (đã thay bằng WMI pairing trong CSIParser)
    std::array<float, DeviceContext::kShapeDim> shape{};
    bool has_shape = false;
    if constexpr (kShapeReassign) {
        has_shape = extractChannelShape(routed_frame, shape);
    }
    const std::shared_ptr<DeviceContext> orig_ctx = ctx;
    const uint64_t pkt_ts_ns = (routed_frame.timestamp_ns > 0) ? routed_frame.timestamp_ns : steadyNowNs();
    {
        std::lock_guard<std::mutex> lock(devices_mutex_);
        if constexpr (kShapeReassign) {
            if (has_shape && devices_.size() >= 2 && orig_ctx->raw_shape_hist.size() >= 18) {
            const bool keep_smooth = orig_ctx->has_last_kept_shape &&
                                     (pkt_ts_ns >= orig_ctx->last_kept_ns) &&
                                     ((pkt_ts_ns - orig_ctx->last_kept_ns) <= 120000000ULL) &&
                                     (dotShape(shape, orig_ctx->last_kept_shape) >= 0.80f);
            if (!keep_smooth) {
                float self_q75 = 0.0f, self_q70 = 0.0f, self_med = 0.0f;
                computeShapeQuantiles(shape, orig_ctx->raw_shape_hist, self_q75, self_q70, self_med);

                std::shared_ptr<DeviceContext> best_other;
                float best_other_med = -2.0f;
                float best_other_q75 = -2.0f;
                for (const auto &kv : devices_) {
                    const auto &other = kv.second;
                    if (!other || other == orig_ctx || other->raw_shape_hist.size() < 18) continue;
                    const bool recently_active = (other->last_raw_frame_ns == 0) ||
                                                 (pkt_ts_ns <= other->last_raw_frame_ns) ||
                                                 ((pkt_ts_ns - other->last_raw_frame_ns) <= 3000000000ULL);
                    if (!recently_active) continue;
                    float oq75 = 0.0f, oq70 = 0.0f, omed = 0.0f;
                    computeShapeQuantiles(shape, other->raw_shape_hist, oq75, oq70, omed);
                    if (omed > best_other_med) {
                        best_other_med = omed;
                        best_other_q75 = oq75;
                        best_other = other;
                    }
                }
                if (best_other && best_other_med > self_q70 + 0.12f && best_other_q75 >= 0.80f) {
                    ctx = best_other;
                    routed_frame.peer_mac = best_other->mac_key;
                    ++reassigned_frames_total_;
                    ++best_other->reassigned_in_frames;
                    if (!routed_frame.has_wmi_rxmeta) {
                        // Tránh mang fallback RSSI cũ của raw_mac sang DistanceEstimator của TX đích
                        routed_frame.rssi_comb_db = 0;
                    }
                }
            }
        }
            if (has_shape) {
                if (ctx == orig_ctx) {
                    orig_ctx->last_kept_shape = shape;
                    orig_ctx->has_last_kept_shape = true;
                    orig_ctx->last_kept_ns = pkt_ts_ns;
                }
                if (orig_ctx->raw_shape_hist.size() >= DeviceContext::kRawShapeHistLen) {
                    orig_ctx->raw_shape_hist.pop_front();
                }
                orig_ctx->raw_shape_hist.push_back(shape);
            }
        }
        orig_ctx->last_raw_frame_ns = pkt_ts_ns;

        if (!session_origin_ready_) {
            session_tsf_origin_us_ =
                (routed_frame.chip_tsf_us > 0) ? routed_frame.chip_tsf_us : (routed_frame.timestamp_ns / 1000ULL);
            session_host_origin_ns_ = routed_frame.timestamp_ns;
            session_origin_ready_ = true;
        }
        if (!ctx->has_shared_origin) {
            ctx->has_shared_origin = true;
            ctx->shared_tsf_origin_us = session_tsf_origin_us_;
            ctx->shared_host_origin_ns = session_host_origin_ns_;
        }

        if (ctx->has_last_raw_tsf && routed_frame.raw_chip_tsf_us + 1000000ULL < ctx->last_raw_tsf_us) {
            ctx->tsf_offset_us = ctx->last_mono_tsf_us + 1000ULL - routed_frame.raw_chip_tsf_us;
        }
        const uint64_t demux_tsf = routed_frame.raw_chip_tsf_us + ctx->tsf_offset_us;
        routed_frame.chip_tsf_us = demux_tsf;
        ctx->has_last_raw_tsf = true;
        ctx->last_raw_tsf_us = routed_frame.raw_chip_tsf_us;
        ctx->last_mono_tsf_us = demux_tsf;
    }

    startDeviceWorker(ctx);

    {
        std::lock_guard<std::mutex> qlock(ctx->inbox_mutex);
        constexpr size_t kMaxInboxFrames = 512;
        if (ctx->inbox.size() >= kMaxInboxFrames) {
            ctx->inbox.pop_front();
        }
        ctx->inbox.push_back(std::move(routed_frame));
    }
    ctx->inbox_cv.notify_one();
}

void WebServer::publishRawBytes(const uint8_t *data, size_t size) {
    if (!data || size == 0) return;
    constexpr size_t kMaxSubscriberQueueBytes = 4 * 1024 * 1024;
    std::lock_guard<std::mutex> rlock(raw_subs_mutex_);
    for (auto &sub : raw_subscribers_) {
        std::lock_guard<std::mutex> slock(sub->mutex);
        if (sub->closed) continue;
        if (sub->queue.size() + size > kMaxSubscriberQueueBytes) {
            sub->closed = true;
            sub->cv.notify_all();
            continue;
        }
        sub->queue.insert(sub->queue.end(), data, data + size);
        sub->cv.notify_one();
    }
}

void WebServer::updateParserStats(const CSIParser::Stats &stats) {
    std::lock_guard<std::mutex> lock(devices_mutex_);
    parser_stats_ = stats;
}

CSIParser::Stats WebServer::getParserStats() const {
    std::lock_guard<std::mutex> lock(devices_mutex_);
    return parser_stats_;
}

void WebServer::resetMotionCalibration() {
    std::vector<std::shared_ptr<DeviceContext>> list;
    {
        std::lock_guard<std::mutex> lock(devices_mutex_);
        for (const auto &k : device_order_) {
            auto it = devices_.find(k);
            if (it != devices_.end() && it->second) list.push_back(it->second);
        }
    }
    for (auto &ctx : list) {
        {
            std::lock_guard<std::mutex> qlock(ctx->inbox_mutex);
            ctx->inbox.clear();
        }
        std::lock_guard<std::mutex> slock(ctx->state_mutex);
        ctx->motion_detector.reset();
        ctx->wave_detector.reset();
        ctx->distance_estimator.reset();
        ctx->link_stability_estimator.reset();
        ctx->pet_human_classifier.reset();
        if (ctx->has_frame) {
            ctx->latest_frame.motion_score = 0.0f;
            ctx->latest_frame.doppler_score = 0.0f;
            ctx->latest_frame.doppler_energy_db = 0.0f;
            ctx->latest_frame.doppler_hz = 0.0f;
            ctx->latest_frame.doppler_velocity_mps = 0.0f;
            ctx->latest_frame.doppler_accel_mps2 = 0.0f;
            ctx->latest_frame.doppler_rms_db = 0.0f;
            ctx->latest_frame.doppler_quiet_floor_db = -38.0f;
            ctx->latest_frame.doppler_ready = false;
            ctx->latest_frame.motion_threshold_high = 0.0f;
            ctx->latest_frame.motion_threshold_low = 0.0f;
            ctx->latest_frame.motion_window_samples = 0;
            ctx->latest_frame.motion_calibration_frames = 0;
            ctx->latest_frame.motion_calibration_stable = false;
            ctx->latest_frame.motion_ready = false;
            ctx->latest_frame.motion_calibrated = false;
            ctx->latest_frame.presence_detected = false;
            ctx->latest_frame.presence_status = "calibrating";
            ctx->latest_frame.macro_activity = "none";
            ++ctx->sequence;
        }
    }
    {
        std::lock_guard<std::mutex> slock(sse_mutex_);
        ++global_sequence_;
    }
    sse_cv_.notify_all();
}

void WebServer::runWebServer() {
    while (is_running_) {
        const int listener = web_fd_.load();
        if (listener < 0)
            break;

        sockaddr_in client_address{};
        socklen_t address_size = sizeof(client_address);
        const int client_fd =
            accept(listener, reinterpret_cast<sockaddr *>(&client_address),
                   &address_size);
        if (client_fd < 0) {
            if (!is_running_)
                break;
            if (errno == EINTR)
                continue;
            std::cerr << "[Web] accept failed: " << std::strerror(errno)
                      << '\n';
            continue;
        }

        startClientWorker(client_fd, true);
    }
}

void WebServer::runIngestServer() {
    while (is_running_) {
        const int listener = ingest_fd_.load();
        if (listener < 0)
            break;

        sockaddr_in client_address{};
        socklen_t address_size = sizeof(client_address);
        const int client_fd =
            accept(listener, reinterpret_cast<sockaddr *>(&client_address),
                   &address_size);
        if (client_fd < 0) {
            if (!is_running_)
                break;
            if (errno == EINTR)
                continue;
            std::cerr << "[Ingest] accept failed: " << std::strerror(errno)
                      << '\n';
            continue;
        }

        startClientWorker(client_fd, false);
    }
}

void WebServer::startClientWorker(int client_fd, bool web_client) {
    if (web_client) {
        struct timeval tv{2, 0};
        setsockopt(client_fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(client_fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    }
    {
        std::lock_guard<std::mutex> lock(workers_mutex_);
        if (!is_running_) {
            close(client_fd);
            return;
        }
        if (active_workers_ >= kMaximumClientWorkers) {
            if (web_client)
                sendAll(client_fd, httpResponse("503 Service Unavailable",
                                                "text/plain; charset=utf-8",
                                                "Too many active clients"));
            close(client_fd);
            return;
        }
        try {
            clients_.insert(client_fd);
        } catch (const std::exception &error) {
            std::cerr << "[Server] Cannot register client: " << error.what()
                      << '\n';
            close(client_fd);
            return;
        }
        ++active_workers_;
    }

    try {
        std::thread worker([this, client_fd, web_client] {
            try {
                if (web_client)
                    handleWebClient(client_fd);
                else
                    handleIngestClient(client_fd);
            } catch (const std::exception &error) {
                std::cerr << "[Server] Client handler failed: " << error.what()
                          << '\n';
            } catch (...) {
                std::cerr << "[Server] Client handler failed with an unknown "
                             "exception\n";
            }

            shutdown(client_fd, SHUT_RDWR);
            close(client_fd);
            {
                std::lock_guard<std::mutex> lock(workers_mutex_);
                clients_.erase(client_fd);
                --active_workers_;
            }
            workers_changed_.notify_all();
        });
        worker.detach();
    } catch (const std::exception &error) {
        std::cerr << "[Server] Cannot start client handler: " << error.what()
                  << '\n';
        close(client_fd);
        {
            std::lock_guard<std::mutex> lock(workers_mutex_);
            clients_.erase(client_fd);
            --active_workers_;
        }
        workers_changed_.notify_all();
    }
}

bool WebServer::readHttpRequest(int client_fd, std::string &full_request,
                                std::string &body_out, int &http_error_status) {
    full_request.clear();
    body_out.clear();
    http_error_status = 0;

    constexpr size_t kMaxHttpRequestBytes = 65536;
    struct timeval rcv_tv{};
    rcv_tv.tv_sec = 2;
    rcv_tv.tv_usec = 0;
    setsockopt(client_fd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&rcv_tv, sizeof(rcv_tv));

    auto restoreTimeout = [&]() {
        struct timeval zero_tv{};
        setsockopt(client_fd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&zero_tv, sizeof(zero_tv));
    };

    auto parseContentLength = [](const std::string &headers, size_t &out_len) -> bool {
        std::string lower = headers;
        std::transform(lower.begin(), lower.end(), lower.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        const size_t pos = lower.find("\r\ncontent-length:");
        const size_t alt = (pos != std::string::npos) ? (pos + 17)
                                                      : (lower.rfind("content-length:", 0) == 0 ? 15 : std::string::npos);
        if (alt == std::string::npos) return false;
        size_t i = alt;
        while (i < lower.size() && (lower[i] == ' ' || lower[i] == '\t')) ++i;
        if (i >= lower.size() || !std::isdigit(static_cast<unsigned char>(lower[i]))) return false;
        unsigned long long val = 0;
        while (i < lower.size() && std::isdigit(static_cast<unsigned char>(lower[i]))) {
            val = val * 10ULL + static_cast<unsigned long long>(lower[i] - '0');
            if (val > kMaxHttpRequestBytes) {
                out_len = kMaxHttpRequestBytes + 1;
                return true;
            }
            ++i;
        }
        out_len = static_cast<size_t>(val);
        return true;
    };

    char chunk[4096];
    size_t header_end = std::string::npos;
    bool has_cl = false;
    size_t content_length = 0;

    while (true) {
        if (header_end != std::string::npos && has_cl &&
            full_request.size() >= header_end + 4 + content_length) {
            break;
        }
        const ssize_t n = recv(client_fd, chunk, sizeof(chunk), 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            http_error_status = (errno == EAGAIN || errno == EWOULDBLOCK) ? 408 : 400;
            restoreTimeout();
            return false;
        }
        if (n == 0) {
            break;
        }
        if (full_request.size() + static_cast<size_t>(n) > kMaxHttpRequestBytes) {
            http_error_status = 413;
            restoreTimeout();
            return false;
        }
        full_request.append(chunk, static_cast<size_t>(n));

        if (header_end == std::string::npos) {
            header_end = full_request.find("\r\n\r\n");
            if (header_end != std::string::npos) {
                has_cl = parseContentLength(full_request.substr(0, header_end), content_length);
                if (has_cl && header_end + 4 + content_length > kMaxHttpRequestBytes) {
                    http_error_status = 413;
                    restoreTimeout();
                    return false;
                }
                if (!has_cl || content_length == 0) {
                    break;
                }
            }
        }
    }

    restoreTimeout();
    if (header_end == std::string::npos) {
        if (full_request.empty()) {
            http_error_status = 0;
            return false;
        }
        http_error_status = 400;
        return false;
    }
    if (has_cl && full_request.size() < header_end + 4 + content_length) {
        http_error_status = 400;
        return false;
    }
    if (has_cl) {
        body_out = full_request.substr(header_end + 4, content_length);
    } else {
        body_out = full_request.substr(header_end + 4);
    }
    return true;
}

void WebServer::handleWebClient(int client_fd) {
    std::string full_request;
    std::string req_body;
    int http_err = 0;
    if (!readHttpRequest(client_fd, full_request, req_body, http_err)) {
        if (http_err == 413) {
            sendAll(client_fd, httpResponse("413 Payload Too Large", "text/plain; charset=utf-8",
                                            "Request body too large"));
        } else if (http_err == 408) {
            sendAll(client_fd, httpResponse("408 Request Timeout", "text/plain; charset=utf-8",
                                            "Request timeout"));
        } else if (http_err == 400) {
            sendAll(client_fd, httpResponse("400 Bad Request", "text/plain; charset=utf-8",
                                            "Bad HTTP request"));
        }
        return;
    }

    std::istringstream request_stream(full_request);
    std::string method;
    std::string path;
    request_stream >> method >> path;
    const std::string raw_target = path;
    const size_t query_position = path.find('?');
    if (query_position != std::string::npos)
        path.resize(query_position);

    // Hỗ trợ CORS Preflight (OPTIONS) cho mọi Origin và Method
    if (method == "OPTIONS") {
        const std::string cors_response =
            "HTTP/1.1 204 No Content\r\n"
            "Access-Control-Allow-Origin: *\r\n"
            "Access-Control-Allow-Methods: GET, POST, OPTIONS, PUT, DELETE\r\n"
            "Access-Control-Allow-Headers: Content-Type, Authorization, X-Requested-With, X-Wake-Token\r\n"
            "Access-Control-Max-Age: 86400\r\n"
            "Content-Length: 0\r\n"
            "Connection: close\r\n\r\n";
        sendAll(client_fd, cors_response);
        return;
    }

    if (method == "POST" && path == "/api/calibrate") {
        resetMotionCalibration();
        sendAll(
            client_fd,
            httpResponse(
                "200 OK", "application/json; charset=utf-8",
                "{\"status\":\"calibrating\",\"stable_frames_required\":50}"));
        return;
    }

    if (path == "/api/prober") {
        handleProberApi(client_fd, method, raw_target, req_body);
        return;
    }

    if (path == "/api/devices") {
        std::ostringstream ss;
        ss << "[";
        if (prober_) {
            ProberStatus pstat = prober_->getStatus(false);
            bool first = true;
            for (const auto &c : pstat.clients) {
                if (c.mac.empty()) continue;
                if (!first) ss << ",";
                first = false;
                ss << "{\"mac\":\"" << c.mac << "\""
                   << ",\"ip\":\"" << c.ip << "\""
                   << ",\"hostname\":\"" << escapeJsonString(c.hostname) << "\""
                   << ",\"band\":\"" << escapeJsonString(c.band) << "\""
                   << ",\"iface\":\"" << escapeJsonString(c.iface) << "\""
                   << ",\"signal_dbm\":\"" << escapeJsonString(c.signal_dbm) << "\"}";
            }
        }
        ss << "]";
        sendAll(client_fd, httpResponse("200 OK", "application/json; charset=utf-8", ss.str()));
        return;
    }

    if (path == "/api/cfr/raw") {
        if (method != "GET") {
            sendAll(client_fd, httpResponse("405 Method Not Allowed",
                                            "text/plain; charset=utf-8",
                                            "Method not allowed"));
            return;
        }
        handleCfrRawStream(client_fd, raw_target);
        return;
    }

    if (path == "/api/cfr/stimulus") {
        std::string body = "{\"enabled\":false,\"sent\":0,\"replies\":0,\"timeouts\":0,\"missed\":0}";
        if (prober_) {
            body = prober_->getStatus(false).toStimulusJson();
        }
        sendAll(client_fd, httpResponse("200 OK", "application/json; charset=utf-8", body));
        return;
    }

    if (path == "/api/cfr/lease") {
        if (cfr_controller_) {
            cfr_controller_->renewLease();
        }
        const bool is_running = cfr_controller_ && cfr_controller_->isRunning();
        sendAll(client_fd, httpResponse("200 OK", "application/json; charset=utf-8",
                                        std::string("{\"status\":\"ok\",\"running\":") +
                                        (is_running ? "true}" : "false}")));
        return;
    }

    if (path.rfind("/api/cfr/download", 0) == 0) {
        handleCfrDownload(client_fd, raw_target);
        return;
    }

    if (path == "/api/cfr") {
        handleCfrApi(client_fd, method, req_body);
        return;
    }

    if (path == "/api/pet_human/roles") {
        std::string mode = "auto";
        extractJsonString(req_body, "mode", mode);
        std::vector<std::shared_ptr<DeviceContext>> list;
        {
            std::lock_guard<std::mutex> lock(devices_mutex_);
            for (const auto &k : device_order_) {
                auto it = devices_.find(k);
                if (it != devices_.end() && it->second) list.push_back(it->second);
            }
        }
        for (size_t i = 0; i < list.size(); ++i) {
            std::lock_guard<std::mutex> slock(list[i]->state_mutex);
            if (mode == "tx1_high_tx2_low" && list.size() >= 2) {
                list[i]->tx_role = (i == 0) ? "high" : "low";
            } else if (mode == "tx1_low_tx2_high" && list.size() >= 2) {
                list[i]->tx_role = (i == 0) ? "low" : "high";
            } else {
                list[i]->tx_role = "auto";
            }
        }
        sendAll(client_fd, httpResponse("200 OK", "application/json; charset=utf-8",
                                        "{\"status\":\"ok\",\"mode\":\"" + escapeJsonString(mode) + "\"}"));
        return;
    }

    if (path.rfind("/api/distance", 0) == 0) {
        handleDistanceApi(client_fd, method, raw_target, path, req_body);
        return;
    }

    if (path.rfind("/api/v6", 0) == 0 || path.rfind("/api/gesture", 0) == 0) {
        handleV6Api(client_fd, method, path, req_body);
        return;
    }

    if (method != "GET") {
        sendAll(client_fd, httpResponse("405 Method Not Allowed",
                                        "text/plain; charset=utf-8",
                                        "Method not allowed"));
        return;
    }

    if (path == "/events") {
        handleEventStream(client_fd, raw_target);
        return;
    }
    if (path == "/api/doppler") {
        std::string body;
        const std::string all_flag = getQueryParam(raw_target, "all");
        const std::string req_mac = getQueryParam(raw_target, "mac");
        const std::string compact_flag = getQueryParam(raw_target, "compact");
        const std::string req_sig = getQueryParam(raw_target, "sig");
        const bool compact = (compact_flag == "1" || compact_flag == "true");
        if (all_flag == "1" || all_flag == "true") {
            body = buildAllDopplerJson(compact, req_sig);
        } else {
            auto ctx = findDeviceContext(req_mac);
            if (ctx) {
                std::lock_guard<std::mutex> lock(ctx->state_mutex);
                const std::string cur_sig = std::to_string(ctx->motion_detector.getDopplerVersion());
                if (!req_sig.empty() && req_sig == cur_sig) {
                    body = "{\"unchanged\":true,\"sig\":\"" + cur_sig + "\"}";
                } else {
                    body = ctx->motion_detector.getDopplerSnapshotJson(compact);
                    if (!body.empty() && body.back() == '}') {
                        body.pop_back();
                        body += ",\"sig\":\"" + cur_sig + "\"}";
                    }
                }
            } else {
                MotionDetector empty_md;
                body = empty_md.getDopplerSnapshotJson(compact);
            }
        }
        sendAll(
            client_fd,
            httpResponse("200 OK", "application/json; charset=utf-8", body));
        return;
    }
    if (path == "/api/shared100hz") {
        const std::string req_mac = getQueryParam(raw_target, "mac");
        const std::string since_str = getQueryParam(raw_target, "since");
        const std::string span_str = getQueryParam(raw_target, "span");
        double since_s = -1.0;
        double span_s = 5.5;
        if (!since_str.empty()) {
            try {
                since_s = std::stod(since_str);
            } catch (...) {
            }
        }
        if (!span_str.empty()) {
            try {
                span_s = std::clamp(std::stod(span_str), 0.5, 6.0);
            } catch (...) {
            }
        }
        const std::string body = buildShared100HzJson(req_mac, since_s, span_s);
        sendAll(client_fd, httpResponse("200 OK", "application/json; charset=utf-8", body));
        return;
    }
    if (path == "/latest_csi.json") {
        std::string body;
        const std::string all_flag = getQueryParam(raw_target, "all");
        const std::string req_mac = getQueryParam(raw_target, "mac");
        if (all_flag == "1" || all_flag == "true") {
            body = buildMultiSummaryJson();
        } else {
            auto ctx = findDeviceContext(req_mac);
            bool found = false;
            if (ctx) {
                std::lock_guard<std::mutex> lock(ctx->state_mutex);
                if (ctx->has_frame) {
                    body = ctx->latest_frame.toJson(false, true);
                    found = true;
                }
            }
            if (!found) {
                body =
                    "{\"has_data\":false,\"subcarriers_count\":0,\"subband_mask\":0,\"is_partial_bw\":false,\"motion_"
                    "score\":0,\"doppler_score\":0,\"doppler_energy_db\":0,\"doppler_hz\":0,\"doppler_velocity_mps\":0,\"doppler_accel_mps2\":0,\"doppler_rms_db\":0,\"doppler_quiet_floor_db\":-38,\"doppler_ready\":false,"
                    "\"motion_ready\":false,\"motion_window_samples\":0,"
                    "\"motion_calibrated\":false,\"motion_calibration_"
                    "frames\":0,"
                    "\"motion_calibration_stable\":false,"
                    "\"motion_threshold_high\":0,\"motion_threshold_low\":0,"
                    "\"presence_detected\":false,\"presence_status\":\"empty_room\","
                    "\"target_class\":\"none\",\"human_confidence\":0,\"pet_confidence\":0,"
                    "\"csi_ratio_scatter\":0,\"affected_tone_ratio\":0,\"rssi_drop_db\":0,\"los_drop\":0,\"doppler_spectral_spread\":0,"
                    "\"macro_activity\":\"none\",\"wave_detected\":false,\"wave_confidence\":0,"
                    "\"wave_status\":\"idle\",\"wave_samples_in_window\":0,"
                    "\"wave_raw_prob\":0,\"wave_reason\":\"idle\",\"chains\":[]}";
            }
        }
        sendAll(
            client_fd,
            httpResponse("200 OK", "application/json; charset=utf-8", body));
        return;
    }
    if (path == "/health.json") {
        bool has_data = false;
        std::vector<std::shared_ptr<DeviceContext>> list;
        {
            std::lock_guard<std::mutex> lock(devices_mutex_);
            for (const auto &k : device_order_) {
                auto it = devices_.find(k);
                if (it != devices_.end() && it->second) list.push_back(it->second);
            }
        }
        for (const auto &ctx : list) {
            std::lock_guard<std::mutex> lock(ctx->state_mutex);
            if (ctx->has_frame) { has_data = true; break; }
        }
        const std::string body =
            std::string("{\"status\":\"ok\",\"has_data\":") +
            (has_data ? "true}" : "false}");
        sendAll(
            client_fd,
            httpResponse("200 OK", "application/json; charset=utf-8", body));
        return;
    }

    std::string filepath;
    std::string content_type;

    if (path.find("..") != std::string::npos) {
        sendAll(client_fd,
                httpResponse("403 Forbidden", "text/plain; charset=utf-8",
                             "Forbidden"));
        return;
    }

    if (path == "/" || path == "/index.html") {
        filepath = web_root_ + "/index.html";
        content_type = "text/html; charset=utf-8";
    } else if (path == "/gioithieu" || path == "/gioithieu.html") {
        filepath = web_root_ + "/gioithieu.html";
        content_type = "text/html; charset=utf-8";
    } else if (path == "/style.css") {
        filepath = web_root_ + "/style.css";
        content_type = "text/css; charset=utf-8";
    } else if (path == "/script.js" || endsWith(path, ".js")) {
        filepath = web_root_ + path;
        content_type = "application/javascript; charset=utf-8";
    } else if (path == "/Logo-VNPT-Technology.png" || endsWith(path, ".png")) {
        filepath = web_root_ + path;
        content_type = "image/png";
    } else if (endsWith(path, ".svg")) {
        filepath = web_root_ + path;
        content_type = "image/svg+xml";
    } else if (endsWith(path, ".ico")) {
        filepath = web_root_ + path;
        content_type = "image/x-icon";
    } else if (endsWith(path, ".jpg") || endsWith(path, ".jpeg")) {
        filepath = web_root_ + path;
        content_type = "image/jpeg";
    } else if (endsWith(path, ".webp")) {
        filepath = web_root_ + path;
        content_type = "image/webp";
    } else {
        sendAll(client_fd,
                httpResponse("404 Not Found", "text/plain; charset=utf-8",
                             "Not found"));
        return;
    }

    const std::string body = readFile(filepath);
    if (body.empty()) {
        sendAll(client_fd,
                httpResponse("404 Not Found", "text/plain; charset=utf-8",
                             "Web asset not found"));
        return;
    }
    const std::string cache_control =
        (path == "/" || path == "/index.html" || path == "/gioithieu" || path == "/gioithieu.html")
            ? "no-cache"
            : "public, max-age=60";
    sendAll(client_fd, httpResponse("200 OK", content_type, body, cache_control));
}

void WebServer::handleProberApi(int client_fd, const std::string &method,
                                const std::string &path,
                                const std::string &body) {
    if (!prober_) {
        sendAll(client_fd,
                httpResponse("503 Service Unavailable",
                             "application/json; charset=utf-8",
                             "{\"error\":\"Prober not initialized\"}"));
        return;
    }

    if (method == "POST") {
        ProberStatus current = prober_->getStatus(false);
        bool new_enabled = current.enabled;
        std::string new_target = current.target_ip;
        std::vector<std::string> new_targets;
        int new_interval = current.interval_ms;
        std::string new_protocol = current.protocol;
        std::string new_mode = current.mode;

        extractJsonBool(body, "enabled", new_enabled);
        extractJsonString(body, "mode", new_mode);
        extractJsonStringArray(body, "target_ips", new_targets);
        if (new_targets.empty() && extractJsonString(body, "target_ip", new_target) &&
            !new_target.empty() && new_target != "auto") {
            new_targets.push_back(new_target);
        }
        extractJsonInt(body, "interval_ms", new_interval);
        extractJsonString(body, "protocol", new_protocol);

        prober_->setConfig(new_enabled, new_mode, new_targets, new_interval, "", new_protocol);
        if (cfr_controller_ && !cfr_controller_->isRunning() && new_mode == "single") {
            bool need_reset = false;
            {
                std::lock_guard<std::mutex> lock(devices_mutex_);
                need_reset = (capture_mode_ == "multi" || device_order_.size() > 1);
            }
            if (need_reset) {
                stopAndResetDeviceContexts();
            }
        }
    }

    bool force_scan = (path.find("scan=1") != std::string::npos ||
                       path.find("refresh=1") != std::string::npos);
    ProberStatus status = prober_->getStatus(force_scan);
    std::ostringstream json;
    json << "{\"status\":\"ok\""
         << ",\"enabled\":" << (status.enabled ? "true" : "false")
         << ",\"mode\":\"" << status.mode << "\""
         << ",\"protocol\":\"" << status.protocol << "\""
         << ",\"target_ip\":\"" << status.target_ip << "\""
         << ",\"target_ips\":[";
    for (size_t i = 0; i < status.target_ips.size(); ++i) {
        if (i > 0)
            json << ",";
        json << "\"" << status.target_ips[i] << "\"";
    }
    json << "]"
         << ",\"interval_ms\":" << status.interval_ms
         << ",\"packets_sent\":" << status.packets_sent
         << ",\"replies\":" << status.replies
         << ",\"timeouts\":" << status.timeouts
         << ",\"missed\":" << status.missed
         << ",\"actual_hz\":" << status.actual_hz
         << ",\"avg_rtt_ms\":" << status.avg_rtt_ms
         << ",\"interface\":\"" << status.interface_name << "\""
         << ",\"cards\":[";

    for (size_t i = 0; i < status.cards.size(); ++i) {
        if (i > 0) json << ",";
        json << "{\"iface\":\"" << status.cards[i].iface << "\""
             << ",\"ssid\":\"" << status.cards[i].ssid << "\""
             << ",\"band\":\"" << status.cards[i].band << "\""
             << ",\"station_count\":" << status.cards[i].station_count
             << ",\"max_bandwidth\":" << status.cards[i].max_bandwidth
             << ",\"width_str\":\"" << status.cards[i].width_str << "\""
             << ",\"supported_bandwidths\":[";
        for (size_t b = 0; b < status.cards[i].supported_bandwidths.size(); ++b) {
            if (b > 0) json << ",";
            json << status.cards[i].supported_bandwidths[b];
        }
        json << "]}";
    }
    json << "],\"clients\":[";

    for (size_t i = 0; i < status.clients.size(); ++i) {
        if (i > 0)
            json << ",";
        json << "{\"ip\":\"" << status.clients[i].ip << "\""
             << ",\"mac\":\"" << status.clients[i].mac << "\""
             << ",\"hostname\":\"" << status.clients[i].hostname << "\""
             << ",\"iface\":\"" << status.clients[i].iface << "\""
             << ",\"ssid\":\"" << status.clients[i].ssid << "\""
             << ",\"band\":\"" << status.clients[i].band << "\""
             << ",\"signal_dbm\":\"" << status.clients[i].signal_dbm << "\""
             << ",\"snr\":\"" << status.clients[i].snr << "\""
             << ",\"bitrate\":\"" << status.clients[i].bitrate << "\""
             << ",\"inactive_ms\":\"" << status.clients[i].inactive_ms << "\""
             << ",\"is_wireless\":" << (status.clients[i].is_wireless ? "true" : "false")
             << ",\"max_bandwidth\":" << status.clients[i].max_bandwidth
             << ",\"width_str\":\"" << status.clients[i].width_str << "\""
             << ",\"supported_bandwidths\":[";
        for (size_t b = 0; b < status.clients[i].supported_bandwidths.size(); ++b) {
            if (b > 0) json << ",";
            json << status.clients[i].supported_bandwidths[b];
        }
        json << "]}";
    }
    json << "]}";

    sendAll(client_fd, httpResponse("200 OK",
                                    "application/json; charset=utf-8",
                                    json.str()));
}

void WebServer::handleCfrApi(int client_fd, const std::string &method,
                             const std::string &body) {
    if (!cfr_controller_) {
        sendAll(client_fd,
                httpResponse("503 Service Unavailable",
                             "application/json; charset=utf-8",
                             "{\"error\":\"CFR controller not initialized\"}"));
        return;
    }

    if (method == "POST") {
        std::string action = "start";
        size_t pos = body.find("\"action\"");
        if (pos != std::string::npos) {
            size_t first_q = body.find('\"', pos + 8);
            if (first_q != std::string::npos) {
                size_t second_q = body.find('\"', first_q + 1);
                if (second_q != std::string::npos) {
                    action = body.substr(first_q + 1, second_q - first_q - 1);
                }
            }
        }

        if (action == "stop") {
            const std::string stim_json = prober_ ? prober_->getStatus(false).toStimulusJson() : "";
            const CSIParser::Stats pstats = getParserStats();
            cfr_controller_->stopCapture();
            if (prober_) {
                prober_->setEnabled(false);
            }
            cfr_controller_->finalizeSessionMetadata(stim_json, pstats);
            stopAndResetDeviceContexts();
            CFRCaptureStatus st = cfr_controller_->getStatus();
            ProberStatus pstat = prober_ ? prober_->getStatus(false) : ProberStatus{};
            std::ostringstream ss;
            ss << "{\"status\":\"ok\",";
            appendCfrStatusJson(ss, st, pstat, pstats, false);
            ss << "}";
            sendAll(client_fd, httpResponse("200 OK", "application/json; charset=utf-8", ss.str()));
            return;
        }

        if (action == "update_period") {
            int new_period = 10;
            int new_probe_ms = -1;
            extractJsonInt(body, "period", new_period);
            extractJsonInt(body, "probe_interval_ms", new_probe_ms);
            if (new_period >= 0 && new_period <= 2000) {
                cfr_controller_->updatePeriod(new_period);
            }
            if (prober_ && (new_probe_ms >= 1 || new_period >= 10)) {
                const int eff_probe = (new_probe_ms >= 1) ? new_probe_ms : new_period;
                CFRCaptureStatus cstat = cfr_controller_->getStatus();
                std::vector<std::pair<std::string, std::string>> ip_macs;
                for (const auto &t : cstat.targets) {
                    if (!t.ip.empty() && t.ip != "N/A") {
                        ip_macs.emplace_back(t.ip, t.mac);
                    }
                }
                if (ip_macs.empty() && !cstat.target_ip.empty()) {
                    ip_macs.emplace_back(cstat.target_ip, cstat.target_mac);
                }
                prober_->setMultiConfig(true, ip_macs, eff_probe, cstat.probe_protocol);
            }
            sendAll(client_fd,
                    httpResponse("200 OK", "application/json; charset=utf-8",
                                 "{\"status\":\"ok\",\"period\":" + std::to_string(new_period) + "}"));
            return;
        }

        // Action: "start"
        stopAndResetDeviceContexts();
        {
            std::lock_guard<std::mutex> lock(devices_mutex_);
            parser_stats_ = CSIParser::Stats{};
        }

        std::string capture_mode = "single";
        extractJsonString(body, "capture_mode", capture_mode);
        std::vector<CaptureTargetConfig> req_targets;
        extractCfrTargetsFromJson(body, req_targets);

        std::string mac;
        std::string iface;
        std::string ip;
        std::string profile = "demo";
        extractJsonString(body, "mac", mac);
        extractJsonString(body, "iface", iface);
        extractJsonString(body, "ip", ip);
        extractJsonString(body, "profile", profile);
        const bool is_dataset = (profile == "dataset");

        if (req_targets.size() > 1) {
            capture_mode = "multi";
        }
        const bool is_multi_mode = (capture_mode == "multi");

        int period = is_dataset ? 0 : (is_multi_mode ? 20 : 0);
        int bandwidth = is_dataset ? 2 : 0;
        int method_id = 0;
        int probe_interval_ms = is_dataset ? 3 : (is_multi_mode ? 20 : 3);
        std::string probe_protocol = is_dataset ? "icmp" : "icmp";
        bool auto_probe = true;
        bool record_raw = is_dataset;
        bool strict_80mhz = is_dataset;
        bool filter_mac = is_dataset || is_multi_mode;
        int lease_sec = 0;

        bool has_bandwidth_param = extractJsonInt(body, "bandwidth", bandwidth);
        bool has_period_param = extractJsonInt(body, "period", period);
        extractJsonInt(body, "probe_interval_ms", probe_interval_ms);
        bool has_protocol_param = extractJsonString(body, "probe_protocol", probe_protocol);
        if (!extractJsonInt(body, "method", method_id)) {
            extractJsonInt(body, "method_id", method_id);
        }
        extractJsonBool(body, "auto_probe", auto_probe);
        extractJsonBool(body, "record_raw", record_raw);
        extractJsonBool(body, "strict_80mhz", strict_80mhz);
        bool has_filter_mac_param = extractJsonBool(body, "filter_mac", filter_mac);
        extractJsonInt(body, "lease_sec", lease_sec);

        if (probe_interval_ms < 10) {
            if (!has_period_param) period = 0;
            if (!has_protocol_param) probe_protocol = "icmp";
            if (!has_filter_mac_param) filter_mac = true;
        } else if (!is_dataset && !has_protocol_param) {
            probe_protocol = "mixed";
        }

        if (is_multi_mode) {
            if (req_targets.empty() && !mac.empty() && mac != "auto") {
                req_targets.push_back({mac, ip, bandwidth});
            }
            if (req_targets.empty()) {
                sendAll(client_fd,
                        httpResponse("400 Bad Request", "application/json; charset=utf-8",
                                     "{\"error\":\"Chế độ đa thiết bị cần chọn 1–2 thiết bị cùng băng tần (2.4 GHz hoặc 5 GHz).\"}"));
                return;
            }
            if (req_targets.size() > CFRController::kMaxMultiTargets) {
                sendAll(client_fd,
                        httpResponse("400 Bad Request", "application/json; charset=utf-8",
                                     "{\"error\":\"Chế độ đa thiết bị hiện hỗ trợ tối đa " +
                                     std::to_string(CFRController::kMaxMultiTargets) + " thiết bị cùng băng tần.\"}"));
                return;
            }
        }

        // Chuẩn bị metadata cho từng target từ prober (quét mới nhất để phát hiện trạm đã ngắt kết nối)
        std::vector<ClientInfo> scanned_clients;
        bool has_ap_cards = false;
        if (prober_) {
            ProberStatus pstat = prober_->getStatus(true);
            has_ap_cards = !pstat.cards.empty();
            scanned_clients = pstat.clients;
            if (scanned_clients.empty() && !has_ap_cards) {
                scanned_clients = prober_->scanClients();
            }

            if (!is_multi_mode && req_targets.empty()) {
                if (mac.empty() || mac == "auto") {
                    const ClientInfo *chosen_client = nullptr;
                    if (!ip.empty() && ip != "auto" && ip != "N/A") {
                        for (const auto &c : scanned_clients) {
                            if (c.ip == ip || equalsIgnoreCase(c.mac, ip)) {
                                chosen_client = &c;
                                break;
                            }
                        }
                    } else if (!pstat.target_ips.empty() && !pstat.target_ips[0].empty() &&
                               pstat.target_ips[0] != "auto" && pstat.target_ips[0] != "N/A") {
                        for (const auto &c : scanned_clients) {
                            if (c.ip == pstat.target_ips[0] || equalsIgnoreCase(c.mac, pstat.target_ips[0])) {
                                chosen_client = &c;
                                break;
                            }
                        }
                    }
                    if (!chosen_client) {
                        sendAll(client_fd,
                                httpResponse("400 Bad Request", "application/json; charset=utf-8",
                                             "{\"error\":\"Chưa chọn thiết bị Wi-Fi để thu thập CSI. Vui lòng chọn thiết bị trên giao diện.\"}"));
                        return;
                    }
                    mac = chosen_client->mac;
                    iface = chosen_client->iface;
                    ip = (chosen_client->ip != "N/A" && !chosen_client->ip.empty()) ? chosen_client->ip : "";
                    if (!has_bandwidth_param && chosen_client->max_bandwidth > 0) {
                        bandwidth = chosen_client->max_bandwidth;
                    }
                }
            }
        }

        if (!is_multi_mode && req_targets.empty()) {
            if (mac.empty()) {
                sendAll(client_fd,
                        httpResponse("400 Bad Request", "application/json; charset=utf-8",
                                     "{\"error\":\"Chưa chọn thiết bị Wi-Fi để thu thập CSI. Vui lòng chọn thiết bị trên giao diện.\"}"));
                return;
            }
            req_targets.push_back({mac, ip, bandwidth});
        }

        // Bổ sung IP/hostname/bandwidth còn thiếu cho từng target & xác nhận cùng băng tần khi chạy multi
        std::vector<std::string> hostnames(req_targets.size());
        std::string expected_multi_iface;
        std::string expected_multi_band;
        for (size_t i = 0; i < req_targets.size(); ++i) {
            auto &t = req_targets[i];
            if (t.bandwidth < 0) t.bandwidth = bandwidth;
            bool matched_online = false;
            for (const auto &c : scanned_clients) {
                if (equalsIgnoreCase(c.mac, t.mac)) {
                    matched_online = true;
                    if ((t.ip.empty() || t.ip == "N/A") && !c.ip.empty() && c.ip != "N/A") {
                        t.ip = c.ip;
                    }
                    hostnames[i] = c.hostname;
                    if (is_multi_mode) {
                        if (expected_multi_iface.empty() && !c.iface.empty()) {
                            expected_multi_iface = c.iface;
                            expected_multi_band = c.band;
                        } else if (!expected_multi_iface.empty() && !c.iface.empty() &&
                                   c.iface != expected_multi_iface) {
                            sendAll(client_fd,
                                    httpResponse("400 Bad Request", "application/json; charset=utf-8",
                                                 "{\"error\":\"Thiết bị " + t.mac + " đang ở " +
                                                 (c.band.empty() ? c.iface : c.band) +
                                                 ", khác băng tần với thiết bị đầu (" +
                                                 (expected_multi_band.empty() ? expected_multi_iface : expected_multi_band) +
                                                 "). Chế độ đa thiết bị yêu cầu các TX cùng băng tần.\"}"));
                            return;
                        }
                        if (!c.iface.empty()) {
                            iface = expected_multi_iface;
                        }
                    } else if (iface.empty() && !c.iface.empty()) {
                        iface = c.iface;
                    }
                    if (!has_bandwidth_param && c.max_bandwidth > 0) {
                        t.bandwidth = c.max_bandwidth;
                    }
                    break;
                }
            }
            if (has_ap_cards && !matched_online) {
                sendAll(client_fd,
                        httpResponse("400 Bad Request", "application/json; charset=utf-8",
                                     "{\"error\":\"Thiết bị " + t.mac + " đã ngắt kết nối Wi-Fi. Vui lòng chọn lại thiết bị đang kết nối.\"}"));
                return;
            }
            if ((t.ip.empty() || t.ip == "N/A") && prober_) {
                t.ip = prober_->findIpForMac(t.mac);
            }
        }
        mac = req_targets.front().mac;
        ip = req_targets.front().ip;
        bandwidth = req_targets.front().bandwidth;

        // Nếu chỉ cập nhật period trên cùng cấu hình single đang chạy
        CFRCaptureStatus cur_cfr = cfr_controller_->getStatus();
        if (!is_multi_mode && req_targets.size() == 1 &&
            cur_cfr.running && cur_cfr.capture_mode == "single" &&
            equalsIgnoreCase(cur_cfr.target_mac, mac) &&
            (bandwidth == 0 || bandwidth == cur_cfr.bandwidth) &&
            profile == cur_cfr.profile &&
            record_raw == cur_cfr.record_raw) {
            if (period >= 0 && period != cur_cfr.period) {
                cfr_controller_->updatePeriod(period);
                cur_cfr.period = period;
            }
            if (auto_probe && prober_ && !ip.empty()) {
                prober_->setMultiConfig(true, {{ip, mac}}, probe_interval_ms, probe_protocol);
                prober_->triggerBurst(ip, mac, 15);
            }
            ProberStatus pstat = prober_ ? prober_->getStatus(false) : ProberStatus{};
            CSIParser::Stats pstats = getParserStats();
            std::ostringstream ss;
            ss << "{\"status\":\"ok\",";
            appendCfrStatusJson(ss, cur_cfr, pstat, pstats, false);
            ss << "}";
            sendAll(client_fd, httpResponse("200 OK", "application/json; charset=utf-8", ss.str()));
            return;
        }

        // Pre-tạo các DeviceContext theo đúng thứ tự TX1, TX2... và gán chế độ
        {
            std::lock_guard<std::mutex> lock(devices_mutex_);
            capture_mode_ = is_multi_mode ? "multi" : "single";
        }
        for (size_t i = 0; i < req_targets.size(); ++i) {
            getOrCreateDeviceContext(req_targets[i].mac, req_targets[i].ip, iface, hostnames[i]);
        }

        // 1. Pre-warm: Đánh thức tất cả thiết bị mục tiêu bằng prober
        if (auto_probe && prober_) {
            std::vector<std::pair<std::string, std::string>> ip_macs;
            for (const auto &t : req_targets) {
                if (!t.ip.empty() && t.ip != "N/A") {
                    ip_macs.emplace_back(t.ip, t.mac);
                }
            }
            if (!ip_macs.empty()) {
                prober_->resetStats();
                prober_->setMultiConfig(true, ip_macs, probe_interval_ms, probe_protocol);
                for (const auto &kv : ip_macs) {
                    prober_->triggerBurst(kv.first, kv.second, 8);
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(150));
            }
        }

        // 2. Kích hoạt thu CFR trực tiếp từ cfr_capture0
        CaptureConfig cap_cfg;
        cap_cfg.capture_mode = is_multi_mode ? "multi" : "single";
        cap_cfg.mac = mac;
        cap_cfg.iface = iface;
        cap_cfg.ip = ip;
        cap_cfg.targets = req_targets;
        cap_cfg.period = period;
        cap_cfg.bandwidth = bandwidth;
        cap_cfg.method = method_id;
        cap_cfg.profile = profile;
        cap_cfg.probe_interval_ms = probe_interval_ms;
        cap_cfg.probe_protocol = probe_protocol;
        cap_cfg.record_raw = record_raw;
        cap_cfg.strict_80mhz = strict_80mhz;
        cap_cfg.filter_mac = filter_mac;
        cap_cfg.lease_sec = lease_sec;

        bool started = cfr_controller_->startCapture(cap_cfg);
        CFRCaptureStatus status = cfr_controller_->getStatus();

        if (started) {
            ProberStatus pstat = prober_ ? prober_->getStatus(false) : ProberStatus{};
            CSIParser::Stats pstats = getParserStats();
            std::ostringstream ss;
            ss << "{\"status\":\"ok\",";
            appendCfrStatusJson(ss, status, pstat, pstats, false);
            ss << "}";
            sendAll(client_fd, httpResponse("200 OK", "application/json; charset=utf-8", ss.str()));
        } else {
            stopAndResetDeviceContexts();
            if (auto_probe && prober_) {
                prober_->setEnabled(false);
            }
            std::ostringstream ss;
            ss << "{\"status\":\"error\",\"running\":false"
               << ",\"error\":\"" << escapeJsonString(status.last_error) << "\""
               << "}";
            sendAll(client_fd, httpResponse("500 Internal Server Error", "application/json; charset=utf-8", ss.str()));
        }
        return;
    }

    // GET: Trả về trạng thái hiện tại
    CFRCaptureStatus status = cfr_controller_->getStatus();
    if (!status.running) {
        std::vector<std::shared_ptr<DeviceContext>> list;
        {
            std::lock_guard<std::mutex> lock(devices_mutex_);
            for (const auto &k : device_order_) {
                auto it = devices_.find(k);
                if (it != devices_.end() && it->second) list.push_back(it->second);
            }
        }
        bool any_live_frame = false;
        for (const auto &ctx : list) {
            std::lock_guard<std::mutex> lock(ctx->state_mutex);
            if (ctx->has_frame) { any_live_frame = true; break; }
        }
        if (any_live_frame && prober_ && prober_->isEnabled()) {
            stopAndResetDeviceContexts();
        }
    }
    ProberStatus pstat = prober_ ? prober_->getStatus(false) : ProberStatus{};
    CSIParser::Stats pstats = getParserStats();
    std::ostringstream ss;
    ss << "{";
    appendCfrStatusJson(ss, status, pstat, pstats, true);
    ss << "}";
    sendAll(client_fd, httpResponse("200 OK", "application/json; charset=utf-8", ss.str()));
}

void WebServer::handleCfrDownload(int client_fd, const std::string &raw_target) {
    if (!cfr_controller_) {
        sendAll(client_fd,
                httpResponse("503 Service Unavailable",
                             "application/json; charset=utf-8",
                             "{\"error\":\"CFR controller not initialized\"}"));
        return;
    }

    std::string kind = getQueryParam(raw_target, "file");
    if (kind.empty()) kind = "raw";
    if (kind != "raw" && kind != "stimulus" && kind != "session") kind = "raw";

    size_t file_size = 0;
    std::string filepath = cfr_controller_->getLatestCaptureFilePath(&file_size, kind);
    if (filepath.empty()) {
        sendAll(client_fd,
                httpResponse("404 Not Found", "application/json; charset=utf-8",
                             "{\"error\":\"No capture file available for download\"}"));
        return;
    }

    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::exists(filepath, ec) || !fs::is_regular_file(filepath, ec)) {
        sendAll(client_fd,
                httpResponse("404 Not Found", "application/json; charset=utf-8",
                             "{\"error\":\"Capture file does not exist on disk\"}"));
        return;
    }

    file_size = static_cast<size_t>(fs::file_size(filepath, ec));
    std::string filename = fs::path(filepath).filename().string();
    const std::string ctype = (kind == "raw")
        ? "application/octet-stream"
        : "application/json; charset=utf-8";

    std::ostringstream header;
    header << "HTTP/1.1 200 OK\r\n"
           << "Content-Type: " << ctype << "\r\n"
           << "Content-Disposition: attachment; filename=\"" << filename << "\"\r\n"
           << "Content-Length: " << file_size << "\r\n"
           << "Access-Control-Allow-Origin: *\r\n"
           << "Cache-Control: no-cache\r\n"
           << "Connection: close\r\n\r\n";

    if (!sendAll(client_fd, header.str())) {
        return;
    }

    std::ifstream file(filepath, std::ios::binary);
    if (!file) return;

    std::vector<char> buffer(65536);
    size_t remaining = file_size;
    while (remaining > 0 && file) {
        const size_t to_read = std::min(remaining, buffer.size());
        file.read(buffer.data(), static_cast<std::streamsize>(to_read));
        const std::streamsize bytes_read = file.gcount();
        if (bytes_read <= 0) break;
        if (!sendAllBytes(client_fd, buffer.data(), static_cast<size_t>(bytes_read))) {
            break;
        }
        remaining -= static_cast<size_t>(bytes_read);
    }
}

void WebServer::handleCfrRawStream(int client_fd, const std::string &raw_target) {
    if (!cfr_controller_) {
        sendAll(client_fd, httpResponse("503 Service Unavailable",
                                        "application/json; charset=utf-8",
                                        "{\"error\":\"CFR controller not initialized\"}"));
        return;
    }

    const bool autostart = (getQueryParam(raw_target, "autostart") == "1");
    bool started_by_me = false;
    int lease_sec = 0;
    const std::string lease_str = getQueryParam(raw_target, "lease");
    if (!lease_str.empty()) {
        try { lease_sec = std::max(0, std::stoi(lease_str)); } catch (...) {}
    } else if (autostart) {
        lease_sec = 12;
    }

    if (autostart && !cfr_controller_->isRunning()) {
        std::string mac = getQueryParam(raw_target, "mac");
        std::string ip = getQueryParam(raw_target, "ip");
        std::string iface = getQueryParam(raw_target, "iface");
        std::string profile = getQueryParam(raw_target, "profile");
        if (profile.empty()) profile = "dataset";
        int probe_ms = 3;
        int period_ms = 0;
        int bw = 2;
        try {
            std::string v = getQueryParam(raw_target, "probe_ms");
            if (!v.empty()) probe_ms = std::stoi(v);
            v = getQueryParam(raw_target, "period");
            if (!v.empty()) period_ms = std::stoi(v);
            v = getQueryParam(raw_target, "bw");
            if (!v.empty()) bw = std::stoi(v);
        } catch (...) {}

        if (mac.empty() && prober_) {
            ProberStatus pstat = prober_->getStatus(false);
            if (!pstat.clients.empty()) {
                for (const auto &c : pstat.clients) {
                    if (c.band == "5GHz" || c.max_bandwidth >= 2) {
                        mac = c.mac;
                        ip = c.ip;
                        iface = c.iface;
                        break;
                    }
                }
            }
        }
        if (mac.empty()) {
            sendAll(client_fd, httpResponse("400 Bad Request",
                                            "application/json; charset=utf-8",
                                            "{\"error\":\"Missing mac parameter for /api/cfr/raw?autostart=1\"}"));
            return;
        }
        if (ip.empty() && prober_) ip = prober_->findIpForMac(mac);

        if (prober_ && !ip.empty()) {
            prober_->resetStats();
            prober_->setConfig(true, ip, probe_ms, mac, (profile == "dataset") ? "icmp" : "mixed");
            prober_->triggerBurst(ip, mac, 10);
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
        }
        CaptureConfig cfg;
        cfg.mac = mac;
        cfg.ip = ip;
        cfg.iface = iface;
        cfg.bandwidth = bw;
        cfg.period = period_ms;
        cfg.profile = profile;
        cfg.probe_interval_ms = probe_ms;
        cfg.probe_protocol = (profile == "dataset") ? "icmp" : "mixed";
        cfg.record_raw = (getQueryParam(raw_target, "record") == "1");
        cfg.strict_80mhz = (profile == "dataset");
        cfg.filter_mac = (profile == "dataset");
        cfg.lease_sec = lease_sec;
        if (!cfr_controller_->startCapture(cfg)) {
            if (prober_) prober_->setEnabled(false);
            CFRCaptureStatus err_st = cfr_controller_->getStatus();
            sendAll(client_fd, httpResponse("500 Internal Server Error",
                                            "application/json; charset=utf-8",
                                            "{\"error\":\"" + escapeJsonString(err_st.last_error) + "\"}"));
            return;
        }
        started_by_me = true;
    }

    auto sub = std::make_shared<RawSubscriber>();
    {
        std::lock_guard<std::mutex> rlock(raw_subs_mutex_);
        raw_subscribers_.push_back(sub);
    }

    const std::string hdr =
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: application/octet-stream\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Cache-Control: no-store\r\n"
        "X-Edge-CSI-Raw: v1\r\n"
        "Connection: close\r\n\r\n";

    std::vector<char> out_chunk;
    out_chunk.reserve(32768);
    if (sendAll(client_fd, hdr)) {
        while (is_running_) {
            if (isSocketClosed(client_fd)) break;
            out_chunk.clear();
            {
                std::unique_lock<std::mutex> slock(sub->mutex);
                sub->cv.wait_for(slock, std::chrono::milliseconds(250), [&] {
                    return !is_running_ || sub->closed || !sub->queue.empty();
                });
                if (!is_running_ || sub->closed) break;
                const size_t take = std::min<size_t>(sub->queue.size(), 32768);
                if (take > 0) {
                    out_chunk.assign(sub->queue.begin(),
                                     sub->queue.begin() + static_cast<std::ptrdiff_t>(take));
                    sub->queue.erase(sub->queue.begin(),
                                     sub->queue.begin() + static_cast<std::ptrdiff_t>(take));
                }
            }
            if (!out_chunk.empty()) {
                if (!sendAllBytes(client_fd, out_chunk.data(), out_chunk.size())) {
                    break;
                }
                cfr_controller_->renewLease();
            } else if (lease_sec > 0 && cfr_controller_->isRunning()) {
                // Socket still healthy & open while waiting for data
                cfr_controller_->renewLease();
            }
        }
    }

    {
        std::lock_guard<std::mutex> slock(sub->mutex);
        sub->closed = true;
    }
    {
        std::lock_guard<std::mutex> rlock(raw_subs_mutex_);
        raw_subscribers_.erase(
            std::remove(raw_subscribers_.begin(), raw_subscribers_.end(), sub),
            raw_subscribers_.end());
    }

    if (started_by_me && cfr_controller_->isRunning()) {
        const std::string stim_json = prober_ ? prober_->getStatus(false).toStimulusJson() : "";
        const CSIParser::Stats pstats = getParserStats();
        cfr_controller_->stopCapture("PC raw stream disconnected — auto-stopped cleanly");
        if (prober_) prober_->setEnabled(false);
        cfr_controller_->finalizeSessionMetadata(stim_json, pstats);
    }
}

void WebServer::handleDistanceApi(int client_fd, const std::string &method,
                                  const std::string &raw_target,
                                  const std::string &path, const std::string &body) {
    std::string req_mac = getQueryParam(raw_target, "mac");
    if (req_mac.empty()) {
        extractJsonString(body, "mac", req_mac);
    }

    auto resolvePrimaryMac = [&]() -> std::string {
        if (!req_mac.empty() && req_mac != "auto" && req_mac != "DEFAULT") {
            return req_mac;
        }
        if (cfr_controller_ && !cfr_controller_->getTargetMac().empty()) {
            return cfr_controller_->getTargetMac();
        }
        auto ctx = findDeviceContext("");
        if (ctx) return ctx->mac_upper;
        if (prober_) {
            ProberStatus pstat = prober_->getStatus(false);
            if (!pstat.clients.empty()) return pstat.clients[0].mac;
        }
        return "DEFAULT";
    };

    if (method == "POST") {
        if (path == "/api/distance/calibrate") {
            float distance_m = 1.0f;
            size_t pos = body.find("\"distance_m\"");
            if (pos != std::string::npos) {
                size_t colon = body.find(':', pos);
                if (colon != std::string::npos) {
                    try {
                        distance_m = std::stof(body.substr(colon + 1));
                    } catch (...) {}
                }
            }

            float custom_n = 0.0f;
            size_t npos = body.find("\"n\"");
            if (npos != std::string::npos) {
                size_t colon = body.find(':', npos);
                if (colon != std::string::npos) {
                    try {
                        custom_n = std::stof(body.substr(colon + 1));
                    } catch (...) {}
                }
            }

            std::string mac = resolvePrimaryMac();
            auto ctx = findDeviceContext(mac);
            bool ok = false;
            std::string band_name;
            float applied_a1m = -40.0f;
            float applied_n = 1.75f;
            std::string applied_env = "los";

            if (ctx) {
                std::lock_guard<std::mutex> lock(ctx->state_mutex);
                ok = ctx->distance_estimator.calibrate(mac, distance_m, custom_n);
                band_name = ctx->distance_estimator.getBandName();
                applied_a1m = ctx->distance_estimator.getEffectiveA1m();
                applied_n = ctx->distance_estimator.getPathLossExponent();
                applied_env = ctx->distance_estimator.getEnvModeString();
            } else {
                ok = fallback_distance_estimator_.calibrate(mac, distance_m, custom_n);
                band_name = fallback_distance_estimator_.getBandName();
                applied_a1m = fallback_distance_estimator_.getEffectiveA1m();
                applied_n = fallback_distance_estimator_.getPathLossExponent();
                applied_env = fallback_distance_estimator_.getEnvModeString();
            }

            if (ok) {
                std::ostringstream resp;
                resp << "{\"status\":\"ok\",\"mac\":\"" << mac
                     << "\",\"distance_m\":" << distance_m
                     << ",\"band\":\"" << band_name << "\""
                     << ",\"applied_a_1m\":" << applied_a1m
                     << ",\"applied_n\":" << applied_n
                     << ",\"applied_env\":\"" << applied_env << "\""
                     << "}";
                sendAll(client_fd, httpResponse("200 OK", "application/json; charset=utf-8", resp.str()));
            } else {
                sendAll(client_fd, httpResponse("400 Bad Request", "application/json; charset=utf-8",
                                                "{\"error\":\"Failed to calibrate. Ensure target MAC and valid distance (>0.2m)\"}"));
            }
            return;
        } else if (path == "/api/distance/set_env") {
            std::string env = "los";
            extractJsonString(body, "env", env);
            float custom_n = 0.0f;
            size_t npos = body.find("\"n\"");
            if (npos != std::string::npos) {
                size_t colon = body.find(':', npos);
                if (colon != std::string::npos) {
                    try { custom_n = std::stof(body.substr(colon + 1)); } catch (...) {}
                }
            }

            std::string applied_env = env;
            float applied_n = 1.75f;
            if (!req_mac.empty() && req_mac != "auto") {
                auto ctx = findDeviceContext(req_mac);
                if (ctx) {
                    std::lock_guard<std::mutex> lock(ctx->state_mutex);
                    ctx->distance_estimator.setEnvModeString(env, custom_n);
                    applied_env = ctx->distance_estimator.getEnvModeString();
                    applied_n = ctx->distance_estimator.getPathLossExponent();
                }
            } else {
                fallback_distance_estimator_.setEnvModeString(env, custom_n);
                applied_env = fallback_distance_estimator_.getEnvModeString();
                applied_n = fallback_distance_estimator_.getPathLossExponent();
                std::vector<std::shared_ptr<DeviceContext>> list;
                {
                    std::lock_guard<std::mutex> lock(devices_mutex_);
                    for (const auto &k : device_order_) {
                        auto it = devices_.find(k);
                        if (it != devices_.end() && it->second) list.push_back(it->second);
                    }
                }
                for (auto &ctx : list) {
                    std::lock_guard<std::mutex> lock(ctx->state_mutex);
                    ctx->distance_estimator.setEnvModeString(env, custom_n);
                    applied_env = ctx->distance_estimator.getEnvModeString();
                    applied_n = ctx->distance_estimator.getPathLossExponent();
                }
            }
            std::ostringstream resp;
            resp << "{\"status\":\"ok\",\"env\":\"" << applied_env
                 << "\",\"applied_n\":" << applied_n << "}";
            sendAll(client_fd, httpResponse("200 OK", "application/json; charset=utf-8", resp.str()));
            return;
        } else if (path == "/api/distance/set_n") {
            float custom_n = 1.75f;
            size_t npos = body.find("\"n\"");
            if (npos != std::string::npos) {
                size_t colon = body.find(':', npos);
                if (colon != std::string::npos) {
                    try { custom_n = std::stof(body.substr(colon + 1)); } catch (...) {}
                }
            }
            float applied_n = custom_n;
            if (!req_mac.empty() && req_mac != "auto") {
                auto ctx = findDeviceContext(req_mac);
                if (ctx) {
                    std::lock_guard<std::mutex> lock(ctx->state_mutex);
                    ctx->distance_estimator.setPathLossExponent(custom_n);
                    applied_n = ctx->distance_estimator.getPathLossExponent();
                }
            } else {
                fallback_distance_estimator_.setPathLossExponent(custom_n);
                applied_n = fallback_distance_estimator_.getPathLossExponent();
                std::vector<std::shared_ptr<DeviceContext>> list;
                {
                    std::lock_guard<std::mutex> lock(devices_mutex_);
                    for (const auto &k : device_order_) {
                        auto it = devices_.find(k);
                        if (it != devices_.end() && it->second) list.push_back(it->second);
                    }
                }
                for (auto &ctx : list) {
                    std::lock_guard<std::mutex> lock(ctx->state_mutex);
                    ctx->distance_estimator.setPathLossExponent(custom_n);
                    applied_n = ctx->distance_estimator.getPathLossExponent();
                }
            }
            std::ostringstream resp;
            resp << "{\"status\":\"ok\",\"applied_n\":" << applied_n << "}";
            sendAll(client_fd, httpResponse("200 OK", "application/json; charset=utf-8", resp.str()));
            return;
        } else if (path == "/api/distance/reset_cal") {
            std::string mac = resolvePrimaryMac();
            auto ctx = findDeviceContext(mac);
            if (ctx) {
                std::lock_guard<std::mutex> lock(ctx->state_mutex);
                ctx->distance_estimator.resetCalibration(mac);
            } else {
                fallback_distance_estimator_.resetCalibration(mac);
            }
            sendAll(client_fd, httpResponse("200 OK", "application/json; charset=utf-8", "{\"status\":\"ok\",\"message\":\"Calibration reset\"}"));
            return;
        }
    } else if (method == "GET") {
        if (path == "/api/distance/calibrations") {
            auto ctx = findDeviceContext(req_mac);
            std::vector<DeviceCalibration> list;
            if (ctx) {
                std::lock_guard<std::mutex> lock(ctx->state_mutex);
                list = ctx->distance_estimator.getAllCalibrations();
            } else {
                list = fallback_distance_estimator_.getAllCalibrations();
            }
            std::ostringstream resp;
            resp << "{\"calibrations\":[";
            for (size_t i = 0; i < list.size(); ++i) {
                if (i > 0) resp << ",";
                resp << "{\"mac\":\"" << list[i].mac
                     << "\",\"band\":\"" << list[i].band
                     << "\",\"a_1m\":" << list[i].a_1m
                     << ",\"n\":" << list[i].n
                     << ",\"dist\":" << list[i].calibrated_at_dist_m
                     << ",\"ts\":" << list[i].timestamp_sec << "}";
            }
            resp << "]}";
            sendAll(client_fd, httpResponse("200 OK", "application/json; charset=utf-8", resp.str()));
            return;
        }
    }

    sendAll(client_fd, httpResponse("404 Not Found", "application/json; charset=utf-8", "{\"error\":\"Unknown distance API\"}"));
}

void WebServer::handleV6Api(int client_fd, const std::string &method,
                            const std::string &path, const std::string &body) {
    (void)method;
    (void)body;

    if (path == "/api/v6/devices") {
        std::ostringstream ss;
        ss << "[";
        if (prober_) {
            ProberStatus ps = prober_->getStatus(false);
            bool first = true;
            for (const auto &c : ps.clients) {
                if (c.mac.empty()) continue;
                if (!first) ss << ",";
                first = false;
                ss << "{\"mac\":\"" << c.mac << "\",\"ip\":\"" << c.ip << "\",\"hostname\":\"" << escapeJsonString(c.hostname) << "\"}";
            }
        }
        ss << "]";
        sendAll(client_fd, httpResponse("200 OK", "application/json; charset=utf-8", ss.str()));
        return;
    }

    if (path == "/api/v6/score" || path == "/api/v6/status") {
        std::string target_mac = cfr_controller_ ? cfr_controller_->getTargetMac() : "";
        std::ostringstream ss;
        ss << "{"
           << "\"status\":\"ok\""
           << ",\"mode\":\"standalone_8082\""
           << ",\"port\":8082"
           << ",\"target_mac\":\"" << escapeJsonString(target_mac) << "\""
           << "}";
        sendAll(client_fd, httpResponse("200 OK", "application/json; charset=utf-8", ss.str()));
        return;
    }

    if (path == "/api/v6/start" || path == "/api/v6/stop" || path == "/api/v6/reset") {
        sendAll(client_fd, httpResponse("200 OK", "application/json; charset=utf-8",
                                        "{\"status\":\"ok\",\"mode\":\"standalone_8082\",\"port\":8082}"));
        return;
    }

    if (path == "/api/v6/sensitivity" || path == "/api/v6/config") {
        sendAll(client_fd, httpResponse("200 OK", "application/json; charset=utf-8",
                                        "{\"status\":\"ok\",\"mode\":\"standalone_8082\",\"threshold_high\":0.80,\"threshold_low\":0.65}"));
        return;
    }

    sendAll(client_fd, httpResponse("404 Not Found", "application/json; charset=utf-8",
                                    "{\"error\":\"Unknown V6 API endpoint\"}"));
}

void WebServer::handleIngestClient(int client_fd) {
    CSIParser parser;
    uint8_t buffer[16384];
    while (is_running_) {
        const ssize_t bytes_read = recv(client_fd, buffer, sizeof(buffer), 0);
        if (bytes_read < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        if (bytes_read == 0)
            break;

        std::vector<CSIData> frames;
        if (!parser.feed(buffer, static_cast<size_t>(bytes_read), frames)) {
            std::cerr << "[Ingest] Invalid or oversized relay stream; "
                         "disconnecting client\n";
            break;
        }
        for (const CSIData &frame : frames)
            publish(frame);
    }
}

std::string WebServer::buildAllDopplerJson(bool compact, const std::string &client_sig) const {
    std::string mode;
    std::vector<std::shared_ptr<DeviceContext>> list;
    {
        std::lock_guard<std::mutex> lock(devices_mutex_);
        mode = capture_mode_;
        for (const auto &k : device_order_) {
            auto it = devices_.find(k);
            if (it != devices_.end() && it->second) list.push_back(it->second);
        }
    }

    std::string sig = mode;
    for (const auto &ctx : list) {
        std::lock_guard<std::mutex> slock(ctx->state_mutex);
        sig += '-';
        for (char ch : ctx->mac_key) {
            if (std::isalnum(static_cast<unsigned char>(ch))) sig += ch;
        }
        sig += '_';
        sig += std::to_string(ctx->motion_detector.getDopplerVersion());
    }
    if (!client_sig.empty() && client_sig == sig) {
        return "{\"unchanged\":true,\"sig\":\"" + escapeJsonString(sig) + "\"}";
    }

    std::string out;
    out.reserve(list.size() * (compact ? 16384 : 36864) + 256);
    out += "{\"capture_mode\":\"";
    out += mode;
    out += "\",\"sig\":\"";
    out += escapeJsonString(sig);
    out += "\",\"devices\":{";
    bool first = true;
    for (const auto &ctx : list) {
        std::string snap;
        std::string mac_key;
        {
            std::lock_guard<std::mutex> slock(ctx->state_mutex);
            mac_key = ctx->mac_key;
            snap = ctx->motion_detector.getDopplerSnapshotJson(compact);
        }
        if (!first) out += ',';
        first = false;
        out += '"';
        out += escapeJsonString(mac_key);
        out += "\":";
        out += snap;
    }
    out += "}}";
    return out;
}

std::string WebServer::buildShared100HzJson(const std::string &req_mac, double since_s,
                                            double span_s) const {
    std::string mode;
    std::vector<std::shared_ptr<DeviceContext>> list;
    if (!req_mac.empty()) {
        auto ctx = findDeviceContext(req_mac);
        if (ctx) {
            list.push_back(ctx);
        }
        std::lock_guard<std::mutex> lock(devices_mutex_);
        mode = capture_mode_;
    } else {
        std::lock_guard<std::mutex> lock(devices_mutex_);
        mode = capture_mode_;
        for (const auto &k : device_order_) {
            auto it = devices_.find(k);
            if (it != devices_.end() && it->second) {
                list.push_back(it->second);
            }
        }
    }

    std::string out;
    out.reserve(list.size() * 16384 + 256);
    out += "{\"capture_mode\":\"";
    out += mode;
    out += "\",\"fs_hz\":100,\"cols\":";
    out += std::to_string(MotionDetector::kFlatToneCount);
    out += ",\"devices\":{";

    bool first_dev = true;
    std::vector<MotionDetector::SharedFrontendFrame> frames;
    char buf[64];
    for (const auto &ctx : list) {
        std::string mac_key;
        bool calibrated = false;
        double raw_rate_hz = 0.0;
        double active_fs_hz = 100.0;
        float energy_db = 0.0f;
        frames.clear();
        {
            std::lock_guard<std::mutex> slock(ctx->state_mutex);
            mac_key = ctx->mac_key;
            calibrated = ctx->has_frame && ctx->latest_frame.motion_calibrated;
            energy_db = ctx->has_frame && std::isfinite(ctx->latest_frame.doppler_energy_db)
                ? ctx->latest_frame.doppler_energy_db
                : 0.0f;
            raw_rate_hz = ctx->motion_detector.getRawPacketRateHz();
            active_fs_hz = ctx->motion_detector.getActiveFsHz();
            ctx->motion_detector.getShared100HzWindow(span_s, frames);
        }

        if (!first_dev) out += ',';
        first_dev = false;
        out += '"';
        out += escapeJsonString(mac_key);
        out += "\":{\"calibrated\":";
        out += (calibrated ? "true" : "false");
        std::snprintf(buf, sizeof(buf), ",\"raw_rate_hz\":%.2f,\"active_fs_hz\":%.1f,\"energy_db\":%.2f",
                      raw_rate_hz, active_fs_hz, static_cast<double>(energy_db));
        out += buf;
        out += ",\"frames\":[";
        bool first_fr = true;
        for (const auto &sf : frames) {
            if (since_s >= 0.0 && sf.t_sec <= since_s + 1.0e-5) {
                continue;
            }
            if (!first_fr) out += ',';
            first_fr = false;
            std::snprintf(buf, sizeof(buf), "[%.4f", sf.t_sec);
            out += buf;
            for (size_t c = 0; c < MotionDetector::kFlatToneCount; ++c) {
                const float v = std::isfinite(sf.a42[c]) ? sf.a42[c] : 0.0f;
                std::snprintf(buf, sizeof(buf), ",%.5f", static_cast<double>(v));
                out += buf;
            }
            out += ']';
        }
        out += "]}";
    }
    out += "}}";
    return out;
}

std::string WebServer::buildMultiSummaryJson() const {
    std::string mode;
    std::vector<std::shared_ptr<DeviceContext>> list;
    uint64_t total_reassigned = 0;
    {
        std::lock_guard<std::mutex> lock(devices_mutex_);
        mode = capture_mode_;
        total_reassigned = reassigned_frames_total_;
        for (const auto &k : device_order_) {
            auto it = devices_.find(k);
            if (it != devices_.end() && it->second) list.push_back(it->second);
        }
    }

    std::vector<TargetProbeStats> probe_stats;
    if (prober_) {
        probe_stats = prober_->getStatus(false).target_stats;
    }

    const uint64_t now_ns = steadyNowNs();
    struct TxSnap {
        std::string mac_upper;
        std::string mac_key;
        std::string ip;
        std::string hostname;
        double fps = 0.0;
        uint64_t valid_frames = 0;
        bool has_data = false;
        bool motion_calibrated = false;
        size_t cal_frames = 0;
        std::string presence_status = "calibrating";
        std::string macro_activity = "none";
        std::string target_class = "none";
        std::string tx_role = "auto";
        float human_confidence = 0.0f;
        float pet_confidence = 0.0f;
        float csi_ratio_scatter = 0.0f;
        float affected_tone_ratio = 0.0f;
        float rssi_drop_db = 0.0f;
        float los_drop = 0.0f;
        float doppler_spectral_spread = 0.0f;
        float motion_score = 0.0f;
        float doppler_energy_db = 0.0f;
        float doppler_hz = 0.0f;
        float doppler_vel = 0.0f;
        float doppler_acc = 0.0f;
        float doppler_rms = 0.0f;
        bool wave_detected = false;
        float wave_conf = 0.0f;
        float distance_m = 0.0f;
        std::string distance_zone = "unknown";
        float stability_score = 0.0f;
        std::string stability_status = "calibrating";
        int rssi_db = 0;
        uint64_t probe_sent = 0;
        uint64_t probe_replies = 0;
        double probe_rtt = 0.0;
        double delta_energy = 0.0;
        bool live = false;
    };

    std::vector<TxSnap> snaps;
    snaps.reserve(list.size());
    std::vector<PetHumanClassifier::MultiTxInput> ph_inputs;
    ph_inputs.reserve(list.size());

    bool any_moving = false;
    bool any_waving = false;
    bool any_calibrated = false;
    float max_energy_db = 0.0f;
    float max_motion_score = 0.0f;
    float dom_doppler_hz = 0.0f;
    std::string dom_mac;
    std::string dom_name;
    size_t live_count = 0;
    double sum_delta = 0.0;

    for (const auto &ctx : list) {
        TxSnap s;
        {
            std::lock_guard<std::mutex> slock(ctx->state_mutex);
            s.mac_upper = ctx->mac_upper;
            s.mac_key = ctx->mac_key;
            s.ip = ctx->ip;
            s.hostname = ctx->hostname;
            s.tx_role = ctx->tx_role;
            s.valid_frames = ctx->valid_frames;
            s.has_data = ctx->has_frame;
            const bool recent = ctx->has_frame && ctx->last_frame_mono_ns > 0 &&
                                (now_ns > ctx->last_frame_mono_ns) &&
                                ((now_ns - ctx->last_frame_mono_ns) < 3500000000ULL);
            const double sliding_fps = computeSlidingFps(ctx->frame_times_ns, now_ns);
            ctx->fps_ema = sliding_fps;
            s.fps = recent ? sliding_fps : 0.0;
            s.live = recent;
            if (ctx->has_frame) {
                const auto &f = ctx->latest_frame;
                s.motion_calibrated = f.motion_calibrated;
                s.cal_frames = f.motion_calibration_frames;
                s.presence_status = f.presence_status;
                s.macro_activity = f.macro_activity;
                s.target_class = f.target_class;
                s.human_confidence = std::isfinite(f.human_confidence) ? f.human_confidence : 0.0f;
                s.pet_confidence = std::isfinite(f.pet_confidence) ? f.pet_confidence : 0.0f;
                s.csi_ratio_scatter = std::isfinite(f.csi_ratio_scatter) ? f.csi_ratio_scatter : 0.0f;
                s.affected_tone_ratio = std::isfinite(f.affected_tone_ratio) ? f.affected_tone_ratio : 0.0f;
                s.rssi_drop_db = std::isfinite(f.rssi_drop_db) ? f.rssi_drop_db : 0.0f;
                s.los_drop = std::isfinite(f.los_drop) ? f.los_drop : 0.0f;
                s.doppler_spectral_spread = std::isfinite(f.doppler_spectral_spread) ? f.doppler_spectral_spread : 0.0f;
                s.motion_score = std::isfinite(f.motion_score) ? f.motion_score : 0.0f;
                s.doppler_energy_db = std::isfinite(f.doppler_energy_db) ? f.doppler_energy_db : 0.0f;
                s.doppler_hz = std::isfinite(f.doppler_hz) ? f.doppler_hz : 0.0f;
                s.doppler_vel = std::isfinite(f.doppler_velocity_mps) ? f.doppler_velocity_mps : 0.0f;
                s.doppler_acc = std::isfinite(f.doppler_accel_mps2) ? f.doppler_accel_mps2 : 0.0f;
                s.doppler_rms = std::isfinite(f.doppler_rms_db) ? f.doppler_rms_db : 0.0f;
                s.wave_detected = f.wave_detected;
                s.wave_conf = std::isfinite(f.wave_confidence) ? f.wave_confidence : 0.0f;
                s.distance_m = std::isfinite(f.estimated_distance_m) ? f.estimated_distance_m : 0.0f;
                s.distance_zone = f.distance_zone;
                s.stability_score = std::isfinite(f.link_stability_score) ? f.link_stability_score : 0.0f;
                s.stability_status = f.link_status_text;
                s.rssi_db = static_cast<int>(f.rssi_comb_db);
            }
        }

        for (const auto &ps : probe_stats) {
            if ((!s.ip.empty() && ps.ip == s.ip) || equalsIgnoreCase(ps.mac, s.mac_upper)) {
                s.probe_sent = ps.packets_sent;
                s.probe_replies = ps.replies;
                s.probe_rtt = ps.avg_rtt_ms;
                break;
            }
        }

        const bool dev_moving = (s.presence_status == "human_moving" || s.presence_status == "pet_moving");
        if (s.live) ++live_count;
        if (s.motion_calibrated) any_calibrated = true;
        if (dev_moving) any_moving = true;
        if (s.wave_detected || s.macro_activity == "waving") any_waving = true;

        PetHumanClassifier::MultiTxInput phi;
        phi.role = s.tx_role;
        phi.live = s.live;
        phi.motion_calibrated = s.motion_calibrated;
        phi.moving = dev_moving;
        phi.energy_db = s.doppler_energy_db;
        phi.human_confidence = s.human_confidence;
        phi.rssi_drop_db = s.rssi_drop_db;
        phi.affected_tone_ratio = s.affected_tone_ratio;
        ph_inputs.push_back(std::move(phi));

        if (s.doppler_energy_db > max_energy_db && s.doppler_energy_db >= 0.25f) {
            max_energy_db = s.doppler_energy_db;
            dom_doppler_hz = s.doppler_hz;
            dom_mac = s.mac_upper;
            dom_name = s.hostname.empty() ? s.mac_upper : s.hostname;
        }
        if (s.motion_score > max_motion_score) max_motion_score = s.motion_score;
        s.delta_energy = std::max(0.05, static_cast<double>(s.doppler_energy_db));
        sum_delta += s.delta_energy;
        snaps.push_back(std::move(s));
    }

    const PetHumanClassifier::MultiTxResult ph_fused = PetHumanClassifier::fuseMultiTx(ph_inputs);
    float fused_rssi_drop = 0.0f;
    float fused_los_drop = 0.0f;
    float fused_affected_ratio = 0.0f;
    float fused_scatter = 0.0f;
    float fused_spectral_spread = 0.0f;
    float fused_accel = 0.0f;
    for (const auto &s : snaps) {
        if (!s.live || !s.motion_calibrated) continue;
        const bool s_moving = (s.presence_status == "human_moving" || s.presence_status == "pet_moving");
        if (any_moving && !s_moving) continue;
        fused_rssi_drop = std::max(fused_rssi_drop, s.rssi_drop_db);
        fused_los_drop = std::max(fused_los_drop, s.los_drop);
        fused_affected_ratio = std::max(fused_affected_ratio, s.affected_tone_ratio);
        fused_scatter = std::max(fused_scatter, s.csi_ratio_scatter);
        fused_spectral_spread = std::max(fused_spectral_spread, s.doppler_spectral_spread);
        if (std::abs(s.doppler_accel_mps2) > std::abs(fused_accel)) {
            fused_accel = s.doppler_accel_mps2;
        }
    }
    const std::string fused_presence =
        any_moving ? ((!any_waving && ph_fused.target_class == "pet") ? "pet_moving" : "human_moving")
                   : (any_calibrated ? "empty_room" : "calibrating");
    const std::string fused_activity = any_waving ? "waving" : (any_moving ? "moving" : "none");

    std::ostringstream ss;
    ss << std::fixed << std::setprecision(2)
       << "{\"capture_mode\":\"" << mode << "\""
       << ",\"devices\":[";
    for (size_t i = 0; i < snaps.size(); ++i) {
        if (i > 0) ss << ",";
        const auto &s = snaps[i];
        ss << "{\"tx_index\":" << (i + 1)
           << ",\"mac\":\"" << escapeJsonString(s.mac_upper) << "\""
           << ",\"mac_key\":\"" << escapeJsonString(s.mac_key) << "\""
           << ",\"ip\":\"" << escapeJsonString(s.ip) << "\""
           << ",\"hostname\":\"" << escapeJsonString(s.hostname) << "\""
           << ",\"tx_role\":\"" << escapeJsonString(s.tx_role) << "\""
           << ",\"live\":" << (s.live ? "true" : "false")
           << ",\"has_data\":" << (s.has_data ? "true" : "false")
           << ",\"fps\":" << s.fps
           << ",\"frames_valid\":" << s.valid_frames
           << ",\"probe_sent\":" << s.probe_sent
           << ",\"probe_replies\":" << s.probe_replies
           << ",\"probe_rtt_ms\":" << s.probe_rtt
           << ",\"motion_calibrated\":" << (s.motion_calibrated ? "true" : "false")
           << ",\"motion_calibration_frames\":" << s.cal_frames
           << ",\"presence_status\":\"" << escapeJsonString(s.presence_status) << "\""
           << ",\"target_class\":\"" << escapeJsonString(s.target_class) << "\""
           << ",\"human_confidence\":" << s.human_confidence
           << ",\"pet_confidence\":" << s.pet_confidence
           << ",\"csi_ratio_scatter\":" << s.csi_ratio_scatter
           << ",\"affected_tone_ratio\":" << s.affected_tone_ratio
           << ",\"rssi_drop_db\":" << s.rssi_drop_db
           << ",\"los_drop\":" << s.los_drop
           << ",\"doppler_spectral_spread\":" << s.doppler_spectral_spread
           << ",\"macro_activity\":\"" << escapeJsonString(s.macro_activity) << "\""
           << ",\"motion_score\":" << s.motion_score
           << ",\"doppler_energy_db\":" << s.doppler_energy_db
           << ",\"doppler_hz\":" << s.doppler_hz
           << ",\"doppler_velocity_mps\":" << s.doppler_vel
           << ",\"doppler_accel_mps2\":" << s.doppler_acc
           << ",\"doppler_rms_db\":" << s.doppler_rms
           << ",\"wave_detected\":" << (s.wave_detected ? "true" : "false")
           << ",\"wave_confidence\":" << s.wave_conf
           << ",\"estimated_distance_m\":" << s.distance_m
           << ",\"distance_zone\":\"" << escapeJsonString(s.distance_zone) << "\""
           << ",\"link_stability_score\":" << s.stability_score
           << ",\"link_status_text\":\"" << escapeJsonString(s.stability_status) << "\""
           << ",\"rssi_comb_db\":" << s.rssi_db << "}";
    }
    ss << "],\"fusion\":{"
       << "\"presence_status\":\"" << fused_presence << "\""
       << ",\"target_class\":\"" << escapeJsonString(ph_fused.target_class) << "\""
       << ",\"human_confidence\":" << ph_fused.human_confidence
       << ",\"pet_confidence\":" << ph_fused.pet_confidence
       << ",\"high_low_ratio\":" << ph_fused.high_low_ratio
       << ",\"rssi_drop_db\":" << fused_rssi_drop
       << ",\"los_drop\":" << fused_los_drop
       << ",\"affected_tone_ratio\":" << fused_affected_ratio
       << ",\"csi_ratio_scatter\":" << fused_scatter
       << ",\"doppler_spectral_spread\":" << fused_spectral_spread
       << ",\"doppler_accel_mps2\":" << fused_accel
       << ",\"macro_activity\":\"" << fused_activity << "\""
       << ",\"energy_db\":" << max_energy_db
       << ",\"motion_score\":" << max_motion_score
       << ",\"doppler_hz\":" << dom_doppler_hz
       << ",\"dominant_mac\":\"" << escapeJsonString(dom_mac) << "\""
       << ",\"dominant_name\":\"" << escapeJsonString(dom_name) << "\""
       << ",\"live_tx_count\":" << live_count
       << ",\"total_tx_count\":" << snaps.size()
       << ",\"reassigned_frames\":" << total_reassigned
       << ",\"shares\":[";
    for (size_t i = 0; i < snaps.size(); ++i) {
        if (i > 0) ss << ",";
        const double pct = (sum_delta > 0.0) ? (100.0 * snaps[i].delta_energy / sum_delta) : 0.0;
        ss << "{\"tx_index\":" << (i + 1)
           << ",\"mac\":\"" << escapeJsonString(snaps[i].mac_upper) << "\""
           << ",\"mac_key\":\"" << escapeJsonString(snaps[i].mac_key) << "\""
           << ",\"pct\":" << pct << "}";
    }
    ss << "]}}";
    return ss.str();
}

void WebServer::handleEventStream(int client_fd, const std::string &raw_target) {
    // Thiết lập timeout gửi và tắt Nagle's algorithm để phản hồi tức thì, tránh ứ đọng Send-Q khi Wi-Fi lag
    struct timeval snd_tv;
    snd_tv.tv_sec = 2;
    snd_tv.tv_usec = 0;
    setsockopt(client_fd, SOL_SOCKET, SO_SNDTIMEO, (const char *)&snd_tv, sizeof(snd_tv));
    int one = 1;
    setsockopt(client_fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));

    const std::string headers = "HTTP/1.1 200 OK\r\n"
                                "Content-Type: text/event-stream\r\n"
                                "Cache-Control: no-cache\r\n"
                                "Connection: keep-alive\r\n"
                                "X-Accel-Buffering: no\r\n\r\n";
    if (!sendAll(client_fd, headers))
        return;

    const std::string req_mac = normalizeMacLowerStr(getQueryParam(raw_target, "mac"));
    const std::string sc_param = getQueryParam(raw_target, "subcarriers");
    const bool include_subcarriers = (sc_param == "1" || sc_param == "true");
    std::cout << "[Web] SSE client stream connected (fd=" << client_fd
              << ", focus=" << (req_mac.empty() ? "auto" : req_mac) << ")\n";

    constexpr int64_t kPaceMs = 20;        // ~50 FPS cho focus stream
    constexpr int64_t kMultiPaceMs = 200;  // ~5 Hz cho multi_summary đồng thời N TX
    uint64_t last_global_seq = 0;
    uint64_t last_focus_seq = 0;
    uint64_t last_multi_seq = 0;
    auto last_send_time = std::chrono::steady_clock::time_point{};
    auto last_multi_time = std::chrono::steady_clock::time_point{};
    auto last_keepalive_time = std::chrono::steady_clock::now();

    while (is_running_) {
        if (isSocketClosed(client_fd)) {
            break;
        }

        uint64_t cur_global_seq = 0;
        {
            std::unique_lock<std::mutex> lock(sse_mutex_);
            sse_cv_.wait_for(
                lock, std::chrono::milliseconds(150), [this, last_global_seq] {
                    return !is_running_ || global_sequence_ != last_global_seq;
                });
            if (!is_running_) break;
            cur_global_seq = global_sequence_;
        }

        if (isSocketClosed(client_fd)) {
            break;
        }

        const auto now = std::chrono::steady_clock::now();
        bool sent_anything = false;
        bool pending_focus = false;
        bool pending_multi = false;
        int64_t wait_ms = 150;

        // 1. Gửi event: csi cho TX focus (hoặc TX đầu tiên ở single mode)
        auto focus_ctx = findDeviceContext(req_mac);
        if (focus_ctx) {
            CSIData frame;
            uint64_t fseq = 0;
            bool fhas = false;
            {
                std::lock_guard<std::mutex> lock(focus_ctx->state_mutex);
                fhas = focus_ctx->has_frame;
                fseq = focus_ctx->sequence;
                if (fhas) frame = focus_ctx->latest_frame;
            }
            if (fhas && fseq != last_focus_seq) {
                const int64_t elapsed_ms =
                    (last_send_time == std::chrono::steady_clock::time_point{})
                        ? kPaceMs
                        : std::chrono::duration_cast<std::chrono::milliseconds>(now - last_send_time).count();
                if (elapsed_ms >= kPaceMs) {
                    last_send_time = now;
                    last_focus_seq = fseq;
                    last_keepalive_time = now;
                    const std::string event =
                        "id: " + std::to_string(cur_global_seq) +
                        "\nevent: csi\ndata: " +
                        frame.toJson(false, include_subcarriers) + "\n\n";
                    if (!sendAll(client_fd, event)) break;
                    sent_anything = true;
                } else {
                    pending_focus = true;
                    wait_ms = std::min<int64_t>(wait_ms, std::max<int64_t>(1, kPaceMs - elapsed_ms));
                }
            }
        }

        // 2. Ở chế độ multi (hoặc offline replay >= 2 TX): đẩy đồng thời multi_summary (~5 Hz)
        bool is_multi_active = false;
        const bool cfr_live = (cfr_controller_ && cfr_controller_->isCapturingLive());
        {
            std::lock_guard<std::mutex> lock(devices_mutex_);
            is_multi_active = (capture_mode_ == "multi") || (!cfr_live && device_order_.size() > 1);
        }
        if (is_multi_active && cur_global_seq != last_multi_seq) {
            const int64_t multi_elapsed =
                (last_multi_time == std::chrono::steady_clock::time_point{})
                    ? kMultiPaceMs
                    : std::chrono::duration_cast<std::chrono::milliseconds>(now - last_multi_time).count();
            if (multi_elapsed >= kMultiPaceMs) {
                last_multi_time = now;
                last_multi_seq = cur_global_seq;
                last_keepalive_time = now;
                const std::string mevent =
                    "event: multi_summary\ndata: " +
                    buildMultiSummaryJson() + "\n\n";
                if (!sendAll(client_fd, mevent)) break;
                sent_anything = true;
            } else {
                pending_multi = true;
                wait_ms = std::min<int64_t>(wait_ms, std::max<int64_t>(1, kMultiPaceMs - multi_elapsed));
            }
        }

        last_global_seq = cur_global_seq;

        if (pending_focus || pending_multi) {
            // Ngủ đúng phần thời gian còn lại tới mốc pace tiếp theo để tránh 100% CPU busy-spin
            std::unique_lock<std::mutex> lock(sse_mutex_);
            sse_cv_.wait_for(lock, std::chrono::milliseconds(wait_ms), [this] {
                return !is_running_;
            });
        } else if (!sent_anything &&
                   std::chrono::duration_cast<std::chrono::seconds>(now - last_keepalive_time).count() >= 10) {
            if (!sendAll(client_fd, ": keep-alive\n\n"))
                break;
            last_keepalive_time = now;
        }
    }

    std::cout << "[Web] SSE client stream disconnected (fd=" << client_fd << ")\n";
}

std::string WebServer::readFile(const std::string &filepath) const {
    std::ifstream file(filepath, std::ios::binary);
    if (!file)
        return {};
    std::ostringstream contents;
    contents << file.rdbuf();
    return contents.str();
}

std::string WebServer::getLocalIP() const {
    std::string local_ip = "127.0.0.1";
    ifaddrs *interfaces = nullptr;
    if (getifaddrs(&interfaces) != 0)
        return local_ip;

    for (ifaddrs *interface = interfaces; interface != nullptr;
         interface = interface->ifa_next) {
        if (!interface->ifa_addr || interface->ifa_addr->sa_family != AF_INET ||
            (interface->ifa_flags & IFF_LOOPBACK) != 0)
            continue;

        char address[INET_ADDRSTRLEN]{};
        const auto *ipv4 =
            reinterpret_cast<const sockaddr_in *>(interface->ifa_addr);
        if (inet_ntop(AF_INET, &ipv4->sin_addr, address, sizeof(address))) {
            local_ip = address;
            break;
        }
    }
    freeifaddrs(interfaces);
    return local_ip;
}
