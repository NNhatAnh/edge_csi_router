#ifndef CSI_PARSER_HPP
#define CSI_PARSER_HPP

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

struct CSIChain {
    std::vector<int16_t> i;
    std::vector<int16_t> q;
    std::vector<float> amplitudes;
    std::vector<float> phases;
};

struct CSIData {
    uint64_t timestamp_ns = 0;
    uint64_t chip_tsf_us = 0;
    uint64_t raw_chip_tsf_us = 0;
    uint16_t phy_ppdu_id = 0;
    uint8_t num_chains = 0;
    uint8_t nss = 0;
    float csi_frequency_mhz = 0.0f;
    uint8_t channel_bw = 0;
    uint8_t packet_bw = 0;
    enum PartialBwReason : uint8_t {
        kPartialNone = 0,
        kPartialMask = 1 << 0,
        kPartialAmp = 1 << 1,
        kPartialDup = 1 << 2
    };

    uint16_t subband_mask = 0;
    bool is_partial_bw = false;
    bool doppler_b23_usable = true;
    int8_t usable_20mhz_block = -1;
    uint8_t partial_bw_reasons = kPartialNone;
    bool has_zero_rxmeta = false;
    bool has_wmi_rxmeta = false;
    uint16_t amplitude_gain_ratio[5]{};
    std::string peer_mac;
    std::string ap_mac;
    std::vector<CSIChain> chains;

    // Macro-motion & Doppler Frequency Shift (DFS · 42-tone Adaptive STFT)
    float motion_score = 0.0f;
    float doppler_score = 0.0f;
    float doppler_energy_db = 0.0f;
    float doppler_hz = 0.0f;
    float doppler_velocity_mps = 0.0f;
    float doppler_accel_mps2 = 0.0f;
    float doppler_rms_db = 0.0f;
    float doppler_quiet_floor_db = -31.0f;
    bool doppler_ready = false;
    float motion_threshold_high = 0.0f;
    float motion_threshold_low = 0.0f;
    size_t motion_window_samples = 0;
    size_t motion_calibration_frames = 0;
    bool motion_calibration_stable = false;
    bool motion_ready = false;
    bool motion_calibrated = false;
    bool presence_detected = false;
    std::string presence_status = "empty_room"; // "calibrating", "empty_room", "human_moving", "pet_moving"

    // Pet vs Human Classification (Scattering + Body Shadowing + Doppler Kinematics)
    std::string target_class = "none"; // "none", "human", "pet", "uncertain"
    float human_confidence = 0.0f;
    float pet_confidence = 0.0f;
    float csi_ratio_scatter = 0.0f;
    float affected_tone_ratio = 0.0f;
    float rssi_drop_db = 0.0f;
    float los_drop = 0.0f;
    float doppler_spectral_spread = 0.0f;

    // Gesture / Macro Action Detection
    std::string macro_activity = "none"; // "none", "moving", "waving"
    bool wave_detected = false;
    float wave_confidence = 0.0f;
    std::string wave_status = "idle"; // "idle", "waving", "unavailable"
    uint32_t wave_samples_in_window = 0;
    float wave_raw_prob = 0.0f;
    std::string wave_reason = "idle";

    // RSSI & AGC Hardware Metadata
    int8_t rssi_comb_db = 0;
    float smoothed_rssi_db = 0.0f;
    uint8_t agc_indices[3]{};

    // Distance Estimation (RSSI + CSI Fusion)
    float estimated_distance_m = 0.0f;
    float distance_confidence = 0.0f;
    float distance_error_margin_m = 0.15f;      // Sai số cự ly ước tính (± m)
    std::string distance_env_mode = "los";      // "los", "standard", "nlos"
    std::string distance_zone = "unknown";      // "immediate", "near", "mid", "far"
    std::string distance_trend = "stationary";  // "approaching", "departing", "stationary"
    float csi_los_ratio = 0.0f;
    float csi_rician_k = 0.0f;
    std::string distance_band = "5.2 GHz";      // "2.4 GHz", "5.2 GHz", "6 GHz"
    float distance_freq_mhz = 5210.0f;
    float distance_a_1m = -40.0f;
    float distance_n = 1.75f;
    std::string distance_cal_source = "default"; // "default", "custom"

    // Link Stability & Connection Quality Assessment (RSSI + CSI Fusion)
    float link_stability_score = 0.0f;           // Điểm chất lượng kết nối 0 - 100
    std::string link_status_text = "calibrating"; // "clean_los", "multipath_stable", "deep_fade", "dynamic_motion", "weak"
    float spectral_correlation = 1.0f;           // Hệ số tương quan vân phổ Pearson với frame trước
    float deep_fade_ratio = 1.0f;                // Tỷ số suy hao chọn lọc tần số (Mean/Min)
    float temporal_csi_variance = 0.0f;          // Phương sai biên độ theo thời gian (độ động môi trường)
    bool is_agc_event = false;                   // Cờ báo hiệu bước nhảy do AGC phần cứng
    bool deep_fade_warning = false;              // Cảnh báo xuất hiện vết lõm tần số (nguy cơ lỗi MCS cao)

    size_t tonesPerChain() const;
    std::string toJson(bool include_raw_iq = false, bool include_subcarriers = false) const;
};

std::string escapeJsonString(const std::string &input);
CSIData makeRescued20MHzSubbandFrame(const CSIData &src, int block_idx);

class Sha256 {
  public:
    Sha256();
    void update(const uint8_t *data, size_t len);
    std::string finalHex();

  private:
    uint32_t state_[8]{};
    uint64_t bitlen_ = 0;
    uint8_t data_[64]{};
    size_t datalen_ = 0;
    void transform();
};

class CSIParser {
  public:
    struct Policy {
        std::string target_mac;
        std::vector<std::string> target_macs;
        bool require_target_mac = false;
        bool require_80mhz_3x212 = false;
        bool require_complete_meta = false;
        bool deduplicate_tsf = false;
    };

    struct Stats {
        uint64_t frames_valid = 0;
        uint64_t frames_filtered_mac = 0;
        uint64_t frames_incomplete = 0;
        uint64_t tsf_duplicates = 0;
        uint64_t tsf_resets = 0;
        uint64_t tsf_out_of_order = 0;
        uint64_t frame_sync_drops = 0;
        uint64_t frames_zero_rxmeta = 0;
        uint64_t frames_partial_bw = 0;
        uint64_t frames_partial_bw_mask = 0;
        uint64_t frames_partial_bw_amp = 0;
        uint64_t frames_partial_bw_dup = 0;
        uint64_t frames_partial_bw_b23_rescued = 0;
        uint64_t frames_partial_bw_single_sb_rescued = 0;
        uint64_t frames_wmi_paired = 0;   // peer taken from the record's WMI event
        uint64_t frames_relabelled = 0;   // ...and it differed from the record's metadata peer
        uint64_t frames_unpaired = 0;     // no WMI event seen yet: metadata peer kept
    };

    void setPolicy(const Policy &policy);
    Stats getStats() const { return stats_; }
    bool feed(const uint8_t *data, size_t size, std::vector<CSIData> &frames);
    void flush(std::vector<CSIData> &frames);
    void reset();

  private:
    struct PeerParserState {
        int8_t last_valid_rssi_db = 0;
        bool has_last_tsf = false;
        uint64_t last_raw_tsf_us = 0;
        uint64_t last_monotonic_tsf_us = 0;
        uint64_t tsf_offset_us = 0;
        uint16_t last_phy_ppdu_id = 0;
    };

    std::vector<uint8_t> pending_;
    Policy policy_{};
    Stats stats_{};
    std::unordered_map<std::string, PeerParserState> peer_states_;
    CSIData held_{};
    bool has_held_ = false;
    std::string last_wmi_mac_;
    uint64_t last_wmi_ns_ = 0;
    bool has_last_wmi_ = false;
    void assignPeer(const std::string &mac);
    void pairWmiRecord(const uint8_t *record, size_t size, std::vector<CSIData> &frames);
    void releaseHeld(std::vector<CSIData> &frames);
    void finalizeFrame(CSIData &&frame, std::vector<CSIData> &frames);
    bool decodeRecord(const uint8_t *record, size_t size, CSIData &frame);
};

#endif
