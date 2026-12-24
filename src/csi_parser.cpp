#include "csi_parser.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <iomanip>
#include <sstream>

namespace {
constexpr uint8_t kRelayMagic[] = {0xaf, 0xbe, 0xad, 0xde};
constexpr uint8_t kCfrMagic[] = {0xba, 0x00, 0xde, 0xc0};
constexpr uint8_t kRelayEndMagic[] = {0xad, 0xde, 0xaf, 0xbe};
constexpr size_t kRelayHeaderSize = 22;
constexpr size_t kMinimumCfrHeaderSize = 90;
constexpr size_t kMaximumMetadataSize = 4096;
constexpr size_t kMaximumCfrHeaderSize = 4096;
constexpr size_t kMaximumPayloadSize = 16 * 1024 * 1024;
constexpr size_t kMaximumPendingSize = 32 * 1024 * 1024;

uint16_t readU16(const uint8_t *data) {
    return static_cast<uint16_t>(data[0]) |
           (static_cast<uint16_t>(data[1]) << 8);
}

uint32_t readU32(const uint8_t *data) {
    return static_cast<uint32_t>(data[0]) |
           (static_cast<uint32_t>(data[1]) << 8) |
           (static_cast<uint32_t>(data[2]) << 16) |
           (static_cast<uint32_t>(data[3]) << 24);
}

uint64_t readU64(const uint8_t *data) {
    return static_cast<uint64_t>(readU32(data)) |
           (static_cast<uint64_t>(readU32(data + 4)) << 32);
}

size_t findMagic(const std::vector<uint8_t> &data, const uint8_t *magic,
                 size_t from) {
    if (data.size() < 4 || from > data.size() - 4)
        return std::string::npos;

    for (size_t i = from; i + 4 <= data.size(); ++i) {
        if (std::equal(magic, magic + 4,
                       data.begin() + static_cast<std::ptrdiff_t>(i)))
            return i;
    }
    return std::string::npos;
}

inline float safeFloat(float val, float default_val = 0.0f) {
    return std::isfinite(val) ? val : default_val;
}

void appendFloatArray(std::ostringstream &json,
                      const std::vector<float> &values) {
    json << '[';
    char buf[16];
    for (size_t i = 0; i < values.size(); ++i) {
        if (i != 0)
            json << ',';
        const float val = std::isfinite(values[i]) ? values[i] : 0.0f;
        int len = std::snprintf(buf, sizeof(buf), "%.1f", val);
        if (len > 0)
            json.write(buf, len);
    }
    json << ']';
}

void appendIntArray(std::ostringstream &json,
                    const std::vector<int16_t> &values) {
    json << '[';
    for (size_t i = 0; i < values.size(); ++i) {
        if (i != 0)
            json << ',';
        json << values[i];
    }
    json << ']';
}
} // namespace

std::string escapeJsonString(const std::string &input) {
    std::ostringstream oss;
    for (char c : input) {
        switch (c) {
            case '"':  oss << "\\\""; break;
            case '\\': oss << "\\\\"; break;
            case '\b': oss << "\\b"; break;
            case '\f': oss << "\\f"; break;
            case '\n': oss << "\\n"; break;
            case '\r': oss << "\\r"; break;
            case '\t': oss << "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    oss << "\\u" << std::hex << std::setw(4) << std::setfill('0')
                        << static_cast<int>(static_cast<unsigned char>(c))
                        << std::dec;
                } else {
                    oss << c;
                }
                break;
        }
    }
    return oss.str();
}

size_t CSIData::tonesPerChain() const {
    return chains.empty() ? 0 : chains.front().amplitudes.size();
}

CSIData makeRescued20MHzSubbandFrame(const CSIData &src, int block_idx) {
    CSIData out = src;
    out.chains.clear();
    if (block_idx < 0 || block_idx > 3 || src.chains.empty()) {
        return out;
    }

    out.channel_bw = 0;
    out.packet_bw = 0;
    out.subband_mask = 1;
    out.is_partial_bw = false;
    out.doppler_b23_usable = true;
    out.usable_20mhz_block = static_cast<int8_t>(block_idx);
    out.csi_frequency_mhz =
        (src.csi_frequency_mhz > 0.0f)
            ? (src.csi_frequency_mhz - 30.0f + static_cast<float>(block_idx) * 20.0f)
            : 5220.0f;

    const size_t start = static_cast<size_t>(block_idx) * 53;
    out.chains.resize(src.chains.size());
    for (size_t c = 0; c < src.chains.size(); ++c) {
        const auto &sc = src.chains[c];
        auto &dc = out.chains[c];

        dc.amplitudes.resize(54, 0.0f);
        if (sc.amplitudes.size() >= start + 53) {
            std::copy(sc.amplitudes.begin() + static_cast<std::ptrdiff_t>(start),
                      sc.amplitudes.begin() + static_cast<std::ptrdiff_t>(start + 53),
                      dc.amplitudes.begin());
        }
        dc.amplitudes[53] = 0.0f;

        if (sc.i.size() >= start + 53) {
            dc.i.resize(54, 0);
            std::copy(sc.i.begin() + static_cast<std::ptrdiff_t>(start),
                      sc.i.begin() + static_cast<std::ptrdiff_t>(start + 53),
                      dc.i.begin());
            dc.i[53] = 0;
        }
        if (sc.q.size() >= start + 53) {
            dc.q.resize(54, 0);
            std::copy(sc.q.begin() + static_cast<std::ptrdiff_t>(start),
                      sc.q.begin() + static_cast<std::ptrdiff_t>(start + 53),
                      dc.q.begin());
            dc.q[53] = 0;
        }
        if (sc.phases.size() >= start + 53) {
            dc.phases.resize(54, 0.0f);
            std::copy(sc.phases.begin() + static_cast<std::ptrdiff_t>(start),
                      sc.phases.begin() + static_cast<std::ptrdiff_t>(start + 53),
                      dc.phases.begin());
            dc.phases[53] = 0.0f;
        }
    }
    return out;
}

std::string CSIData::toJson(bool include_raw_iq, bool include_subcarriers) const {
    std::ostringstream json;
    json << std::setprecision(7)
         << "{\"has_data\":true,\"timestamp_ns\":" << timestamp_ns
         << ",\"chip_tsf_us\":" << chip_tsf_us
         << ",\"phy_ppdu_id\":" << phy_ppdu_id
         << ",\"num_chains\":" << static_cast<unsigned int>(num_chains)
         << ",\"nss\":" << static_cast<unsigned int>(nss)
         << ",\"channel_bw_code\":" << static_cast<unsigned int>(channel_bw)
         << ",\"packet_bw_code\":" << static_cast<unsigned int>(packet_bw)
         << ",\"subband_mask\":" << static_cast<unsigned int>(subband_mask)
         << ",\"is_partial_bw\":" << (is_partial_bw ? "true" : "false")
         << ",\"doppler_b23_usable\":" << (doppler_b23_usable ? "true" : "false")
         << ",\"usable_20mhz_block\":" << static_cast<int>(usable_20mhz_block)
         << ",\"has_wmi_rxmeta\":" << (has_wmi_rxmeta ? "true" : "false")
         << ",\"tones_per_chain\":" << tonesPerChain()
         << ",\"subcarriers_count\":" << tonesPerChain() * chains.size()
         << ",\"motion_score\":" << safeFloat(motion_score)
         << ",\"doppler_score\":" << safeFloat(doppler_score)
         << ",\"doppler_energy_db\":" << safeFloat(doppler_energy_db)
         << ",\"doppler_hz\":" << safeFloat(doppler_hz)
         << ",\"doppler_velocity_mps\":" << safeFloat(doppler_velocity_mps)
         << ",\"doppler_accel_mps2\":" << safeFloat(doppler_accel_mps2)
         << ",\"doppler_rms_db\":" << safeFloat(doppler_rms_db)
         << ",\"doppler_quiet_floor_db\":" << safeFloat(doppler_quiet_floor_db)
         << ",\"doppler_ready\":" << (doppler_ready ? "true" : "false")
         << ",\"motion_ready\":" << (motion_ready ? "true" : "false")
         << ",\"motion_window_samples\":" << motion_window_samples
         << ",\"motion_calibrated\":" << (motion_calibrated ? "true" : "false")
         << ",\"motion_calibration_frames\":" << motion_calibration_frames
         << ",\"motion_calibration_stable\":"
         << (motion_calibration_stable ? "true" : "false")
         << ",\"motion_threshold_high\":" << safeFloat(motion_threshold_high)
         << ",\"motion_threshold_low\":" << safeFloat(motion_threshold_low)
         << ",\"presence_detected\":" << (presence_detected ? "true" : "false")
         << ",\"presence_status\":\"" << escapeJsonString(presence_status) << "\""
         << ",\"macro_activity\":\"" << escapeJsonString(macro_activity) << "\""
         << ",\"wave_detected\":" << (wave_detected ? "true" : "false")
         << ",\"wave_confidence\":" << safeFloat(wave_confidence)
         << ",\"wave_status\":\"" << escapeJsonString(wave_status) << "\""
         << ",\"wave_samples_in_window\":" << wave_samples_in_window
         << ",\"wave_raw_prob\":" << safeFloat(wave_raw_prob)
         << ",\"wave_reason\":\"" << escapeJsonString(wave_reason) << "\""
         << ",\"rssi_comb_db\":" << static_cast<int>(rssi_comb_db)
         << ",\"smoothed_rssi_db\":" << safeFloat(smoothed_rssi_db)
         << ",\"estimated_distance_m\":" << safeFloat(estimated_distance_m)
         << ",\"distance_confidence\":" << safeFloat(distance_confidence)
         << ",\"distance_error_margin_m\":" << safeFloat(distance_error_margin_m)
         << ",\"distance_env_mode\":\"" << escapeJsonString(distance_env_mode) << "\""
         << ",\"distance_zone\":\"" << escapeJsonString(distance_zone) << "\""
         << ",\"distance_trend\":\"" << escapeJsonString(distance_trend) << "\""
         << ",\"distance_band\":\"" << escapeJsonString(distance_band) << "\""
         << ",\"distance_freq_mhz\":" << safeFloat(distance_freq_mhz)
         << ",\"distance_a_1m\":" << safeFloat(distance_a_1m)
         << ",\"distance_n\":" << safeFloat(distance_n)
         << ",\"distance_cal_source\":\"" << escapeJsonString(distance_cal_source) << "\""
         << ",\"csi_los_ratio\":" << safeFloat(csi_los_ratio)
         << ",\"csi_rician_k\":" << safeFloat(csi_rician_k)
         << ",\"link_stability_score\":" << safeFloat(link_stability_score)
         << ",\"link_status_text\":\"" << escapeJsonString(link_status_text) << "\""
         << ",\"spectral_correlation\":" << safeFloat(spectral_correlation)
         << ",\"deep_fade_ratio\":" << safeFloat(deep_fade_ratio)
         << ",\"temporal_csi_variance\":" << safeFloat(temporal_csi_variance)
         << ",\"is_agc_event\":" << (is_agc_event ? "true" : "false")
         << ",\"deep_fade_warning\":" << (deep_fade_warning ? "true" : "false")
         << ",\"peer_mac\":\"" << escapeJsonString(peer_mac) << "\""
         << ",\"ap_mac\":\"" << escapeJsonString(ap_mac) << "\",\"amplitude_gain_ratio\":[";

    for (size_t i = 0; i < 5; ++i) {
        if (i != 0)
            json << ',';
        json << safeFloat(amplitude_gain_ratio[i]);
    }

    json << "],\"chains\":[";
    for (size_t i = 0; i < chains.size(); ++i) {
        if (i != 0)
            json << ',';
        json << "{\"i\":";
        if (include_raw_iq) {
            appendIntArray(json, chains[i].i);
        } else {
            json << "[]";
        }
        json << ",\"q\":";
        if (include_raw_iq) {
            appendIntArray(json, chains[i].q);
        } else {
            json << "[]";
        }
        json << ",\"amplitudes\":";
        if (include_subcarriers) {
            appendFloatArray(json, chains[i].amplitudes);
        } else {
            json << "[]";
        }
        json << ",\"phases\":";
        if (include_subcarriers) {
            appendFloatArray(json, chains[i].phases);
        } else {
            json << "[]";
        }
        json << '}';
    }
    json << "]}";
    return json.str();
}

namespace {
constexpr std::array<uint32_t, 64> kSha256K = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

inline uint32_t rotr32(uint32_t v, unsigned n) {
    return (v >> n) | (v << (32 - n));
}

bool macEqualsIgnoreCase(const std::string &a, const std::string &b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    }
    return true;
}
} // namespace

Sha256::Sha256() {
    state_[0] = 0x6a09e667u;
    state_[1] = 0xbb67ae85u;
    state_[2] = 0x3c6ef372u;
    state_[3] = 0xa54ff53au;
    state_[4] = 0x510e527fu;
    state_[5] = 0x9b05688cu;
    state_[6] = 0x1f83d9abu;
    state_[7] = 0x5be0cd19u;
}

void Sha256::transform() {
    uint32_t m[64]{};
    for (size_t i = 0, j = 0; i < 16; ++i, j += 4) {
        m[i] = (static_cast<uint32_t>(data_[j]) << 24) |
               (static_cast<uint32_t>(data_[j + 1]) << 16) |
               (static_cast<uint32_t>(data_[j + 2]) << 8) |
               static_cast<uint32_t>(data_[j + 3]);
    }
    for (size_t i = 16; i < 64; ++i) {
        const uint32_t s0 = rotr32(m[i - 15], 7) ^ rotr32(m[i - 15], 18) ^ (m[i - 15] >> 3);
        const uint32_t s1 = rotr32(m[i - 2], 17) ^ rotr32(m[i - 2], 19) ^ (m[i - 2] >> 10);
        m[i] = m[i - 16] + s0 + m[i - 7] + s1;
    }
    uint32_t a = state_[0], b = state_[1], c = state_[2], d = state_[3];
    uint32_t e = state_[4], f = state_[5], g = state_[6], h = state_[7];
    for (size_t i = 0; i < 64; ++i) {
        const uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        const uint32_t ch = (e & f) ^ ((~e) & g);
        const uint32_t t1 = h + S1 + ch + kSha256K[i] + m[i];
        const uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        const uint32_t t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    state_[0] += a; state_[1] += b; state_[2] += c; state_[3] += d;
    state_[4] += e; state_[5] += f; state_[6] += g; state_[7] += h;
}

void Sha256::update(const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        data_[datalen_++] = data[i];
        if (datalen_ == 64) {
            transform();
            bitlen_ += 512;
            datalen_ = 0;
        }
    }
}

std::string Sha256::finalHex() {
    size_t i = datalen_;
    if (datalen_ < 56) {
        data_[i++] = 0x80;
        while (i < 56) data_[i++] = 0x00;
    } else {
        data_[i++] = 0x80;
        while (i < 64) data_[i++] = 0x00;
        transform();
        std::memset(data_, 0, 56);
    }
    bitlen_ += static_cast<uint64_t>(datalen_) * 8ULL;
    for (int k = 0; k < 8; ++k) {
        data_[63 - k] = static_cast<uint8_t>((bitlen_ >> (k * 8)) & 0xFFu);
    }
    transform();

    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (int k = 0; k < 8; ++k) {
        oss << std::setw(8) << state_[k];
    }
    return oss.str();
}

void CSIParser::setPolicy(const Policy &policy) {
    policy_ = policy;
}

bool CSIParser::feed(const uint8_t *data, size_t size,
                     std::vector<CSIData> &frames,
                     std::vector<uint8_t> *raw_records_out) {
    frames.clear();
    if (raw_records_out)
        raw_records_out->clear();
    if (data == nullptr && size != 0)
        return false;
    if (size > kMaximumPendingSize ||
        pending_.size() > kMaximumPendingSize - size) {
        ++stats_.frame_sync_drops;
        reset();
        return false;
    }
    if (size != 0)
        pending_.insert(pending_.end(), data, data + size);

    size_t read_offset = 0;
    while (true) {
        while (read_offset < pending_.size() && pending_[read_offset] == 0) {
            ++read_offset;
        }
        bool partial_aux_tlv = false;
        while (read_offset + 4 <= pending_.size() &&
               (pending_[read_offset] == 0x01 || pending_[read_offset] == 0x02) &&
               pending_[read_offset + 1] == 0x7a &&
               pending_[read_offset + 2] == 0x4e &&
               pending_[read_offset + 3] == 0xcf) {
            const size_t tail_pos = findMagic(pending_, kRelayEndMagic, read_offset + 4);
            if (tail_pos == std::string::npos) {
                partial_aux_tlv = true;
                break;
            }
            if (raw_records_out) {
                raw_records_out->insert(raw_records_out->end(),
                                        pending_.begin() + read_offset,
                                        pending_.begin() + tail_pos + 4);
            }
            if (pending_[read_offset] == 0x02)
                pairWmiRecord(pending_.data() + read_offset, tail_pos + 4 - read_offset, frames);
            read_offset = tail_pos + 4;
            while (read_offset < pending_.size() && pending_[read_offset] == 0) {
                ++read_offset;
            }
        }
        if (partial_aux_tlv) {
            break;
        }
        const size_t relay_start = findMagic(pending_, kRelayMagic, read_offset);
        if (relay_start == std::string::npos) {
            // Giữ lại tối đa 3 byte cuối phòng magic bị cắt đôi giữa 2 lần feed()
            const size_t safe_keep = (pending_.size() > 3) ? (pending_.size() - 3) : 0;
            if (safe_keep > read_offset) {
                read_offset = safe_keep;
            }
            break;
        }
        if (relay_start > read_offset) {
            bool has_nonzero_gap = false;
            size_t g = read_offset;
            while (g < relay_start) {
                if (pending_[g] == 0) {
                    ++g;
                    continue;
                }
                // ath12k cfr_capture0 còn xen các bản ghi meta phụ (01 7a 4e cf / 02 7a 4e cf ... ad de af be)
                if (g + 4 <= relay_start &&
                    (pending_[g] == 0x01 || pending_[g] == 0x02) &&
                    pending_[g + 1] == 0x7a && pending_[g + 2] == 0x4e && pending_[g + 3] == 0xcf) {
                    const size_t tail_pos = findMagic(pending_, kRelayEndMagic, g + 4);
                    if (tail_pos != std::string::npos && tail_pos + 4 <= relay_start) {
                        if (raw_records_out) {
                            raw_records_out->insert(raw_records_out->end(),
                                                    pending_.begin() + g,
                                                    pending_.begin() + tail_pos + 4);
                        }
                        if (pending_[g] == 0x02)
                            pairWmiRecord(pending_.data() + g, tail_pos + 4 - g, frames);
                        g = tail_pos + 4;
                        continue;
                    }
                }
                has_nonzero_gap = true;
                break;
            }
            if (has_nonzero_gap) {
                ++stats_.frame_sync_drops;
            }
        }
        read_offset = relay_start;
        if (pending_.size() - read_offset < kRelayHeaderSize)
            break;

        const uint32_t metadata_size = readU32(pending_.data() + read_offset + 10);
        if (metadata_size > kMaximumMetadataSize) {
            ++stats_.frame_sync_drops;
            read_offset += 1;
            continue;
        }
        const size_t cfr_offset = kRelayHeaderSize + metadata_size;
        if (pending_.size() - read_offset < cfr_offset + 12)
            break;
        if (!std::equal(kCfrMagic, kCfrMagic + 4,
                        pending_.data() + read_offset + cfr_offset)) {
            ++stats_.frame_sync_drops;
            read_offset += 1;
            continue;
        }

        const uint8_t *cfr_header = pending_.data() + read_offset + cfr_offset;
        const size_t cfr_header_size = static_cast<size_t>(cfr_header[7]) * 4;
        const uint32_t payload_size = readU32(cfr_header + 8);
        if (cfr_header_size < kMinimumCfrHeaderSize ||
            cfr_header_size > kMaximumCfrHeaderSize || payload_size == 0 ||
            payload_size > kMaximumPayloadSize) {
            ++stats_.frame_sync_drops;
            read_offset += 1;
            continue;
        }

        const size_t record_size =
            cfr_offset + cfr_header_size + payload_size + 4;
        if (record_size > kMaximumPendingSize) {
            ++stats_.frame_sync_drops;
            read_offset += 1;
            continue;
        }
        if (pending_.size() - read_offset < record_size)
            break;
        if (!std::equal(kRelayEndMagic, kRelayEndMagic + 4,
                        pending_.data() + read_offset + record_size - 4)) {
            ++stats_.frame_sync_drops;
            read_offset += 1;
            continue;
        }

        CSIData frame;
        if (raw_records_out) {
            raw_records_out->insert(raw_records_out->end(),
                                    pending_.begin() + read_offset,
                                    pending_.begin() + read_offset + record_size);
        }
        if (decodeRecord(pending_.data() + read_offset, record_size, frame)) {
            // Bản ghi WMI peer-capture (02 7a 4e cf) thường đến sau gói CSI ~0.07 ms; giữ lại 1 frame
            // để ghép đúng peer MAC trước khi lọc MAC / cập nhật RSSI & TSF theo từng peer.
            releaseHeld(frames);
            held_ = std::move(frame);
            has_held_ = true;
        } else {
            ++stats_.frames_incomplete;
        }

        read_offset += record_size;
    }

    if (read_offset > 0) {
        if (read_offset >= pending_.size()) {
            pending_.clear();
        } else {
            pending_.erase(pending_.begin(),
                           pending_.begin() +
                               static_cast<std::ptrdiff_t>(read_offset));
        }
    }
    return true;
}

namespace {
constexpr uint64_t kWmiPairWindowNs = 300000; // 0.3 ms
std::string formatMac(const uint8_t *m) {
    char buf[18]{};
    std::snprintf(buf, sizeof(buf), "%02x:%02x:%02x:%02x:%02x:%02x",
                  m[0], m[1], m[2], m[3], m[4], m[5]);
    return buf;
}
} // namespace

void CSIParser::pairWmiRecord(const uint8_t *record, size_t size,
                              std::vector<CSIData> &frames) {
    if (size < 38)
        return;
    const uint64_t wmi_ns = readU64(record + 8);
    const std::string wmi_mac = formatMac(record + 32);
    if (has_held_) {
        const uint64_t csi_ns = held_.timestamp_ns;
        const uint64_t next_gap =
            (wmi_ns >= csi_ns) ? (wmi_ns - csi_ns) : (csi_ns - wmi_ns);
        const bool prev_ok = has_last_wmi_ && csi_ns >= last_wmi_ns_;
        const uint64_t prev_gap = prev_ok ? (csi_ns - last_wmi_ns_) : UINT64_MAX;
        const bool take_next = next_gap <= kWmiPairWindowNs ||
                               (prev_gap > kWmiPairWindowNs && next_gap <= prev_gap);
        assignPeer(take_next ? wmi_mac : last_wmi_mac_);
        has_held_ = false;
        finalizeFrame(std::move(held_), frames);
    }
    last_wmi_mac_ = wmi_mac;
    last_wmi_ns_ = wmi_ns;
    has_last_wmi_ = true;
}

void CSIParser::releaseHeld(std::vector<CSIData> &frames) {
    if (!has_held_)
        return;
    has_held_ = false;
    if (has_last_wmi_)
        assignPeer(last_wmi_mac_);
    else
        ++stats_.frames_unpaired;
    finalizeFrame(std::move(held_), frames);
}

void CSIParser::assignPeer(const std::string &mac) {
    ++stats_.frames_wmi_paired;
    if (!macEqualsIgnoreCase(held_.peer_mac, mac)) {
        ++stats_.frames_relabelled;
        held_.peer_mac = mac;
    }
}

void CSIParser::flush(std::vector<CSIData> &frames) {
    frames.clear();
    releaseHeld(frames);
}

void CSIParser::finalizeFrame(CSIData &&frame, std::vector<CSIData> &frames) {
    bool accept = true;
    if (policy_.require_target_mac) {
        bool mac_match = false;
        bool has_filter = false;
        if (!policy_.target_macs.empty()) {
            has_filter = true;
            for (const auto &tm : policy_.target_macs) {
                if (!tm.empty() && macEqualsIgnoreCase(frame.peer_mac, tm)) {
                    mac_match = true;
                    break;
                }
            }
        } else if (!policy_.target_mac.empty()) {
            has_filter = true;
            mac_match = macEqualsIgnoreCase(frame.peer_mac, policy_.target_mac);
        }
        if (has_filter && !mac_match) {
            ++stats_.frames_filtered_mac;
            accept = false;
        }
    }
    if (accept && frame.has_zero_rxmeta) {
        ++stats_.frames_zero_rxmeta;
    }
    if (accept && frame.is_partial_bw) {
        ++stats_.frames_partial_bw;
        if (frame.partial_bw_reasons & CSIData::kPartialMask)
            ++stats_.frames_partial_bw_mask;
        if (frame.partial_bw_reasons & CSIData::kPartialAmp)
            ++stats_.frames_partial_bw_amp;
        if (frame.partial_bw_reasons & CSIData::kPartialDup)
            ++stats_.frames_partial_bw_dup;
        if (frame.doppler_b23_usable)
            ++stats_.frames_partial_bw_b23_rescued;
        else if (frame.usable_20mhz_block >= 0)
            ++stats_.frames_partial_bw_single_sb_rescued;
    }
    if (accept && policy_.require_complete_meta && !frame.has_wmi_rxmeta) {
        ++stats_.frames_incomplete;
        accept = false;
    }
    if (accept && policy_.require_80mhz_3x212) {
        if (frame.channel_bw != 2 || frame.num_chains != 3 ||
            frame.tonesPerChain() != 212 || frame.is_partial_bw) {
            ++stats_.frames_incomplete;
            accept = false;
        }
    }
    if (accept) {
        const std::string &peer_key = !frame.peer_mac.empty() ? frame.peer_mac : frame.ap_mac;
        PeerParserState &pstate = peer_states_[peer_key];

        // Chỉ đọc/cập nhật last_valid_rssi_db SAU KHI đã ghép đúng peer_mac để tránh lẫn RSSI giữa 2 TX
        if (frame.has_wmi_rxmeta && frame.rssi_comb_db < 0) {
            pstate.last_valid_rssi_db = frame.rssi_comb_db;
        } else if (frame.rssi_comb_db == 0 && pstate.last_valid_rssi_db < 0) {
            frame.rssi_comb_db = pstate.last_valid_rssi_db;
        }

        const uint64_t raw_tsf = frame.raw_chip_tsf_us;
        if (pstate.has_last_tsf) {
            if (raw_tsf == pstate.last_raw_tsf_us &&
                frame.phy_ppdu_id == pstate.last_phy_ppdu_id) {
                ++stats_.tsf_duplicates;
                if (policy_.deduplicate_tsf) {
                    accept = false;
                }
            } else if (raw_tsf < pstate.last_raw_tsf_us) {
                const uint64_t back_gap = pstate.last_raw_tsf_us - raw_tsf;
                if (back_gap <= 1000000ULL) {
                    // Gói trễ trong ring ngoài thứ tự (<= 1s) -> loại bỏ thay vì đẩy lùi trục thời gian
                    ++stats_.tsf_out_of_order;
                    accept = false;
                } else {
                    // Hardware TSF reset/rollover -> preserve strictly monotonic progression
                    pstate.tsf_offset_us = pstate.last_monotonic_tsf_us + 1000ULL - raw_tsf;
                    ++stats_.tsf_resets;
                }
            }
        }
        if (accept) {
            const uint64_t corrected_tsf = raw_tsf + pstate.tsf_offset_us;
            frame.chip_tsf_us = corrected_tsf;
            pstate.has_last_tsf = true;
            pstate.last_raw_tsf_us = raw_tsf;
            pstate.last_monotonic_tsf_us = corrected_tsf;
            pstate.last_phy_ppdu_id = frame.phy_ppdu_id;
            ++stats_.frames_valid;
            frames.push_back(std::move(frame));
        }
    }
}

void CSIParser::reset() {
    pending_.clear();
    held_ = CSIData{};
    has_held_ = false;
    has_last_wmi_ = false;
    last_wmi_mac_.clear();
    last_wmi_ns_ = 0;
    peer_states_.clear();
    stats_ = Stats{};
}

bool CSIParser::decodeRecord(const uint8_t *record, size_t size,
                             CSIData &frame) {
    if (size < kRelayHeaderSize + kMinimumCfrHeaderSize + 4)
        return false;

    const uint32_t metadata_size = readU32(record + 10);
    const size_t cfr_offset = kRelayHeaderSize + metadata_size;
    if (metadata_size > kMaximumMetadataSize || cfr_offset > size ||
        size - cfr_offset < kMinimumCfrHeaderSize + 4)
        return false;

    const uint8_t *cfr_header = record + cfr_offset;
    const size_t cfr_header_size = static_cast<size_t>(cfr_header[7]) * 4;
    const uint32_t payload_size = readU32(cfr_header + 8);
    const uint8_t chain_count = cfr_header[18];
    if (cfr_header_size < kMinimumCfrHeaderSize ||
        cfr_header_size > size - cfr_offset - 4 ||
        payload_size > size - cfr_offset - cfr_header_size - 4 ||
        chain_count == 0 || chain_count > 8 || payload_size == 0 ||
        payload_size % (4 * chain_count) != 0)
        return false;

    frame.timestamp_ns = readU64(record + 14);
    frame.raw_chip_tsf_us = readU64(cfr_header + 82);
    frame.chip_tsf_us = frame.raw_chip_tsf_us;
    frame.phy_ppdu_id = readU16(cfr_header + 16);
    frame.num_chains = chain_count;
    frame.nss = cfr_header[19];
    frame.channel_bw = cfr_header[20];
    frame.packet_bw = cfr_header[21];
    frame.subband_mask = readU16(cfr_header + 54);
    frame.is_partial_bw = false;
    frame.doppler_b23_usable = true;
    frame.usable_20mhz_block = -1;
    frame.partial_bw_reasons = CSIData::kPartialNone;
    frame.has_zero_rxmeta = false;
    frame.has_wmi_rxmeta = false;

    char ap_mac_buf[18]{};
    std::snprintf(ap_mac_buf, sizeof(ap_mac_buf), "%02x:%02x:%02x:%02x:%02x:%02x",
                  cfr_header[76], cfr_header[77], cfr_header[78],
                  cfr_header[79], cfr_header[80], cfr_header[81]);
    frame.ap_mac = ap_mac_buf;

    // Peer (TX client) MAC trong ath12k cfr_capture0 nằm tại meta[8..13] (byte 30..35 kể từ đầu relay record),
    // còn cfr_header[76..81] là BSSID của Router AP. Fallback về ap_mac nếu record thiếu metadata.
    if (metadata_size >= 14) {
        const uint8_t *meta = record + kRelayHeaderSize;
        char peer_mac_buf[18]{};
        std::snprintf(peer_mac_buf, sizeof(peer_mac_buf), "%02x:%02x:%02x:%02x:%02x:%02x",
                      meta[8], meta[9], meta[10], meta[11], meta[12], meta[13]);
        frame.peer_mac = peer_mac_buf;
    } else {
        frame.peer_mac = frame.ap_mac;
    }

    if (metadata_size >= 70) {
        const uint8_t *meta = record + kRelayHeaderSize;
        const uint32_t cr7 = readU32(meta + 42);
        if ((cr7 >> 24) == 0xC0) {
            frame.has_wmi_rxmeta = true;
            const uint8_t raw_rssi = cr7 & 0xFF;
            if (raw_rssi > 0) {
                // Qualcomm ath12k: raw_rssi là SNR (dB so với sàn nhiễu noise floor -95 dBm)
                // RSSI thực tế (dBm) = raw_rssi - 95 dBm
                frame.rssi_comb_db = static_cast<int8_t>(static_cast<int>(raw_rssi) - 95);
            }
        } else if (frame.channel_bw == 2 &&
                   meta[14] == 0 && meta[15] == 0 && meta[16] == 0 && meta[17] == 0) {
            // Thiếu WMI RxMeta -> kernel giữ nguyên 4 byte meta[14..17] = 0, không kết luận là mất subband
            frame.has_zero_rxmeta = true;
        }
        frame.agc_indices[0] = meta[66];
        frame.agc_indices[1] = meta[67];
        frame.agc_indices[2] = meta[68];
    }

    for (size_t i = 0; i < 5; ++i)
        frame.amplitude_gain_ratio[i] = cfr_header[44 + i];

    const size_t raw_tones = payload_size / (frame.num_chains * 4);
    const uint8_t *payload = cfr_header + cfr_header_size;
    frame.chains.resize(frame.num_chains);

    for (size_t chain_idx = 0; chain_idx < frame.num_chains; ++chain_idx) {
        auto &chain = frame.chains[chain_idx];
        chain.i.resize(raw_tones);
        chain.q.resize(raw_tones);
        chain.amplitudes.resize(raw_tones);
        chain.phases.resize(raw_tones);

        for (size_t tone = 0; tone < raw_tones; ++tone) {
            const size_t byte_idx = (chain_idx * raw_tones + tone) * 4;
            const int16_t ival =
                static_cast<int16_t>(readU16(payload + byte_idx));
            const int16_t qval =
                static_cast<int16_t>(readU16(payload + byte_idx + 2));

            const float f_i = static_cast<float>(ival);
            const float f_q = static_cast<float>(qval);

            chain.i[tone] = ival;
            chain.q[tone] = qval;
            chain.amplitudes[tone] = std::sqrt(f_i * f_i + f_q * f_q);
            chain.phases[tone] = std::atan2(f_q, f_i);
        }
    }

    // Kiểm tra gói khuyết subband / đè block trong payload 212 tone và xác định khả năng dùng Block 2-3 cho Doppler
    if (frame.channel_bw == 2 && raw_tones >= 16) {
        frame.doppler_b23_usable = false;
        frame.usable_20mhz_block = -1;
        if ((frame.subband_mask & 0x0F) != 0x0F) {
            frame.is_partial_bw = true;
            frame.partial_bw_reasons |= CSIData::kPartialMask;
        }

        auto evalChainBlocks = [&](size_t ch_idx, std::array<bool, 4> &dead_out, float &max_q_out) {
            dead_out = {false, false, false, false};
            max_q_out = 0.0f;
            if (ch_idx >= frame.chains.size()) return;
            const auto &amps = frame.chains[ch_idx].amplitudes;
            if (amps.size() < 16) return;
            const size_t q_sz = raw_tones / 4;
            float q_means[4]{};
            for (size_t q = 0; q < 4; ++q) {
                const size_t s = q * q_sz;
                const size_t e = (q == 3) ? raw_tones : ((q + 1) * q_sz);
                float sum = 0.0f;
                for (size_t i = s; i < e; ++i) sum += amps[i];
                q_means[q] = (e > s) ? (sum / static_cast<float>(e - s)) : 0.0f;
                max_q_out = std::max(max_q_out, q_means[q]);
            }
            if (max_q_out > 1.0f) {
                for (size_t q = 0; q < 4; ++q) {
                    if (q_means[q] < 0.08f * max_q_out ||
                        (max_q_out >= 200.0f && q_means[q] < 30.0f)) {
                        dead_out[q] = true;
                    }
                }
            } else {
                dead_out = {true, true, true, true};
            }
        };

        std::array<bool, 4> dead0{false, false, false, false};
        float max_q0 = 0.0f;
        evalChainBlocks(0, dead0, max_q0);
        if (dead0[0] || dead0[1] || dead0[2] || dead0[3]) {
            frame.is_partial_bw = true;
            frame.partial_bw_reasons |= CSIData::kPartialAmp;
        }

        bool has_dup_block = false;
        if (raw_tones == 212 && !frame.chains.empty()) {
            const auto &iv = frame.chains[0].i;
            const auto &qv = frame.chains[0].q;
            for (size_t a = 0; a < 4 && !has_dup_block; ++a) {
                if (dead0[a]) continue;
                for (size_t b = a + 1; b < 4; ++b) {
                    if (dead0[b]) continue;
                    uint64_t diff_ab = 0;
                    uint64_t eng_a = 0;
                    uint64_t eng_b = 0;
                    for (size_t k = 0; k < 53; ++k) {
                        if (k == 26) continue;
                        const size_t ia_idx = a * 53 + k;
                        const size_t ib_idx = b * 53 + k;
                        const int32_t ia = iv[ia_idx], qa = qv[ia_idx];
                        const int32_t ib = iv[ib_idx], qb = qv[ib_idx];
                        diff_ab += static_cast<uint64_t>(std::abs(ia - ib)) +
                                   static_cast<uint64_t>(std::abs(qa - qb));
                        eng_a += static_cast<uint64_t>(std::abs(ia)) +
                                 static_cast<uint64_t>(std::abs(qa));
                        eng_b += static_cast<uint64_t>(std::abs(ib)) +
                                 static_cast<uint64_t>(std::abs(qb));
                    }
                    if (eng_a > 52 && eng_b > 52 && diff_ab * 100ULL <= (eng_a + eng_b)) {
                        has_dup_block = true;
                        break;
                    }
                }
            }
            if (has_dup_block) {
                frame.is_partial_bw = true;
                frame.partial_bw_reasons |= CSIData::kPartialDup;
            }
        }

        // Phương án 2: Chỉ cần đủ 3 chains x 212 tone, không trùng block, và Block 2-3 (t=106..211) sạch trên chain 0 & 1
        std::array<bool, 4> dead1{false, false, false, false};
        float max_q1 = 0.0f;
        const bool check_chain1 = (raw_tones == 212 && frame.chains.size() >= 2);
        if (check_chain1) {
            evalChainBlocks(1, dead1, max_q1);
        }

        if (raw_tones == 212 && frame.chains.size() >= 3 && !has_dup_block &&
            max_q0 > 1.0f && !dead0[2] && !dead0[3] &&
            max_q1 > 1.0f && !dead1[2] && !dead1[3]) {
            frame.doppler_b23_usable = true;
        } else if (raw_tones == 212 && !frame.chains.empty() && !has_dup_block &&
                   max_q0 > 1.0f && (!check_chain1 || max_q1 > 1.0f)) {
            // Cứu subband 20 MHz đơn lẻ sạch (ví dụ STA 5 GHz chỉ phát 20/40 MHz trong container 3x212)
            const uint16_t m4 = frame.subband_mask & 0x0F;
            int8_t preferred_masked = -1;
            int8_t first_clean = -1;
            for (int b = 0; b < 4; ++b) {
                const bool clean0 = !dead0[b];
                const bool clean1 = !check_chain1 || !dead1[b];
                if (!clean0 || !clean1) continue;
                if (first_clean < 0) first_clean = static_cast<int8_t>(b);
                if (preferred_masked < 0 && (m4 & (1u << b)) != 0) {
                    preferred_masked = static_cast<int8_t>(b);
                }
            }
            frame.usable_20mhz_block = (preferred_masked >= 0) ? preferred_masked : first_clean;
        }
    } else if (frame.channel_bw == 1 && raw_tones >= 8) {
        const uint16_t m2 = frame.subband_mask & 0x0F;
        int active_bits = 0;
        for (int b = 0; b < 4; ++b)
            active_bits += (m2 >> b) & 1;
        if (active_bits < 2) {
            frame.is_partial_bw = true;
            frame.partial_bw_reasons |= CSIData::kPartialMask;
        } else if (!frame.chains.empty()) {
            const auto &amps0 = frame.chains[0].amplitudes;
            const size_t half = raw_tones / 2;
            float h0 = 0.0f, h1 = 0.0f;
            for (size_t i = 0; i < half; ++i)
                h0 += amps0[i];
            for (size_t i = half; i < raw_tones; ++i)
                h1 += amps0[i];
            h0 /= static_cast<float>(half);
            h1 /= static_cast<float>(raw_tones - half);
            const float max_h = std::max(h0, h1);
            if (max_h > 1.0f && std::min(h0, h1) < 0.08f * max_h) {
                frame.is_partial_bw = true;
                frame.partial_bw_reasons |= CSIData::kPartialAmp;
            }
        }
    }

    return true;
}