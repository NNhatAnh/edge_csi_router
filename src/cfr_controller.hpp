#ifndef CFR_CONTROLLER_HPP
#define CFR_CONTROLLER_HPP

#include "csi_parser.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

struct CaptureTargetConfig {
    std::string mac;
    std::string ip;
    int bandwidth = 0;
    std::string iface;
};

struct CaptureTargetStatus {
    std::string mac;
    std::string ip;
    std::string iface;
    std::string band;
    size_t channel_index = 0;
    int bandwidth = 0;
    int requested_bandwidth = 0;
    bool bandwidth_fallback = false;
    bool cfr_enabled = false;
    bool connected = true;
    int disconnect_count = 0;
    std::string sta_cfr_path;
    std::string error;
};

struct ActiveRadioInfo {
    std::string iface;
    std::string phy;
    std::string hw;
    std::string mac_dev;
    std::string band;
    float center_freq_mhz = 5210.0f;
    std::vector<std::string> target_macs;
};

struct CaptureConfig {
    std::string capture_mode = "single"; // "single" | "multi"
    std::string mac;
    std::string iface;
    std::string ip;
    std::vector<CaptureTargetConfig> targets;
    int period = 0;               // cfr_capture period ms (0 = mọi PPDU khớp)
    int bandwidth = 0;            // 0: 20, 1: 40, 2: 80, 3: 160, 4: 320
    int method = 0;
    std::string profile = "demo"; // "demo" | "dataset"
    int probe_interval_ms = 3;    // 1..2000 ms (mặc định 3 ms dùng chung Người + Ngã)
    std::string probe_protocol = "icmp"; // "mixed" | "icmp"
    bool record_raw = false;
    bool strict_80mhz = false;
    bool filter_mac = false;
    int lease_sec = 0;            // 0 = vô hiệu, >0 (vd 12s) = PC heartbeat lease
};

struct CFRCaptureStatus {
    bool running = false;
    std::string capture_mode = "single"; // "single" | "multi"
    size_t max_multi_targets = 10;
    std::string target_mac;
    std::string target_ip;
    std::vector<CaptureTargetStatus> targets;
    std::vector<ActiveRadioInfo> radios;
    std::string iface;
    std::string phy = "phy00";
    std::string hw = "ath12k_hw2";
    std::string mac_dev = "mac0";
    std::string pci_path;
    std::string profile = "demo";
    int pid = -1;
    uint64_t uptime_sec = 0;
    std::string last_error;
    int bandwidth = 0;
    int requested_bandwidth = 0;
    bool bandwidth_fallback = false;
    int period = 10;
    int probe_interval_ms = 10;
    std::string probe_protocol = "mixed";
    bool record_raw = false;
    bool recording_active = false;
    bool strict_80mhz = false;
    bool filter_mac = false;
    int lease_sec = 0;
    std::string session_id;
    std::string sha256;
    uint64_t raw_bytes = 0;
    std::string latest_file;
    size_t latest_file_size = 0;
    std::string stimulus_file;
    std::string session_file;
    std::vector<int> available_bandwidths;
    float center_freq_mhz = 5210.0f;
    std::string band_name = "5.2 GHz";
};

class CFRController {
  public:
    static constexpr size_t kMaxMultiTargets = 10;

    struct RelayReadResult {
        int status = 0; // >0: bytes read, 0: timeout/retry, <0: read error
        size_t bytes = 0;
        size_t channel_index = 0;
        std::string iface;
        std::string hw;
    };

    CFRController();
    ~CFRController();

    bool startCapture(const CaptureConfig &cfg);
    bool startCapture(const std::string &mac, const std::string &iface,
                      const std::string &ip = "", int period = 50,
                      int bandwidth = 0, int method = 0);
    bool updatePeriod(int period);
    bool stopCapture(const std::string &reason = "");
    void finalizeSessionMetadata(const std::string &stimulus_json,
                                 const CSIParser::Stats &parser_stats);
    bool isRunning();
    bool isCapturingLive() const;
    bool isStrict80Mhz() const { return strict_80mhz_fast_.load(std::memory_order_relaxed); }
    int getRelayFd() const;
    size_t getActiveChannelCount() const;
    ssize_t readRelay(uint8_t *buf, size_t max_bytes, int timeout_ms);
    RelayReadResult readRelayAny(uint8_t *buf, size_t max_bytes, int timeout_ms);
    void onRawBytesRead(const uint8_t *buf, size_t len);
    void renewLease();

    std::string getCaptureIface() const;
    std::string getTargetMac() const;
    float getCenterFreqMHz() const;
    std::string getBandName() const;
    bool isTargetConnected();
    CFRCaptureStatus getStatus();
    std::string getLatestCaptureFilePath(size_t *file_size = nullptr,
                                         const std::string &kind = "raw");
    std::vector<int> getAvailableBandwidths(const std::string &iface,
                                           const std::string &mac = "") const;

    static std::string findAth12kPciPath();
    static std::string getPhyFromIface(const std::string &iface);
    static std::string getHwFromIface(const std::string &iface);
    static std::string getMacDevFromIface(const std::string &iface);
    static float getFrequencyFromIface(const std::string &iface);
    static std::string inferBandNameFromFreq(float freq_mhz);
    static void summarizeTargetBandwidths(const std::vector<CaptureTargetStatus> &targets,
                                        int &out_bw, int &out_req_bw,
                                        bool &out_fallback, std::string &out_bw_list);

  private:
    mutable std::mutex mutex_;
    bool running_ = false;
    std::string target_mac_;
    std::string target_ip_;
    std::string capture_mode_ = "single";
    std::vector<CaptureTargetStatus> targets_;
    std::string iface_;
    std::string phy_ = "phy00";
    std::string hw_ = "ath12k_hw2";
    std::string mac_dev_ = "mac0";
    std::string pci_path_;
    int pid_ = -1;
    int relay_fd_ = -1;
    struct RadioChannel {
        std::string iface;
        std::string phy;
        std::string hw;
        std::string mac_dev;
        std::string pci_path;
        std::string band;
        float center_freq_mhz = 5210.0f;
        std::string enable_cfr_path;
        std::string relay_path;
        int relay_fd = -1;
        bool hw_enabled = false;
        std::vector<size_t> target_indices;
    };
    std::vector<RadioChannel> channels_;
    size_t poll_cursor_ = 0;
    bool lock_owned_ = false;
    std::chrono::steady_clock::time_point start_time_;
    std::chrono::steady_clock::time_point last_lease_at_;
    std::string last_error_;

    std::string profile_ = "demo";
    int bandwidth_ = 0;
    int requested_bandwidth_ = 0;
    bool bandwidth_fallback_ = false;
    int period_ = 10;
    int method_ = 0;
    int probe_interval_ms_ = 10;
    std::string probe_protocol_ = "mixed";
    bool record_raw_ = false;
    bool recording_active_ = false;
    bool strict_80mhz_ = false;
    std::atomic<bool> strict_80mhz_fast_{false};
    bool filter_mac_ = false;
    int lease_sec_ = 0;

    std::string session_id_;
    std::string session_dir_;
    std::string raw_file_path_;
    std::string stimulus_file_path_;
    std::string session_file_path_;
    std::ofstream raw_stream_;
    Sha256 raw_sha256_{};
    std::string final_sha256_;
    uint64_t raw_bytes_ = 0;
    uint64_t bytes_since_space_check_ = 0;

    std::string last_captured_file_;
    size_t last_captured_size_ = 0;
    int target_disconnect_count_ = 0;
    std::chrono::steady_clock::time_point last_connection_check_{};

    // Bộ nhớ đệm tham số vô tuyến để triệt tiêu hoàn toàn popen("iw") trong vòng lặp thu
    mutable float cached_center_freq_mhz_ = 5210.0f;
    mutable std::string cached_band_name_ = "5.2 GHz";
    mutable std::string cached_iface_for_freq_;
    mutable std::vector<int> cached_available_bandwidths_;
    mutable std::string cached_iface_for_bw_;
    mutable std::chrono::steady_clock::time_point last_bw_query_time_{};

    static std::string findAth12kPciPathFor(const std::string &phy, const std::string &hw,
                                            std::string &out_mac_dev);
    static std::string resolveEnableCfrPath(const std::string &phy, const std::string &hw,
                                            const std::string &pci_path, const std::string &mac_dev);
    bool resolveTargetIfaceLocked(const std::string &mac_upper,
                                  const std::string &hint_iface,
                                  bool strict_station_presence,
                                  std::string &out_iface,
                                  std::string &out_sta_cfr_path) const;
    void refreshFrequencyCacheLocked(const std::string &iface) const;
    void checkProcessAliveLocked();
    void checkTargetConnectionLocked();
    void checkSafetyGuardLocked();
    bool isTargetStationConnectedLocked() const;
    bool isStationConnectedLocked(const std::string &mac, const std::string &iface_hint = "") const;
    bool stopCaptureLocked();
    void cleanupOpenedChannelsLocked();
    bool acquireSpoolLockLocked(std::string &err);
    void releaseSpoolLockLocked();
    bool isAnyExternalCfrActiveLocked(std::string &reason) const;
    static int getLiveExternalSpoolOwnerPid();
    static void drainRelayFd(int fd);
    static bool writeSysfs(const std::string &path, const std::string &value, bool ignore_einval = false);
    static bool readSysfsFirstChar(const std::string &path, char &out_ch);
    static void cleanupDumpFiles(size_t keep_latest = 2);
};

#endif
