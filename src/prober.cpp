#include "prober.hpp"
#include "driver_audit_logger.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

#include <arpa/inet.h>
#include <ctime>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#ifdef __linux__
#include <linux/if_packet.h>
#include <net/ethernet.h>
#include <net/if.h>
#include <netinet/if_ether.h>
#endif

namespace {
#pragma pack(push, 1)
struct ArpPacket {
    uint8_t dst_mac[6];
    uint8_t src_mac[6];
    uint16_t ethertype;
    uint16_t hw_type;
    uint16_t proto_type;
    uint8_t hw_size;
    uint8_t proto_size;
    uint16_t opcode;
    uint8_t sender_mac[6];
    uint32_t sender_ip;
    uint8_t target_mac[6];
    uint32_t target_ip;
};

struct IcmpEchoPacket {
    uint8_t type;        // 8 = ICMP_ECHO
    uint8_t code;        // 0
    uint16_t checksum;
    uint16_t id;
    uint16_t sequence;
    char payload[32];
};
#pragma pack(pop)

uint16_t calculateIcmpChecksum(const void *data, size_t len) {
    const uint16_t *buf = static_cast<const uint16_t *>(data);
    uint32_t sum = 0;
    while (len > 1) {
        sum += *buf++;
        len -= 2;
    }
    if (len == 1) {
        sum += *reinterpret_cast<const uint8_t *>(buf);
    }
    sum = (sum >> 16) + (sum & 0xFFFF);
    sum += (sum >> 16);
    return static_cast<uint16_t>(~sum);
}

std::string normalizeMacLower(std::string mac) {
    std::transform(mac.begin(), mac.end(), mac.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    return mac;
}

std::string normalizeMacUpper(std::string mac) {
    std::transform(mac.begin(), mac.end(), mac.begin(),
                   [](unsigned char c) { return std::toupper(c); });
    return mac;
}

bool isValidMac(const std::string &mac) {
    if (mac.size() != 17) return false;
    int colons = 0;
    for (size_t i = 0; i < mac.size(); ++i) {
        if (i % 3 == 2) {
            if (mac[i] != ':') return false;
            colons++;
        } else {
            if (!std::isxdigit(static_cast<unsigned char>(mac[i]))) return false;
        }
    }
    return colons == 5;
}

bool isValidIpv4(const std::string &ip) {
    if (ip.find(':') != std::string::npos) return false; // Ignore IPv6
    int dots = 0;
    for (char c : ip) {
        if (c == '.') dots++;
        else if (!std::isdigit(static_cast<unsigned char>(c))) return false;
    }
    return dots == 3 && ip != "0.0.0.0";
}

uint64_t monotonicNs() {
#ifdef __linux__
    struct timespec ts {};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<uint64_t>(ts.tv_sec) * 1000000000ULL +
           static_cast<uint64_t>(ts.tv_nsec);
#else
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
#endif
}
} // namespace

std::string ProberStatus::toStimulusJson() const {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2)
        << "{\"enabled\":" << (enabled ? "true" : "false")
        << ",\"active\":" << (active ? "true" : "false")
        << ",\"mode\":\"" << mode << "\""
        << ",\"protocol\":\"" << protocol << "\""
        << ",\"target_ip\":\"" << target_ip << "\""
        << ",\"interval_ms\":" << interval_ms
        << ",\"sent\":" << packets_sent
        << ",\"replies\":" << replies
        << ",\"timeouts\":" << timeouts
        << ",\"missed\":" << missed
        << ",\"actual_hz\":" << actual_hz
        << ",\"avg_rtt_ms\":" << avg_rtt_ms
        << ",\"targets\":[";
    for (size_t i = 0; i < target_stats.size(); ++i) {
        if (i > 0) oss << ",";
        const auto &ts = target_stats[i];
        oss << "{\"ip\":\"" << ts.ip << "\""
            << ",\"mac\":\"" << ts.mac << "\""
            << ",\"sent\":" << ts.packets_sent
            << ",\"replies\":" << ts.replies
            << ",\"timeouts\":" << ts.timeouts
            << ",\"actual_hz\":" << ts.actual_hz
            << ",\"avg_rtt_ms\":" << ts.avg_rtt_ms
            << ",\"consecutive_timeouts\":" << ts.consecutive_timeouts
            << ",\"backoff_level\":" << ts.backoff_level
            << ",\"effective_interval_ms\":" << ts.effective_interval_ms << "}";
    }
    oss << "]}";
    return oss.str();
}

ActiveProber::ActiveProber(std::string interface_name)
    : interface_name_(std::move(interface_name)) {}

ActiveProber::~ActiveProber() { stop(); }

bool ActiveProber::start() {
    if (is_running_)
        return true;
    is_running_ = true;
    worker_thread_ = std::thread(&ActiveProber::run, this);
    return true;
}

void ActiveProber::stop() {
    if (!is_running_)
        return;
    is_running_ = false;
    cv_.notify_all();
    if (worker_thread_.joinable())
        worker_thread_.join();
    closeSockets();
}

void ActiveProber::setEnabled(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    enabled_ = enabled;
    ++config_generation_;
    if (!enabled_) {
        warmup_counter_ = 0;
        actual_hz_ = 0.0;
    }
    std::cout << "[Prober] State updated: " << (enabled_ ? "ENABLED" : "DISABLED (stopped completely)") << '\n';
    cv_.notify_all();
}

void ActiveProber::resetStats() {
    std::lock_guard<std::mutex> lock(mutex_);
    packets_sent_ = 0;
    replies_ = 0;
    timeouts_ = 0;
    missed_ = 0;
    actual_hz_ = 0.0;
    avg_rtt_ms_ = 0.0;
    pending_pings_.clear();
    for (auto &entry : target_entries_) {
        entry.stats.packets_sent = 0;
        entry.stats.replies = 0;
        entry.stats.timeouts = 0;
        entry.stats.actual_hz = 0.0;
        entry.stats.avg_rtt_ms = 0.0;
        entry.stats.consecutive_timeouts = 0;
        entry.stats.backoff_level = 0;
        entry.stats.effective_interval_ms = interval_ms_;
        entry.rate_window_sent = 0;
        entry.next_probe_ns = 0;
        entry.backoff_updated_ns = 0;
        entry.last_arp_ns = 0;
        entry.last_arp_reply_ns = 0;
        entry.last_csi_ns = 0;
        entry.last_icmp_keepalive_ns = 0;
        entry.last_reply_ns = 0;
    }
    ++config_generation_;
}

void ActiveProber::setConfig(bool enabled, const std::string &target_ip,
                             int interval_ms,
                             const std::string &target_mac_hint,
                             const std::string &protocol) {
    std::vector<std::pair<std::string, std::string>> pairs;
    if (!target_ip.empty() && target_ip != "auto") {
        pairs.emplace_back(target_ip, target_mac_hint);
    }
    setMultiConfig(enabled, pairs, interval_ms, protocol);
}

void ActiveProber::setConfig(bool enabled, const std::string &mode,
                             const std::vector<std::string> &target_ips,
                             int interval_ms,
                             const std::string &target_mac_hint,
                             const std::string &protocol) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        mode_ = (mode == "multi") ? "multi" : "single";
    }
    std::vector<std::pair<std::string, std::string>> pairs;
    for (size_t i = 0; i < target_ips.size(); ++i) {
        const std::string &ip = target_ips[i];
        if (ip.empty() || ip == "auto") continue;
        std::string mac = (i == 0 && target_ips.size() == 1 && !target_mac_hint.empty())
            ? target_mac_hint
            : findMacForIp(ip);
        pairs.emplace_back(ip, mac);
    }
    setMultiConfig(enabled, pairs, interval_ms, protocol);
}

void ActiveProber::setMultiConfig(bool enabled,
                                  const std::vector<std::pair<std::string, std::string>> &ip_mac_targets,
                                  int interval_ms,
                                  const std::string &protocol) {
    std::lock_guard<std::mutex> lock(mutex_);
    const bool was_enabled = enabled_;

    std::vector<TargetEntry> new_entries;
    for (const auto &kv : ip_mac_targets) {
        if (kv.first.empty() || kv.first == "auto") continue;
        bool dup = false;
        for (const auto &e : new_entries) {
            if (e.ip == kv.first) { dup = true; break; }
        }
        if (dup) continue;
        TargetEntry te;
        te.ip = kv.first;
        te.mac_hint = kv.second;
        te.stats.ip = kv.first;
        te.stats.mac = normalizeMacUpper(kv.second);
        te.stats.effective_interval_ms = std::max(1, std::min(interval_ms, 2000));
        new_entries.push_back(std::move(te));
    }

    bool target_changed = (new_entries.size() != target_entries_.size());
    if (!target_changed) {
        for (size_t i = 0; i < new_entries.size(); ++i) {
            if (new_entries[i].ip != target_entries_[i].ip) {
                target_changed = true;
                break;
            }
        }
    }

    enabled_ = enabled;
    target_entries_ = std::move(new_entries);
    target_ip_ = target_entries_.empty() ? "" : target_entries_.front().ip;
    target_mac_hint_ = target_entries_.empty() ? "" : target_entries_.front().mac_hint;
    if (!protocol.empty()) {
        protocol_ = (protocol == "icmp") ? "icmp" : "mixed";
    }
    interval_ms_ = std::max(1, std::min(interval_ms, 2000));
    ++config_generation_;

    // Kích hoạt chu kỳ nạp nhanh (Fast Warmup Burst) khi bật thu hoặc đổi tập mục tiêu
    if (enabled_ && (!was_enabled || target_changed)) {
        warmup_counter_ = static_cast<int>(12 * std::max<size_t>(1, target_entries_.size()));
        packets_sent_ = 0;
        replies_ = 0;
        timeouts_ = 0;
        missed_ = 0;
        avg_rtt_ms_ = 0.0;
        pending_pings_.clear();
    }

    std::string targets_desc;
    for (size_t i = 0; i < target_entries_.size(); ++i) {
        if (i > 0) targets_desc += ",";
        targets_desc += target_entries_[i].ip;
    }
    if (targets_desc.empty()) targets_desc = "auto";

    DriverAuditLogger::instance().log("PROBER", enabled_ ? "ENABLE" : "DISABLE", targets_desc,
        "interval_ms=" + std::to_string(interval_ms_) + " protocol=" + protocol_ +
        " count=" + std::to_string(target_entries_.size()));

    std::cout << "[Prober] Updated: " << (enabled_ ? "ENABLED" : "DISABLED")
              << " | Targets(" << target_entries_.size() << "): " << targets_desc
              << " | Protocol: " << protocol_
              << " | Fast Warmup: " << warmup_counter_.load()
              << " | Interval: " << interval_ms_ << " ms ("
              << (1000.0 / interval_ms_) << " Hz/target)\n";
    cv_.notify_all();
}

void ActiveProber::triggerBurst(const std::string &ip, const std::string &target_mac_hint, int count) {
    if (ip.empty() || count <= 0) return;
    if (udp_fd_ < 0 && raw_arp_fd_ < 0 && icmp_fd_ < 0) {
        initSockets();
    }
    std::string hint = target_mac_hint;
    if (hint.empty()) {
        std::lock_guard<std::mutex> lock(mutex_);
        hint = target_mac_hint_;
    }
    uint64_t sent_count = 0;
    for (int i = 0; i < count; ++i) {
        bool sent_icmp = sendIcmpProbe(ip);
        if (sent_icmp) {
            ++sent_count;
        }
        bool sent_arp = sendArpProbe(ip, hint);
        if (sent_arp && !sent_icmp) {
            ++sent_count;
        }
        // Gửi xen kẽ gói UDP 512 bytes nếu cần kích thích hàng đợi QoS
        if (udp_fd_ >= 0 && (i % 2 == 1 || (!sent_icmp && !sent_arp))) {
            if (sendUdpProbe(ip)) {
                ++sent_count;
            }
        }
        if (i + 1 < count) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    if (sent_count > 0) {
        std::lock_guard<std::mutex> lock(mutex_);
        packets_sent_ += sent_count;
    }
    DriverAuditLogger::instance().log("PROBER", "BURST", ip,
        "sent=" + std::to_string(sent_count) + "/" + std::to_string(count) + " hint_mac=" + hint);
    std::cout << "[Prober] Burst pre-warm sent " << sent_count << "/" << count
              << " packets to " << ip << " (MAC: " << (hint.empty() ? "N/A" : hint) << ")\n";
}

void ActiveProber::pruneOfflineIdleTargets(const std::vector<WifiCardInfo> &cards,
                                           const std::vector<ClientInfo> &clients,
                                           ProberStatus &status) {
    if (cards.empty()) return; // Không có hostapd (offline test trên PC) thì không tự xóa

    auto eqIgnoreCase = [](const std::string &a, const std::string &b) {
        if (a.size() != b.size()) return false;
        for (size_t i = 0; i < a.size(); ++i) {
            if (std::tolower(static_cast<unsigned char>(a[i])) !=
                std::tolower(static_cast<unsigned char>(b[i]))) return false;
        }
        return true;
    };

    auto isOnline = [&clients, &eqIgnoreCase](const TargetEntry &entry) {
        for (const auto &c : clients) {
            if (!entry.ip.empty() && c.ip == entry.ip) return true;
            if (!entry.mac_hint.empty() && !c.mac.empty() &&
                eqIgnoreCase(entry.mac_hint, c.mac)) {
                return true;
            }
        }
        return false;
    };

    std::lock_guard<std::mutex> lock(mutex_);
    if (enabled_) return; // Chỉ tự dọn khi prober đang nghỉ, tránh thay đổi lúc đang thu

    bool changed = false;
    std::vector<TargetEntry> kept;
    kept.reserve(target_entries_.size());
    for (const auto &entry : target_entries_) {
        if (entry.ip == "auto" || isOnline(entry)) {
            kept.push_back(entry);
        } else {
            changed = true;
        }
    }
    if (!changed && !target_ip_.empty() && target_ip_ != "auto" && target_entries_.empty()) {
        bool ip_online = false;
        for (const auto &c : clients) {
            if (c.ip == target_ip_) { ip_online = true; break; }
        }
        if (!ip_online) {
            target_ip_.clear();
            target_mac_hint_.clear();
            changed = true;
        }
    }
    if (changed) {
        target_entries_ = std::move(kept);
        target_ip_ = target_entries_.empty() ? "" : target_entries_.front().ip;
        target_mac_hint_ = target_entries_.empty() ? "" : target_entries_.front().mac_hint;
        ++config_generation_;
    }

    status.mode = (mode_ == "multi" || target_entries_.size() > 1) ? "multi" : "single";
    status.target_ip = target_ip_;
    status.target_ips.clear();
    status.target_stats.clear();
    for (const auto &entry : target_entries_) {
        status.target_ips.push_back(entry.ip);
        status.target_stats.push_back(entry.stats);
    }
}

ProberStatus ActiveProber::getStatus(bool scan_network) {
    ProberStatus status;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        status.enabled = enabled_;
        status.mode = (mode_ == "multi" || target_entries_.size() > 1) ? "multi" : "single";
        status.protocol = protocol_;
        status.target_ip = target_ip_;
        for (const auto &entry : target_entries_) {
            status.target_ips.push_back(entry.ip);
            status.target_stats.push_back(entry.stats);
        }
        status.interval_ms = interval_ms_;
        status.interface_name = interface_name_;
        status.packets_sent = packets_sent_;
        status.replies = replies_;
        status.timeouts = timeouts_;
        status.missed = missed_;
        status.actual_hz = actual_hz_;
        status.avg_rtt_ms = avg_rtt_ms_;
        status.active = enabled_ && is_running_;
    }

    const auto now = std::chrono::steady_clock::now();
    if (!scan_network) {
        std::vector<WifiCardInfo> c_cards;
        std::vector<ClientInfo> c_clients;
        bool hit_cache = false;
        {
            std::lock_guard<std::mutex> lock(scan_cache_mutex_);
            if (!cached_cards_.empty() &&
                std::chrono::duration_cast<std::chrono::milliseconds>(now - last_scan_time_).count() < 6000) {
                c_cards = cached_cards_;
                c_clients = cached_clients_;
                hit_cache = true;
            }
        }
        if (hit_cache) {
            status.cards = std::move(c_cards);
            status.clients = std::move(c_clients);
            pruneOfflineIdleTargets(status.cards, status.clients, status);
            return status;
        }
    }

    std::vector<WifiCardInfo> new_cards;
    std::vector<ClientInfo> new_clients;
    scanNetwork(new_cards, new_clients);

    {
        std::lock_guard<std::mutex> lock(scan_cache_mutex_);
        cached_cards_ = std::move(new_cards);
        cached_clients_ = std::move(new_clients);
        last_scan_time_ = now;
        status.cards = cached_cards_;
        status.clients = cached_clients_;
    }
    pruneOfflineIdleTargets(status.cards, status.clients, status);

    return status;
}

int ActiveProber::parseMaxStaPhymodeBw(const std::string &line) {
    if (line.find("[320]") != std::string::npos) return 4;
    if (line.find("[160]") != std::string::npos) return 3;
    if (line.find("[80]") != std::string::npos) return 2;
    if (line.find("[40]") != std::string::npos) return 1;
    if (line.find("[20]") != std::string::npos) return 0;
    return -1;
}

void ActiveProber::scanNetwork(std::vector<WifiCardInfo> &cards,
                               std::vector<ClientInfo> &clients) {
    cards.clear();
    clients.clear();

    std::unordered_map<std::string, std::pair<std::string, std::string>> dhcp_map; // lowercase mac -> {ip, hostname}
    std::unordered_set<std::string> seen_macs; // uppercase macs
    std::unordered_set<std::string> seen_ips;

    // 1. Đọc bảng cấp phát DHCP (/tmp/dhcp.leases trên OpenWrt)
    std::ifstream dhcp_leases("/tmp/dhcp.leases");
    if (!dhcp_leases.is_open()) {
        dhcp_leases.open("/var/lib/misc/dnsmasq.leases");
    }
    if (dhcp_leases.is_open()) {
        std::string line;
        while (std::getline(dhcp_leases, line)) {
            std::istringstream iss(line);
            std::string expiry, mac, ip, hostname;
            if (iss >> expiry >> mac >> ip >> hostname) {
                if (isValidMac(mac) && isValidIpv4(ip)) {
                    if (hostname == "*") {
                        hostname = "Client-" + ip.substr(ip.rfind('.') + 1);
                    }
                    dhcp_map[normalizeMacLower(mac)] = {ip, hostname};
                }
            }
        }
    }

    // 2. Đọc bảng ARP kernel (/proc/net/arp) bổ sung cho thiết bị IP tĩnh
    std::ifstream arp_file("/proc/net/arp");
    if (arp_file.is_open()) {
        std::string line;
        std::getline(arp_file, line); // bỏ header
        while (std::getline(arp_file, line)) {
            std::istringstream iss(line);
            std::string ip, hw_type, flags, mac, mask, dev;
            if (iss >> ip >> hw_type >> flags >> mac >> mask >> dev) {
                if (isValidMac(mac) && isValidIpv4(ip) && mac != "00:00:00:00:00:00") {
                    std::string norm = normalizeMacLower(mac);
                    if (dhcp_map.find(norm) == dhcp_map.end()) {
                        dhcp_map[norm] = {ip, "Client-" + ip.substr(ip.rfind('.') + 1)};
                    }
                }
            }
        }
    }

    // 3. Quét các Card Wi-Fi và Station kết nối qua hostapd_cli & hostapd ubus (Userspace AP daemon)
    // An toàn tuyệt đối: 100% userspace IPC qua Unix domain socket, KHÔNG truy vấn Netlink nl80211 vào driver ath12k,
    // KHÔNG chạm vào debugfs dentry nên TUYỆT ĐỐI không gây lock contention hay kernel panic.
    std::string cmd =
        "for h in $(ubus list 'hostapd.*' 2>/dev/null); do "
        "  dev=$(echo \"$h\" | sed 's/^hostapd\\.//'); "
        "  echo \"===AP:$dev===\"; "
        "  ubus -t 2 call \"$h\" get_status 2>/dev/null; "
        "  echo \"===STA:$dev===\"; "
        "  hostapd_cli -p /var/run/hostapd -i \"$dev\" all_sta 2>/dev/null; "
        "done";

    FILE *pipe = popen(cmd.c_str(), "r");
    if (pipe) {
        char buffer[1024];
        std::string cur_card;
        std::string cur_ssid = "Wi-Fi Network";
        std::string cur_band = "5GHz";
        int cur_max_bw = 2; // 80 MHz mặc định cho 5GHz
        std::string cur_width_str = "80 MHz";
        std::vector<int> cur_supp_bw = {0, 1, 2};
        bool in_clients_section = false;
        ClientInfo cur_client;

        int cur_ack_sig = 0;
        int cur_max_rssi = 0;
        int cur_min_rssi = 0;
        int cur_mgmt_sig = 0;

        auto flushCurrentClient = [&]() {
            if (!cur_client.mac.empty()) {
                std::string upper_mac = normalizeMacUpper(cur_client.mac);
                if (seen_macs.find(upper_mac) == seen_macs.end()) {
                    cur_client.mac = upper_mac;
                    cur_client.iface = cur_card;
                    cur_client.ssid = cur_ssid;
                    cur_client.band = cur_band;
                    cur_client.is_wireless = true;

                    // Ghép nối IP & Hostname từ bảng DHCP / ARP
                    std::string lower_mac = normalizeMacLower(upper_mac);
                    if (dhcp_map.find(lower_mac) != dhcp_map.end()) {
                        cur_client.ip = dhcp_map[lower_mac].first;
                        cur_client.hostname = dhcp_map[lower_mac].second;
                    } else {
                        cur_client.ip = "";
                        cur_client.hostname = "Wi-Fi Station";
                    }

                    // Xác định mức RSSI thực tế (dBm) chính xác nhất từ hostapd
                    // Ưu tiên cur_max_rssi từ anten thu tốt nhất (tránh suy hao do lệch phân cực anten)
                    int best_rssi = 0;
                    if (cur_max_rssi < 0) {
                        best_rssi = cur_max_rssi;
                    } else if (cur_ack_sig < 0 && cur_ack_sig > -100) {
                        best_rssi = cur_ack_sig;
                    } else if (cur_min_rssi < 0) {
                        best_rssi = cur_min_rssi;
                    } else if (cur_mgmt_sig < 0) {
                        best_rssi = cur_mgmt_sig;
                    }

                    if (best_rssi < 0) {
                        cur_client.signal_dbm = std::to_string(best_rssi) + " dBm";
                        cur_client.snr = std::to_string(std::max(1, 95 + best_rssi));
                    } else if (cur_client.signal_dbm.empty()) {
                        cur_client.signal_dbm = "Online";
                        cur_client.snr = "Online";
                    }

                    if (cur_client.bitrate.empty()) {
                        cur_client.bitrate = "Active";
                    }
                    if (cur_client.inactive_ms.empty()) {
                        cur_client.inactive_ms = "Active";
                    }

                    seen_macs.insert(upper_mac);
                    if (!cur_client.ip.empty()) {
                        seen_ips.insert(cur_client.ip);
                    }
                    clients.push_back(cur_client);
                }
            }
            cur_client = ClientInfo{};
            cur_ack_sig = 0;
            cur_max_rssi = 0;
            cur_min_rssi = 0;
            cur_mgmt_sig = 0;
        };

        auto flushCurrentCard = [&]() {
            flushCurrentClient();
            if (!cur_card.empty()) {
                WifiCardInfo card;
                card.iface = cur_card;
                card.ssid = cur_ssid;
                card.band = cur_band;
                card.max_bandwidth = cur_max_bw;
                card.width_str = cur_width_str;
                card.supported_bandwidths = cur_supp_bw;
                card.station_count = 0;
                for (const auto &c : clients) {
                    if (c.iface == cur_card) card.station_count++;
                }
                cards.push_back(card);
            }
        };

        while (std::fgets(buffer, sizeof(buffer), pipe) != nullptr) {
            std::string line(buffer);
            while (!line.empty() && (line.back() == '\n' || line.back() == '\r'))
                line.pop_back();

            if (line.rfind("===AP:", 0) == 0) {
                flushCurrentCard();
                in_clients_section = false;
                size_t end = line.rfind("===");
                if (end != std::string::npos && end > 6) {
                    cur_card = line.substr(6, end - 6);
                } else {
                    cur_card = "phy00.0-0";
                }
                cur_ssid = "Wi-Fi Network";
                if (cur_card.find(".1-") != std::string::npos || cur_card.find("2g") != std::string::npos) {
                    cur_band = "2.4GHz";
                    cur_max_bw = 0;
                    cur_width_str = "20 MHz";
                    cur_supp_bw = {0};
                } else {
                    cur_band = "5GHz";
                    cur_max_bw = 2;
                    cur_width_str = "80 MHz";
                    cur_supp_bw = {0, 1, 2};
                }
            } else if (line.rfind("===STA:", 0) == 0) {
                in_clients_section = true;
            } else if (!in_clients_section) {
                size_t ssid_pos = line.find("\"ssid\": \"");
                if (ssid_pos != std::string::npos) {
                    size_t start = ssid_pos + 9;
                    size_t end = line.find('\"', start);
                    if (end != std::string::npos) {
                        cur_ssid = line.substr(start, end - start);
                    }
                }
                size_t freq_pos = line.find("\"freq\": ");
                if (freq_pos != std::string::npos) {
                    try {
                        int freq = std::stoi(line.substr(freq_pos + 8));
                        if (freq >= 5925) {
                            cur_band = "6GHz";
                            cur_max_bw = 4;
                            cur_width_str = "320 MHz";
                            cur_supp_bw = {0, 1, 2, 3, 4};
                        } else if (freq >= 4900) {
                            cur_band = "5GHz";
                            cur_max_bw = 2;
                            cur_width_str = "80 MHz";
                            cur_supp_bw = {0, 1, 2};
                        } else {
                            cur_band = "2.4GHz";
                            cur_max_bw = 0;
                            cur_width_str = "20 MHz";
                            cur_supp_bw = {0};
                        }
                    } catch (...) {}
                }
            } else {
                if (isValidMac(line)) {
                    flushCurrentClient();
                    cur_client.mac = line;
                    cur_client.max_bandwidth = cur_max_bw;
                    cur_client.width_str = cur_width_str;
                    cur_client.supported_bandwidths = cur_supp_bw;
                    continue;
                }

                if (!cur_client.mac.empty()) {
                    if (line.rfind("flags=", 0) == 0) {
                        if (line.find("[EHT]") != std::string::npos) {
                            cur_client.max_bandwidth = cur_max_bw;
                            cur_client.width_str = cur_width_str;
                            cur_client.supported_bandwidths = cur_supp_bw;
                        } else if (line.find("[HE]") != std::string::npos) {
                            cur_client.max_bandwidth = cur_max_bw;
                            cur_client.width_str = cur_width_str;
                            cur_client.supported_bandwidths = cur_supp_bw;
                        } else if (line.find("[VHT]") != std::string::npos && cur_max_bw >= 2) {
                            cur_client.max_bandwidth = 2;
                            cur_client.width_str = "80 MHz";
                            cur_client.supported_bandwidths = {0, 1, 2};
                        } else if (line.find("[HT]") != std::string::npos && cur_client.max_bandwidth == 0) {
                            cur_client.max_bandwidth = (cur_band == "5GHz") ? 1 : 0;
                            cur_client.width_str = (cur_band == "5GHz") ? "40 MHz" : "20 MHz";
                            cur_client.supported_bandwidths = (cur_band == "5GHz") ? std::vector<int>{0, 1} : std::vector<int>{0};
                        }
                    } else if (line.rfind("max_STA_phymode=", 0) == 0) {
                        const int neg_bw = parseMaxStaPhymodeBw(line);
                        if (neg_bw >= 0) {
                            const int eff_bw = std::min(cur_max_bw, neg_bw);
                            static const char *const kWidths[] = {"20 MHz", "40 MHz", "80 MHz", "160 MHz", "320 MHz"};
                            cur_client.max_bandwidth = eff_bw;
                            cur_client.width_str = kWidths[std::clamp(eff_bw, 0, 4)];
                            cur_client.supported_bandwidths.clear();
                            for (int b = 0; b <= eff_bw; ++b) {
                                cur_client.supported_bandwidths.push_back(b);
                            }
                        }
                    } else if (line.rfind("last_ack_signal=", 0) == 0) {
                        try { cur_ack_sig = std::stoi(line.substr(16)); } catch (...) {}
                    } else if (line.rfind("max_rssi=", 0) == 0) {
                        try { cur_max_rssi = std::stoi(line.substr(9)); } catch (...) {}
                    } else if (line.rfind("min_rssi=", 0) == 0) {
                        try { cur_min_rssi = std::stoi(line.substr(9)); } catch (...) {}
                    } else if (line.rfind("mgmt_signal=", 0) == 0) {
                        try { cur_mgmt_sig = std::stoi(line.substr(12)); } catch (...) {}
                    } else if (line.rfind("inactive_msec=", 0) == 0) {
                        try {
                            uint64_t ms = std::stoull(line.substr(14));
                            cur_client.inactive_ms = (ms < 1000) ? "0 ms" : std::to_string(ms / 1000) + "s";
                        } catch (...) {}
                    } else if (line.rfind("tx_rate_info=", 0) == 0 && cur_client.bitrate.empty()) {
                        std::string raw = line.substr(13);
                        size_t sp = raw.find(' ');
                        std::string num_str = (sp != std::string::npos) ? raw.substr(0, sp) : raw;
                        try {
                            int r = std::stoi(num_str);
                            if (r > 0) {
                                float mbps = static_cast<float>(r) / 10.0f;
                                std::ostringstream oss;
                                oss << std::fixed << std::setprecision(1) << mbps << " MBit/s";
                                cur_client.bitrate = oss.str();
                            }
                        } catch (...) {}
                    } else if (line.rfind("maxphyrate=", 0) == 0 && cur_client.bitrate.empty()) {
                        try {
                            uint64_t kbps = std::stoull(line.substr(11));
                            if (kbps > 0) {
                                float mbps = static_cast<float>(kbps) / 1000.0f;
                                std::ostringstream oss;
                                oss << std::fixed << std::setprecision(1) << mbps << " MBit/s";
                                cur_client.bitrate = oss.str();
                            }
                        } catch (...) {}
                    }
                }
            }
        }
        flushCurrentCard();
        pclose(pipe);
    }

    // 4. Nếu không phát hiện card hoặc trạm nào từ hostapd (ví dụ khi khởi động hoặc chạy kiểm thử):
    // Giữ danh sách cards và clients rỗng, tuyệt đối KHÔNG tự ý giả lập trạm ma từ lease cũ
    // để tránh 100% tình trạng chọn nhầm thiết bị offline làm tê liệt thu thập CFR.
}

std::vector<ClientInfo> ActiveProber::scanClients() {
    std::vector<WifiCardInfo> dummy_cards;
    std::vector<ClientInfo> clients;
    scanNetwork(dummy_cards, clients);
    return clients;
}

std::vector<std::string> ActiveProber::getActiveTargets() {
    std::vector<std::string> targets;

    if (!target_ip_.empty() && target_ip_ != "auto") {
        targets.push_back(target_ip_);
        return targets;
    }

    // Tự động tìm thiết bị Wi-Fi có tín hiệu tốt nhất: CHỈ lấy từ cached_clients_
    std::vector<ClientInfo> clients;
    {
        std::lock_guard<std::mutex> lock(scan_cache_mutex_);
        clients = cached_clients_;
    }

    std::string best_ip;
    int best_score = -999;
    for (const auto &c : clients) {
        if (c.ip.empty() || c.ip == "127.0.0.1" || c.ip == "N/A") continue;
        if (!c.is_wireless) continue;

        int score = -100;
        if (!c.snr.empty() && c.snr != "—") {
            try {
                score = std::stoi(c.snr);
            } catch (...) {}
        } else if (!c.signal_dbm.empty() && c.signal_dbm != "—") {
            try {
                score = std::stoi(c.signal_dbm);
            } catch (...) {}
        }
        // Ưu tiên trạm 5GHz hoặc 6GHz vì hỗ trợ băng thông lớn và model cử chỉ
        if (c.band == "5GHz" || c.band == "6GHz" || c.iface.find(".0-") != std::string::npos || c.iface.find(".2-") != std::string::npos) {
            score += 50;
        }
        // Ưu tiên trạm vừa có hoạt động
        if (c.inactive_ms == "0 ms" || c.inactive_ms == "Active") {
            score += 20;
        }

        if (score > best_score || best_ip.empty()) {
            best_score = score;
            best_ip = c.ip;
        }
    }
    if (!best_ip.empty()) {
        targets.push_back(best_ip);
    }
    return targets;
}

bool ActiveProber::initSockets() {
    udp_fd_ = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0);
    if (udp_fd_ >= 0) {
        int broadcast = 1;
        setsockopt(udp_fd_, SOL_SOCKET, SO_BROADCAST, &broadcast, sizeof(broadcast));
    }

#ifdef __linux__
    // 1. Khởi tạo ICMP Raw Socket (IPPROTO_ICMP) để gửi ICMP Echo Request (Ping chuẩn)
    icmp_is_dgram_ = false;
    icmp_fd_ = socket(AF_INET, SOCK_RAW | SOCK_NONBLOCK, IPPROTO_ICMP);
    if (icmp_fd_ < 0) {
        // Fallback thử SOCK_DGRAM IPPROTO_ICMP
        icmp_fd_ = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, IPPROTO_ICMP);
        if (icmp_fd_ >= 0) {
            icmp_is_dgram_ = true;
        }
    }
    if (icmp_fd_ >= 0) {
        int rcv_buf = 262144;
        setsockopt(icmp_fd_, SOL_SOCKET, SO_RCVBUF, &rcv_buf, sizeof(rcv_buf));
        struct timeval snd_tv{};
        snd_tv.tv_sec = 0;
        snd_tv.tv_usec = 20000; // 20ms timeout
        setsockopt(icmp_fd_, SOL_SOCKET, SO_SNDTIMEO, (const char *)&snd_tv, sizeof(snd_tv));
    } else {
        std::cerr << "[Prober] ICMP raw socket not available: " << std::strerror(errno) << '\n';
    }

    // 2. Khởi tạo Raw ARP Socket có cờ NONBLOCK và timeout chống nghẽn Send-Q
    raw_arp_fd_ = socket(AF_PACKET, SOCK_RAW | SOCK_NONBLOCK, htons(ETH_P_ARP));
    if (raw_arp_fd_ >= 0) {
        struct timeval snd_tv{};
        snd_tv.tv_sec = 0;
        snd_tv.tv_usec = 20000;
        setsockopt(raw_arp_fd_, SOL_SOCKET, SO_SNDTIMEO, (const char *)&snd_tv, sizeof(snd_tv));

        struct ifreq ifr {};
        std::strncpy(ifr.ifr_name, interface_name_.c_str(), IFNAMSIZ - 1);
        if (ioctl(raw_arp_fd_, SIOCGIFINDEX, &ifr) == 0) {
            ifindex_ = ifr.ifr_ifindex;
        } else {
            std::cerr << "[Prober] Cannot get ifindex for " << interface_name_
                      << ": " << std::strerror(errno) << '\n';
        }
        if (ioctl(raw_arp_fd_, SIOCGIFHWADDR, &ifr) == 0) {
            std::memcpy(src_mac_, ifr.ifr_hwaddr.sa_data, 6);
        }
        if (ioctl(raw_arp_fd_, SIOCGIFADDR, &ifr) == 0) {
            src_ip_ = reinterpret_cast<sockaddr_in *>(&ifr.ifr_addr)->sin_addr.s_addr;
        }
    } else {
        std::cerr << "[Prober] Raw ARP socket not available: "
                  << std::strerror(errno) << ", using UDP/ICMP probing\n";
    }
#endif

    return (icmp_fd_ >= 0 || udp_fd_ >= 0 || raw_arp_fd_ >= 0);
}

void ActiveProber::closeSockets() {
    if (icmp_fd_ >= 0) {
        close(icmp_fd_);
        icmp_fd_ = -1;
    }
    if (udp_fd_ >= 0) {
        close(udp_fd_);
        udp_fd_ = -1;
    }
    if (raw_arp_fd_ >= 0) {
        close(raw_arp_fd_);
        raw_arp_fd_ = -1;
    }
}

bool ActiveProber::sendIcmpProbe(const std::string &ip, uint16_t *out_seq) {
    if (icmp_fd_ < 0 || ip.empty())
        return false;

    sockaddr_in target{};
    target.sin_family = AF_INET;
    if (inet_pton(AF_INET, ip.c_str(), &target.sin_addr) <= 0)
        return false;

    const uint16_t seq = ++icmp_seq_;
    IcmpEchoPacket packet{};
    packet.type = 8; // ICMP_ECHO
    packet.code = 0;
    packet.id = htons(static_cast<uint16_t>(getpid() & 0xFFFF));
    packet.sequence = htons(seq);
    std::memcpy(packet.payload, "EDGECSI_M5R_WAKE", 16);
    packet.checksum = 0;
    packet.checksum = calculateIcmpChecksum(&packet, sizeof(packet));

    ssize_t sent = sendto(icmp_fd_, &packet, sizeof(packet), 0,
                          reinterpret_cast<sockaddr *>(&target), sizeof(target));
    if (sent > 0) {
        if (out_seq) *out_seq = seq;
        return true;
    }
    return false;
}

int ActiveProber::computeEffectiveIntervalMs(int base_interval_ms, uint32_t backoff_level) {
    const int base = std::max(1, std::min(base_interval_ms, 2000));
    switch (backoff_level) {
    case 0:
        return base;
    case 1:
        return std::max(base, std::min(2000, std::max(base * 4, 100)));
    case 2:
        return std::max(base, std::min(2000, std::max(base * 10, 200)));
    case 3:
        return std::max(base, std::min(2000, std::max(base * 25, 500)));
    default:
        return std::max(base, std::min(2000, std::max(base * 50, 1000)));
    }
}

uint32_t ActiveProber::nextBackoffLevel(uint32_t cur_level, uint32_t consecutive_timeouts,
                                        uint64_t now_ns, uint64_t backoff_updated_ns) {
    constexpr uint64_t kLevel1DwellNs = 500000000ULL;
    constexpr uint64_t kLevelDwellNs = 1000000000ULL;
    if (cur_level == 0) {
        return (consecutive_timeouts >= 6) ? 1U : 0U;
    }
    if (cur_level == 1) {
        if (consecutive_timeouts >= 12 && now_ns >= backoff_updated_ns &&
            (now_ns - backoff_updated_ns) >= kLevel1DwellNs) {
            return 2U;
        }
        return 1U;
    }
    if (cur_level == 2) {
        if (consecutive_timeouts >= 24 && now_ns >= backoff_updated_ns &&
            (now_ns - backoff_updated_ns) >= kLevelDwellNs) {
            return 3U;
        }
        return 2U;
    }
    if (cur_level == 3) {
        if (consecutive_timeouts >= 40 && now_ns >= backoff_updated_ns &&
            (now_ns - backoff_updated_ns) >= kLevelDwellNs) {
            return 4U;
        }
        return 3U;
    }
    return cur_level;
}

bool ActiveProber::isAliveByCsiOrArpLocked(const TargetEntry &te, uint64_t now_ns) {
    const bool csi_alive = (te.last_csi_ns > 0 && now_ns >= te.last_csi_ns &&
                            (now_ns - te.last_csi_ns) <= kCsiAliveWindowNs);
    const bool arp_alive = (te.last_arp_reply_ns > 0 && now_ns >= te.last_arp_reply_ns &&
                            (now_ns - te.last_arp_reply_ns) <= kArpAliveWindowNs);
    return csi_alive || arp_alive;
}

void ActiveProber::notifyCsiActivity(const std::string &mac, const std::string &ip, uint64_t now_ns) {
    const uint64_t ts = (now_ns == 0) ? monotonicNs() : now_ns;
    const std::string mac_upper = normalizeMacUpper(mac);
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto &te : target_entries_) {
        const bool match_mac = !mac_upper.empty() && normalizeMacUpper(te.mac_hint) == mac_upper;
        const bool match_ip = !ip.empty() && te.ip == ip;
        if (match_mac || match_ip) {
            te.last_csi_ns = ts;
            if (te.stats.backoff_level > 0) {
                DriverAuditLogger::instance().log(
                    "PROBER", "BACKOFF_RECOVER", te.ip,
                    "prev_level=" + std::to_string(te.stats.backoff_level) +
                        " consec_timeouts=" + std::to_string(te.stats.consecutive_timeouts) +
                        " via=csi_alive");
                te.stats.backoff_level = 0;
                te.stats.effective_interval_ms = interval_ms_;
                te.next_probe_ns = 0;
                te.backoff_updated_ns = 0;
            }
        }
    }
}

void ActiveProber::recordArpReplyLocked(const std::string &ip, const std::string &mac, uint64_t now_ns) {
    const std::string mac_upper = normalizeMacUpper(mac);
    for (auto &te : target_entries_) {
        const bool match_ip = !ip.empty() && te.ip == ip;
        const bool match_mac = !mac_upper.empty() && normalizeMacUpper(te.mac_hint) == mac_upper;
        if (match_ip || match_mac) {
            te.last_arp_reply_ns = now_ns;
            if (te.stats.backoff_level > 0) {
                DriverAuditLogger::instance().log(
                    "PROBER", "BACKOFF_RECOVER", te.ip,
                    "prev_level=" + std::to_string(te.stats.backoff_level) +
                        " consec_timeouts=" + std::to_string(te.stats.consecutive_timeouts) +
                        " via=arp_reply");
                te.stats.backoff_level = 0;
                te.stats.effective_interval_ms = interval_ms_;
                te.next_probe_ns = 0;
                te.backoff_updated_ns = 0;
            }
        }
    }
}

void ActiveProber::recordTimeoutLocked(const std::string &ip, uint64_t now_ns) {
    ++timeouts_;
    for (auto &te : target_entries_) {
        if (te.ip == ip) {
            ++te.stats.timeouts;
            ++te.stats.consecutive_timeouts;
            if (isAliveByCsiOrArpLocked(te, now_ns)) {
                // Thiết bị vẫn phát CSI / trả ARP bình thường -> không hạ nhịp kích thích xuống 1 Hz
                if (te.stats.backoff_level > 0) {
                    DriverAuditLogger::instance().log(
                        "PROBER", "BACKOFF_RECOVER", te.ip,
                        "prev_level=" + std::to_string(te.stats.backoff_level) +
                            " consec_timeouts=" + std::to_string(te.stats.consecutive_timeouts) +
                            " via=csi_or_arp_alive");
                    te.stats.backoff_level = 0;
                    te.stats.effective_interval_ms = interval_ms_;
                    te.next_probe_ns = 0;
                    te.backoff_updated_ns = 0;
                }
                break;
            }
            const uint32_t next_lvl = nextBackoffLevel(
                te.stats.backoff_level, te.stats.consecutive_timeouts, now_ns, te.backoff_updated_ns);
            if (next_lvl != te.stats.backoff_level) {
                const char *action = (te.stats.backoff_level == 0) ? "BACKOFF_ENTER" : "BACKOFF_STEP";
                te.stats.backoff_level = next_lvl;
                te.backoff_updated_ns = now_ns;
                te.stats.effective_interval_ms = computeEffectiveIntervalMs(interval_ms_, next_lvl);
                const uint64_t next_ns =
                    now_ns + static_cast<uint64_t>(te.stats.effective_interval_ms) * 1000000ULL;
                if (next_ns > te.next_probe_ns) {
                    te.next_probe_ns = next_ns;
                }
                DriverAuditLogger::instance().log(
                    "PROBER", action, te.ip,
                    "level=" + std::to_string(next_lvl) +
                        " interval_ms=" + std::to_string(te.stats.effective_interval_ms) +
                        " consec_timeouts=" + std::to_string(te.stats.consecutive_timeouts));
            }
            break;
        }
    }
}

void ActiveProber::recordReplyLocked(const std::string &ip, double rtt_ms, uint64_t now_ns) {
    ++replies_;
    avg_rtt_ms_ = (avg_rtt_ms_ <= 0.0) ? rtt_ms : (0.85 * avg_rtt_ms_ + 0.15 * rtt_ms);
    for (auto &te : target_entries_) {
        if (te.ip == ip) {
            ++te.stats.replies;
            te.stats.avg_rtt_ms = (te.stats.avg_rtt_ms <= 0.0)
                ? rtt_ms
                : (0.85 * te.stats.avg_rtt_ms + 0.15 * rtt_ms);
            te.last_reply_ns = now_ns;
            if (te.stats.backoff_level > 0) {
                DriverAuditLogger::instance().log(
                    "PROBER", "BACKOFF_RECOVER", te.ip,
                    "prev_level=" + std::to_string(te.stats.backoff_level) +
                        " consec_timeouts=" + std::to_string(te.stats.consecutive_timeouts) +
                        " rtt_ms=" + std::to_string(rtt_ms));
            }
            te.stats.consecutive_timeouts = 0;
            te.stats.backoff_level = 0;
            te.stats.effective_interval_ms = interval_ms_;
            te.next_probe_ns = 0;
            te.backoff_updated_ns = 0;
            break;
        }
    }
}

void ActiveProber::drainIcmpReplies(uint64_t now_ns) {
    if (icmp_fd_ < 0) return;
    uint8_t buf[512];
    const uint16_t my_id = static_cast<uint16_t>(getpid() & 0xFFFF);

    while (true) {
        sockaddr_in src{};
        socklen_t slen = sizeof(src);
        const ssize_t n = recvfrom(icmp_fd_, buf, sizeof(buf), MSG_DONTWAIT,
                                   reinterpret_cast<sockaddr *>(&src), &slen);
        if (n <= 0) break;

        size_t offset = 0;
        if (!icmp_is_dgram_) {
            if (n < 28) continue;
            const size_t ihl = static_cast<size_t>(buf[0] & 0x0Fu) * 4u;
            if (ihl < 20 || static_cast<size_t>(n) < ihl + 8) continue;
            offset = ihl;
        } else if (n < 8) {
            continue;
        }

        const uint8_t *icmp = buf + offset;
        if (icmp[0] != 0) continue; // 0 = ICMP_ECHOREPLY

        const uint16_t id = (static_cast<uint16_t>(icmp[4]) << 8) | static_cast<uint16_t>(icmp[5]);
        if (!icmp_is_dgram_ && id != my_id) continue;

        const uint16_t seq = (static_cast<uint16_t>(icmp[6]) << 8) | static_cast<uint16_t>(icmp[7]);
        if (static_cast<size_t>(n) >= offset + 24 &&
            std::memcmp(icmp + 8, "EDGECSI_M5R_WAKE", 16) != 0) {
            continue;
        }

        std::lock_guard<std::mutex> lock(mutex_);
        for (size_t i = 0; i < pending_pings_.size(); ++i) {
            if (pending_pings_[i].seq == seq) {
                const double rtt_ms = (now_ns > pending_pings_[i].sent_ns)
                    ? static_cast<double>(now_ns - pending_pings_[i].sent_ns) * 1.0e-6
                    : 0.0;
                const std::string reply_ip = pending_pings_[i].target_ip;
                pending_pings_.erase(pending_pings_.begin() + static_cast<std::ptrdiff_t>(i));
                recordReplyLocked(reply_ip, rtt_ms, now_ns);
                break;
            }
        }
    }
}

void ActiveProber::drainArpReplies(uint64_t now_ns) {
#ifdef __linux__
    if (raw_arp_fd_ < 0) return;
    uint8_t buf[128];
    while (true) {
        sockaddr_ll src{};
        socklen_t slen = sizeof(src);
        const ssize_t n = recvfrom(raw_arp_fd_, buf, sizeof(buf), MSG_DONTWAIT,
                                   reinterpret_cast<sockaddr *>(&src), &slen);
        if (n <= 0) break;
        if (static_cast<size_t>(n) < sizeof(ArpPacket)) continue;
        if (ifindex_ > 0 && src.sll_ifindex != 0 && src.sll_ifindex != ifindex_) continue;

        ArpPacket pkt{};
        std::memcpy(&pkt, buf, sizeof(ArpPacket));
        if (ntohs(pkt.ethertype) != ETH_P_ARP ||
            ntohs(pkt.hw_type) != 1 ||
            ntohs(pkt.proto_type) != ETH_P_IP ||
            pkt.hw_size != 6 || pkt.proto_size != 4 ||
            ntohs(pkt.opcode) != ARPOP_REPLY) {
            continue;
        }
        char ip_buf[INET_ADDRSTRLEN]{};
        if (!inet_ntop(AF_INET, &pkt.sender_ip, ip_buf, sizeof(ip_buf))) continue;
        char mac_buf[18]{};
        std::snprintf(mac_buf, sizeof(mac_buf), "%02X:%02X:%02X:%02X:%02X:%02X",
                      pkt.sender_mac[0], pkt.sender_mac[1], pkt.sender_mac[2],
                      pkt.sender_mac[3], pkt.sender_mac[4], pkt.sender_mac[5]);
        std::lock_guard<std::mutex> lock(mutex_);
        recordArpReplyLocked(ip_buf, mac_buf, now_ns);
    }
#else
    (void)now_ns;
#endif
}

void ActiveProber::expireTimeouts(uint64_t now_ns) {
    std::lock_guard<std::mutex> lock(mutex_);
    size_t keep = 0;
    for (size_t i = 0; i < pending_pings_.size(); ++i) {
        if (now_ns > pending_pings_[i].sent_ns &&
            (now_ns - pending_pings_[i].sent_ns) > kIcmpTimeoutNs) {
            recordTimeoutLocked(pending_pings_[i].target_ip, now_ns);
        } else {
            pending_pings_[keep++] = pending_pings_[i];
        }
    }
    pending_pings_.resize(keep);
}

bool ActiveProber::sendUdpProbe(const std::string &ip) {
    if (udp_fd_ < 0 || ip.empty())
        return false;

    sockaddr_in target{};
    target.sin_family = AF_INET;
    target.sin_port = htons(9999);
    if (inet_pton(AF_INET, ip.c_str(), &target.sin_addr) <= 0)
        return false;

    static char payload[512];
    static bool payload_init = false;
    if (!payload_init) {
        std::memset(payload, 'X', sizeof(payload));
        std::memcpy(payload, "CSI_PING_PROBE_RATE_WAKEUP", 26);
        payload_init = true;
    }
    ssize_t sent = sendto(udp_fd_, payload, sizeof(payload), 0,
                          reinterpret_cast<sockaddr *>(&target), sizeof(target));
    return (sent > 0);
}

std::string ActiveProber::findMacForIp(const std::string &ip) {
    if (ip.empty())
        return "";

    // 1. Tìm trong cached_clients_
    {
        std::lock_guard<std::mutex> lock(scan_cache_mutex_);
        for (const auto &c : cached_clients_) {
            if (c.ip == ip && !c.mac.empty()) {
                return c.mac;
            }
        }
    }

    // 2. Tra cứu từ /proc/net/arp
    std::ifstream arp_file("/proc/net/arp");
    if (arp_file.is_open()) {
        std::string line;
        std::getline(arp_file, line); // Bỏ qua dòng tiêu đề
        while (std::getline(arp_file, line)) {
            std::istringstream iss(line);
            std::string entry_ip, hw_type, flags, mac;
            if (iss >> entry_ip >> hw_type >> flags >> mac) {
                if (entry_ip == ip && isValidMac(mac)) {
                    return mac;
                }
            }
        }
    }
    return "";
}

std::string ActiveProber::findIpForMac(const std::string &mac) {
    if (mac.empty())
        return "";
    const std::string lower = normalizeMacLower(mac);
    const std::string upper = normalizeMacUpper(mac);

    // 1. Tìm trong cached_clients_
    {
        std::lock_guard<std::mutex> lock(scan_cache_mutex_);
        for (const auto &c : cached_clients_) {
            if ((c.mac == upper || c.mac == lower) && !c.ip.empty() && c.ip != "N/A") {
                return c.ip;
            }
        }
    }

    // 2. Tra cứu từ /proc/net/arp
    std::ifstream arp_file("/proc/net/arp");
    if (arp_file.is_open()) {
        std::string line;
        std::getline(arp_file, line);
        while (std::getline(arp_file, line)) {
            std::istringstream iss(line);
            std::string entry_ip, hw_type, flags, entry_mac;
            if (iss >> entry_ip >> hw_type >> flags >> entry_mac) {
                if ((normalizeMacLower(entry_mac) == lower) && isValidIpv4(entry_ip)) {
                    return entry_ip;
                }
            }
        }
    }

    // 3. Tra cứu từ /tmp/dhcp.leases
    std::ifstream dhcp_leases("/tmp/dhcp.leases");
    if (!dhcp_leases.is_open()) {
        dhcp_leases.open("/var/lib/misc/dnsmasq.leases");
    }
    if (dhcp_leases.is_open()) {
        std::string line;
        while (std::getline(dhcp_leases, line)) {
            std::istringstream iss(line);
            std::string expiry, entry_mac, entry_ip;
            if (iss >> expiry >> entry_mac >> entry_ip) {
                if (normalizeMacLower(entry_mac) == lower && isValidIpv4(entry_ip)) {
                    return entry_ip;
                }
            }
        }
    }

    return "";
}

bool ActiveProber::sendArpProbe(const std::string &ip, const std::string &hint_mac) {
#ifdef __linux__
    if (raw_arp_fd_ < 0 || ifindex_ <= 0 || ip.empty())
        return false;

    uint32_t target_ip = 0;
    if (inet_pton(AF_INET, ip.c_str(), &target_ip) <= 0)
        return false;

    std::string mac_str = hint_mac;
    if (mac_str.empty()) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!target_mac_hint_.empty() && (target_ip_ == ip || target_ip_.empty())) {
            mac_str = target_mac_hint_;
        }
    }
    if (mac_str.empty()) {
        mac_str = findMacForIp(ip);
    }

    uint8_t dst_mac[6];
    bool is_unicast = false;
    if (!mac_str.empty()) {
        unsigned int b[6];
        if (std::sscanf(mac_str.c_str(), "%x:%x:%x:%x:%x:%x",
                        &b[0], &b[1], &b[2], &b[3], &b[4], &b[5]) == 6) {
            for (int i = 0; i < 6; ++i) {
                dst_mac[i] = static_cast<uint8_t>(b[i]);
            }
            is_unicast = true;
        }
    }
    if (!is_unicast) {
        std::memset(dst_mac, 0xFF, 6);
    }

    ArpPacket packet{};
    std::memcpy(packet.dst_mac, dst_mac, 6);
    std::memcpy(packet.src_mac, src_mac_, 6);
    packet.ethertype = htons(ETH_P_ARP);

    packet.hw_type = htons(1);           // Ethernet
    packet.proto_type = htons(ETH_P_IP); // IPv4
    packet.hw_size = 6;
    packet.proto_size = 4;
    packet.opcode = htons(ARPOP_REQUEST);
    std::memcpy(packet.sender_mac, src_mac_, 6);
    packet.sender_ip = src_ip_;
    if (is_unicast) {
        std::memcpy(packet.target_mac, dst_mac, 6);
    } else {
        std::memset(packet.target_mac, 0x00, 6);
    }
    packet.target_ip = target_ip;

    sockaddr_ll sll{};
    sll.sll_family = AF_PACKET;
    sll.sll_ifindex = ifindex_;
    sll.sll_protocol = htons(ETH_P_ARP);
    sll.sll_halen = 6;
    std::memcpy(sll.sll_addr, dst_mac, 6);

    ssize_t sent = sendto(raw_arp_fd_, &packet, sizeof(packet), 0,
                          reinterpret_cast<sockaddr *>(&sll), sizeof(sll));
    return (sent > 0);
#else
    (void)ip;
    (void)hint_mac;
    return false;
#endif
}

void ActiveProber::run() {
    initSockets();

    uint64_t last_gen = 0;
    bool have_schedule = false;
    uint64_t next_tick_ns = 0;
    uint64_t rate_window_start_ns = monotonicNs();
    uint64_t rate_window_sent = 0;
    uint32_t probe_cycle = 0;

    while (is_running_) {
        std::vector<std::pair<std::string, std::string>> targets;
        int interval = 50;
        bool should_probe = false;
        std::string protocol = "mixed";
        uint64_t cur_gen = 0;

        {
            std::unique_lock<std::mutex> lock(mutex_);
            if (!enabled_ || interval_ms_ <= 0) {
                have_schedule = false;
                cv_.wait(lock, [this] {
                    return !is_running_ || (enabled_ && interval_ms_ > 0);
                });
                if (!is_running_)
                    break;
            }

            for (const auto &entry : target_entries_) {
                targets.emplace_back(entry.ip, entry.mac_hint);
            }
            if (targets.empty()) {
                lock.unlock();
                auto fallback_ips = getActiveTargets();
                for (const auto &fip : fallback_ips) {
                    targets.emplace_back(fip, findMacForIp(fip));
                }
                lock.lock();
            }
            protocol = protocol_;
            cur_gen = config_generation_;
            interval = std::max(1, std::min(interval_ms_, 2000));
            should_probe = enabled_ && !targets.empty();
        }

        const uint64_t now_ns = monotonicNs();
        drainIcmpReplies(now_ns);
        drainArpReplies(now_ns);
        expireTimeouts(now_ns);

        const size_t num_targets = std::max<size_t>(1, targets.size());
        int step_ms = interval;
        int cur_warmup = warmup_counter_.load();
        if (cur_warmup > 0) {
            // Fast pre-warm đánh thức nhanh điện thoại PSM trước khi vào nhịp chuẩn
            step_ms = std::min(step_ms, 5);
            warmup_counter_.fetch_sub(1);
        }
        // Khi >= 2 TX: chia xen kẽ theo nanosecond (sàn an toàn 1.5 ms/slot) để tránh chia nguyên ms làm tăng gấp bội tần số ping
        const uint64_t step_ns = (num_targets > 1)
            ? std::max<uint64_t>(1500000ULL,
                                 (static_cast<uint64_t>(step_ms) * 1000000ULL) / num_targets)
            : (static_cast<uint64_t>(step_ms) * 1000000ULL);

        if (!have_schedule || cur_gen != last_gen) {
            last_gen = cur_gen;
            next_tick_ns = now_ns + step_ns;
            rate_window_start_ns = now_ns;
            rate_window_sent = 0;
            have_schedule = true;
        }

        if (should_probe) {
            ++probe_cycle;
            const size_t tidx = probe_cycle % targets.size();
            const std::string &target_ip = targets[tidx].first;
            const std::string &hint_mac = targets[tidx].second;
            const uint32_t per_tx_cycle = static_cast<uint32_t>(probe_cycle / targets.size());

            bool allow_probe = true;
            uint32_t target_backoff_level = 0;
            bool allow_arp_when_backed_off = false;
            bool allow_icmp_this_tick = true;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                for (auto &te : target_entries_) {
                    if (te.ip == target_ip) {
                        target_backoff_level = te.stats.backoff_level;
                        const bool alive_l2_csi = isAliveByCsiOrArpLocked(te, now_ns);
                        if (target_backoff_level > 0) {
                            if (now_ns < te.next_probe_ns) {
                                allow_probe = false;
                            } else {
                                const int eff_ms = (te.stats.effective_interval_ms > 0)
                                    ? te.stats.effective_interval_ms
                                    : computeEffectiveIntervalMs(interval, target_backoff_level);
                                te.next_probe_ns = now_ns + static_cast<uint64_t>(eff_ms) * 1000000ULL;
                                allow_arp_when_backed_off =
                                    (te.last_arp_ns == 0 || (now_ns - te.last_arp_ns) >= 1000000000ULL);
                                if (allow_arp_when_backed_off && protocol == "mixed") {
                                    te.last_arp_ns = now_ns;
                                }
                            }
                        } else if (protocol == "mixed" && alive_l2_csi && te.stats.consecutive_timeouts >= 6) {
                            // STA chặn/chậm ICMP nhưng vẫn sống qua CSI/ARP -> kiểm tra lại ICMP mỗi 500 ms, nhường nhịp chính cho ARP/UDP
                            if (te.last_icmp_keepalive_ns > 0 && now_ns >= te.last_icmp_keepalive_ns &&
                                (now_ns - te.last_icmp_keepalive_ns) < 500000000ULL) {
                                allow_icmp_this_tick = false;
                            } else {
                                te.last_icmp_keepalive_ns = now_ns;
                            }
                        }
                        break;
                    }
                }
            }

            if (allow_probe) {
                bool sent = false;
                uint16_t icmp_seq = 0;
                if (icmp_fd_ >= 0 && allow_icmp_this_tick) {
                    sent = sendIcmpProbe(target_ip, &icmp_seq);
                    if (sent) {
                        std::lock_guard<std::mutex> lock(mutex_);
                        pending_pings_.push_back({icmp_seq, target_ip, now_ns});
                        if (pending_pings_.size() > 2048) {
                            const std::string dropped_ip = pending_pings_.front().target_ip;
                            pending_pings_.erase(pending_pings_.begin());
                            recordTimeoutLocked(dropped_ip, now_ns);
                        }
                    }
                }

                // Chế độ mixed (Demo) hoặc pha Pre-warm: tắt UDP 512B và giảm nhịp ARP về <= 1 Hz khi STA đang backoff
                if (protocol == "mixed" || (cur_warmup > 0 && target_backoff_level == 0)) {
                    const uint32_t arp_mod = std::max<uint32_t>(1U, static_cast<uint32_t>(
                        (num_targets > 1 ? 200 : 500) / std::max(1, step_ms)));
                    const bool want_arp = (target_backoff_level == 0)
                        ? (!sent || (per_tx_cycle % arp_mod == 0))
                        : (!sent || allow_arp_when_backed_off);
                    if (want_arp && sendArpProbe(target_ip, hint_mac)) {
                        sent = true;
                    }
                    if (target_backoff_level == 0 && udp_fd_ >= 0 &&
                        (!sent || (per_tx_cycle % (arp_mod * 2) == 0))) {
                        if (sendUdpProbe(target_ip)) {
                            sent = true;
                        }
                    }
                }

                if (sent) {
                    ++rate_window_sent;
                    std::lock_guard<std::mutex> lock(mutex_);
                    ++packets_sent_;
                    for (auto &te : target_entries_) {
                        if (te.ip == target_ip) {
                            ++te.stats.packets_sent;
                            ++te.rate_window_sent;
                            break;
                        }
                    }
                }
            }

            const uint64_t elapsed_ns = (now_ns > rate_window_start_ns) ? (now_ns - rate_window_start_ns) : 0;
            if (elapsed_ns >= 1000000000ULL) {
                const double inv_s = 1.0e9 / static_cast<double>(elapsed_ns);
                std::lock_guard<std::mutex> lock(mutex_);
                actual_hz_ = static_cast<double>(rate_window_sent) * inv_s;
                for (auto &te : target_entries_) {
                    te.stats.actual_hz = static_cast<double>(te.rate_window_sent) * inv_s;
                    te.rate_window_sent = 0;
                }
                rate_window_start_ns = now_ns;
                rate_window_sent = 0;
            }
        }

        drainIcmpReplies(monotonicNs());
        drainArpReplies(monotonicNs());

        // Lập lịch mốc tuyệt đối TIMER_ABSTIME chống trôi nhịp
        next_tick_ns += step_ns;
        const uint64_t after_work_ns = monotonicNs();
        if (after_work_ns > next_tick_ns + step_ns) {
            const uint64_t late_ticks = (after_work_ns - next_tick_ns) / step_ns;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                missed_ += late_ticks;
            }
            next_tick_ns = after_work_ns + step_ns;
        }

#ifdef __linux__
        while (is_running_) {
            const uint64_t cur_ns = monotonicNs();
            if (cur_ns >= next_tick_ns) break;
            if (!enabled_ || config_generation_ != cur_gen) break;
            const uint64_t target_ns = std::min<uint64_t>(next_tick_ns, cur_ns + 20000000ULL);
            struct timespec req {};
            req.tv_sec = static_cast<time_t>(target_ns / 1000000000ULL);
            req.tv_nsec = static_cast<long>(target_ns % 1000000000ULL);
            clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &req, nullptr);
        }
#else
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait_until(
            lock,
            std::chrono::steady_clock::time_point(std::chrono::nanoseconds(next_tick_ns)),
            [this, cur_gen] { return !is_running_ || !enabled_ || config_generation_ != cur_gen; });
#endif
    }

    closeSockets();
}
