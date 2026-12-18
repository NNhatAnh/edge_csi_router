#ifndef PROBER_HPP
#define PROBER_HPP

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

struct WifiCardInfo {
    std::string iface;        // Ví dụ: phy00.0-0
    std::string ssid;         // Ví dụ: 10. VNPT Wifi 8 5GHz
    std::string band;         // Ví dụ: 5GHz hoặc 2.4GHz
    int station_count = 0;
    int max_bandwidth = 0;    // 0: 20MHz, 1: 40MHz, 2: 80MHz, 3: 160MHz, 4: 320MHz
    std::string width_str = "20 MHz";
    std::vector<int> supported_bandwidths = {0};
};

struct ClientInfo {
    std::string ip;
    std::string mac;          // Chuẩn hóa chữ hoa (ví dụ: 6E:CD:00:06:8F:2C)
    std::string hostname;     // Tên thiết bị (ví dụ: realme-6i)
    std::string iface;        // phy00.1-0
    std::string ssid;         // Tên mạng Wi-Fi (SSID)
    std::string band;         // 5GHz hoặc 2.4GHz
    std::string signal_dbm;   // -99 dBm
    std::string snr;          // 99
    std::string bitrate;      // 96.3 MBit/s
    std::string inactive_ms;  // 180 ms
    bool is_wireless = true;
    int max_bandwidth = 0;
    std::string width_str = "20 MHz";
    std::vector<int> supported_bandwidths = {0};
};

struct TargetProbeStats {
    std::string ip;
    std::string mac;
    uint64_t packets_sent = 0;
    uint64_t replies = 0;
    uint64_t timeouts = 0;
    double actual_hz = 0.0;
    double avg_rtt_ms = 0.0;
    uint32_t consecutive_timeouts = 0;
    uint32_t backoff_level = 0;
    int effective_interval_ms = 0;
};

struct ProberStatus {
    bool enabled = false;
    std::string mode = "single"; // "single" | "multi"
    std::string protocol = "mixed"; // "mixed" (ICMP+ARP+UDP) | "icmp"
    std::string target_ip;
    std::vector<std::string> target_ips; // Tương thích ngược JSON
    std::vector<TargetProbeStats> target_stats;
    int interval_ms = 50;
    std::string interface_name;
    uint64_t packets_sent = 0;
    uint64_t replies = 0;
    uint64_t timeouts = 0;
    uint64_t missed = 0;
    double actual_hz = 0.0;
    double avg_rtt_ms = 0.0;
    bool active = false;
    std::vector<WifiCardInfo> cards;
    std::vector<ClientInfo> clients;

    std::string toStimulusJson() const;
};

class ActiveProber {
  public:
    ActiveProber(std::string interface_name = "br-lan");
    ~ActiveProber();

    bool start();
    void stop();
    void setEnabled(bool enabled);
    bool isEnabled() const { return enabled_; }

    void setConfig(bool enabled, const std::string &target_ip, int interval_ms,
                   const std::string &target_mac_hint = "",
                   const std::string &protocol = "");
    void setConfig(bool enabled, const std::string &mode,
                   const std::vector<std::string> &target_ips, int interval_ms,
                   const std::string &target_mac_hint = "",
                   const std::string &protocol = "");
    void setMultiConfig(bool enabled,
                        const std::vector<std::pair<std::string, std::string>> &ip_mac_targets,
                        int interval_ms, const std::string &protocol = "");
    void resetStats();
    void triggerBurst(const std::string &ip, const std::string &target_mac_hint = "", int count = 5);
    ProberStatus getStatus(bool scan_network = false);
    void scanNetwork(std::vector<WifiCardInfo> &cards, std::vector<ClientInfo> &clients);
    std::vector<ClientInfo> scanClients();
    std::string findIpForMac(const std::string &mac);

    static int computeEffectiveIntervalMs(int base_interval_ms, uint32_t backoff_level);
    static uint32_t nextBackoffLevel(uint32_t cur_level, uint32_t consecutive_timeouts,
                                     uint64_t now_ns, uint64_t backoff_updated_ns);
    static int parseMaxStaPhymodeBw(const std::string &line);
    void notifyCsiActivity(const std::string &mac, const std::string &ip = "", uint64_t now_ns = 0);

    static constexpr uint64_t kIcmpTimeoutNs = 1500000000ULL;    // 1.500 ms
    static constexpr uint64_t kCsiAliveWindowNs = 400000000ULL;  // 400 ms
    static constexpr uint64_t kArpAliveWindowNs = 2000000000ULL; // 2.0 s

  private:
    friend struct ProberBackoffTestAccess;
    std::string interface_name_;
    std::atomic<bool> is_running_{false};
    std::thread worker_thread_;

    std::mutex scan_cache_mutex_;
    std::vector<WifiCardInfo> cached_cards_;
    std::vector<ClientInfo> cached_clients_;
    std::chrono::steady_clock::time_point last_scan_time_{};

    void pruneOfflineIdleTargets(const std::vector<WifiCardInfo> &cards,
                                 const std::vector<ClientInfo> &clients,
                                 ProberStatus &status);

    std::mutex mutex_;
    std::condition_variable cv_;
    bool enabled_ = false;
    std::string mode_ = "single";
    std::string target_ip_;
    std::string target_mac_hint_;
    struct TargetEntry {
        std::string ip;
        std::string mac_hint;
        TargetProbeStats stats;
        uint64_t rate_window_sent = 0;
        uint64_t next_probe_ns = 0;
        uint64_t backoff_updated_ns = 0;
        uint64_t last_arp_ns = 0;
        uint64_t last_arp_reply_ns = 0;
        uint64_t last_csi_ns = 0;
        uint64_t last_icmp_keepalive_ns = 0;
        uint64_t last_reply_ns = 0;
    };
    std::vector<TargetEntry> target_entries_;
    std::atomic<int> warmup_counter_{0};
    int interval_ms_ = 50;
    std::string protocol_ = "mixed"; // "mixed" | "icmp"
    uint64_t config_generation_ = 0;
    uint64_t packets_sent_ = 0;
    uint64_t replies_ = 0;
    uint64_t timeouts_ = 0;
    uint64_t missed_ = 0;
    double actual_hz_ = 0.0;
    double avg_rtt_ms_ = 0.0;

    int udp_fd_ = -1;
    int raw_arp_fd_ = -1;
    int icmp_fd_ = -1;
    bool icmp_is_dgram_ = false;
    uint16_t icmp_seq_ = 0;
    int ifindex_ = 0;
    uint8_t src_mac_[6]{};
    uint32_t src_ip_ = 0;

    struct PendingPing {
        uint16_t seq = 0;
        std::string target_ip;
        uint64_t sent_ns = 0;
    };
    std::vector<PendingPing> pending_pings_;

    void run();
    bool initSockets();
    void closeSockets();
    void drainIcmpReplies(uint64_t now_ns);
    void drainArpReplies(uint64_t now_ns);
    void expireTimeouts(uint64_t now_ns);
    void recordTimeoutLocked(const std::string &ip, uint64_t now_ns);
    void recordReplyLocked(const std::string &ip, double rtt_ms, uint64_t now_ns);
    void recordArpReplyLocked(const std::string &ip, const std::string &mac, uint64_t now_ns);
    static bool isAliveByCsiOrArpLocked(const TargetEntry &te, uint64_t now_ns);
    std::string findMacForIp(const std::string &ip);
    bool sendIcmpProbe(const std::string &ip, uint16_t *out_seq = nullptr);
    bool sendUdpProbe(const std::string &ip);
    bool sendArpProbe(const std::string &ip, const std::string &hint_mac = "");
    std::vector<std::string> getActiveTargets();
};

#endif // PROBER_HPP
