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
         << ",\"recovered_rxmeta\":" << (recovered_rxmeta ? "true" : "false")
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

std::string CSIParser::Stats::qualityJson() const {
    std::ostringstream out;
    out << "{";
    bool first = true;
    for (const auto &entry : quality) {
        const auto &q = entry.second;
        if (!first) out << ",";
        first = false;
        out << "\"" << escapeJsonString(entry.first) << "\":{\"seen\":" << q.seen
            << ",\"accepted\":" << q.accepted << ",\"missing\":" << q.missing
            << ",\"low\":" << q.low << ",\"mask\":" << q.mask << ",\"weak\":" << q.weak
            << ",\"invalid_iq\":" << q.invalid_iq << ",\"recovered\":" << q.recovered
            << ",\"expired\":" << q.expired << ",\"ambiguous\":" << q.ambiguous
            << ",\"rejected_aux\":" << q.rejected_aux << "}";
    }
    return out.str() + "}";
}

void CSIParser::setPolicy(const Policy &policy) {
    policy_ = policy;
}

bool CSIParser::feed(const uint8_t *data, size_t size,
                     std::vector<CSIData> &frames) {
    frames.clear();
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
            observeAux(pending_.data() + read_offset, tail_pos + 4 - read_offset, frames);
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
                        observeAux(pending_.data() + g, tail_pos + 4 - g, frames);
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
        if (decodeRecord(pending_.data() + read_offset, record_size, frame)) {
            // The record's own WMI capture event (true peer MAC) follows it; hold the frame
            // until that event arrives or the next CSI record shows it never came.
            if (policy_.recover_aux) {
                frame.relay_order = ++order_;
                latest_ns_ = std::max(latest_ns_, frame.timestamp_ns);
                if (csi_times_.size() >= 128) csi_times_.pop_front();
                csi_times_.push_back(frame.timestamp_ns);
            }
            releaseHeld(frames);
            held_ = std::move(frame);
            has_held_ = true;
        } else {
            ++stats_.frames_incomplete;
        }

        read_offset += record_size;
    }

    drain(frames, false);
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

// ath12k cfr_capture0 writes a WMI peer-capture event (aux record 02 7a 4e cf, host time at
// byte 8, peer MAC at byte 32) next to every CSI record, usually about 0.07 ms after it and
// sometimes just before it. The record's own metadata peer (bytes 30..35) is copied from the
// last WMI event seen, so with two alternating targets almost every frame carried the other
// station's MAC. Each CSI record takes the peer of the WMI event that belongs to it: the next
// one if it arrives within kWmiPairWindowNs, else the previous one if that is within the window,
// else whichever is nearer in time. On a 2-target capture this matched an independent rxmeta
// peer marker on 99.1% of frames (the metadata peer: 7%).
namespace {
constexpr uint64_t kWmiPairWindowNs = 300000;  // 0.3 ms
std::string formatMac(const uint8_t *m) {
    char buf[18]{};
    std::snprintf(buf, sizeof(buf), "%02x:%02x:%02x:%02x:%02x:%02x", m[0], m[1], m[2], m[3], m[4], m[5]);
    return buf;
}
}  // namespace

namespace {
constexpr uint64_t kAuxWaitNs = 5000000;
constexpr size_t kMaxQueued = 32;
}

void CSIParser::observeAux(const uint8_t *r, size_t size, std::vector<CSIData> &frames) {
    if (policy_.recover_aux && size >= 24 && readU32(r + 16) == size - 24) {
        const uint64_t ns = readU64(r + 8);
        latest_ns_ = std::max(latest_ns_, ns);
        if (r[0] == 1 && size == 812) {
            if (aux_.size() >= 128) aux_.pop_front();
            Aux a{++order_, ns, readU32(r + 44), readU16(r + 4), {},
                  {r[49], r[51], r[53]}, r[61]};
            std::copy_n(r + 156, 4, a.sb.begin());
            if (!std::equal(a.sb.begin(), a.sb.end(), r + 720)) a.used = true;
            aux_.push_back(a);
        } else if (r[0] == 2 && size == 140) {
            if (events_.size() >= 128) events_.pop_front();
            events_.push_back({ns, formatMac(r + 32)});
        }
    }
    if (r[0] == 2) pairWmiRecord(r, size, frames);
}

void CSIParser::enqueue(std::vector<CSIData> &frames) {
    if (!policy_.recover_aux) {
        finalizeFrame(std::move(held_), frames);
        return;
    }
    queue_.push_back(std::move(held_));
    drain(frames, false);
}

void CSIParser::drain(std::vector<CSIData> &frames, bool force) {
    while (!queue_.empty()) {
        auto &f = queue_.front();
        if (!force && f.blank_rxmeta && queue_.size() < kMaxQueued &&
            latest_ns_ - f.timestamp_ns < kAuxWaitNs) break;
        if (queue_.size() < kMaxQueued) recover(f);
        else ++stats_.quality[f.peer_mac].expired;
        finalizeFrame(std::move(f), frames);
        queue_.pop_front();
    }
}

void CSIParser::flush(std::vector<CSIData> &frames) {
    frames.clear();
    releaseHeld(frames);
    drain(frames, true);
}

// Require uniqueness in both directions. The normal nearest-event fallback
// remains available for original frames only.
bool CSIParser::confirmPeer(const CSIData &f) {
    auto close = [](uint64_t a, uint64_t b) {
        return (a > b ? a - b : b - a) <= kWmiPairWindowNs;
    };
    PeerEvent *peer = nullptr;
    for (auto &e : events_) {
        if (!close(e.ns, f.timestamp_ns)) continue;
        if (peer || e.used || e.mac != f.peer_mac) return false;
        peer = &e;
    }
    if (!peer || std::count_if(csi_times_.begin(), csi_times_.end(),
        [&](uint64_t t) { return close(t, peer->ns); }) != 1) return false;
    peer->used = true;
    return true;
}

void CSIParser::recover(CSIData &f) {
    if (!f.blank_rxmeta && !f.has_wmi_rxmeta) return;
    auto &q = stats_.quality[f.peer_mac];
    Aux *match = nullptr;
    for (auto &a : aux_) {
        const uint32_t dt = static_cast<uint32_t>(f.raw_chip_tsf_us) - a.ts;
        if (a.ppdu != f.phy_ppdu_id || (dt != 32 && dt != 33)) continue;
        if (match) {
            if (f.blank_rxmeta) ++q.ambiguous;
            return;
        }
        match = &a;
    }
    if (!f.blank_rxmeta) {
        if (match && f.channel_bw == 2 && f.packet_bw == 0 && f.num_chains == 3 &&
            f.tonesPerChain() == 212) {
            layout_verified_ = !match->used && match->sb == f.subband_bytes &&
                match->rssi == f.rssi_comb_db + 95 &&
                std::equal(match->agc.begin(), match->agc.end(), f.agc_indices);
            match->used = true;
        }
        return;
    }
    if (!match || match->ns <= f.timestamp_ns || match->ns - f.timestamp_ns > kAuxWaitNs) {
        ++q.expired;
        return;
    }
    if (!layout_verified_ || match->used || match->order <= f.relay_order) {
        ++q.rejected_aux;
        return;
    }
    match->used = true;
    if (!confirmPeer(f)) {
        ++q.ambiguous;
        return;
    }
    f.subband_bytes = match->sb;
    f.low_subband = *std::min_element(match->sb.begin(), match->sb.end()) < 18;
    if (!f.raw_chip_tsf_us || f.low_subband || f.weak_quarter || f.invalid_iq ||
        (f.subband_mask & 15) != 15 || !match->rssi || match->rssi >= 95 ||
        *std::max_element(match->sb.begin(), match->sb.end()) >= 128) {
        ++q.rejected_aux;
        return;
    }
    f.rssi_comb_db = static_cast<int8_t>(match->rssi - 95);
    std::copy(match->agc.begin(), match->agc.end(), f.agc_indices);
    f.recovered_rxmeta = true;
    f.is_partial_bw = false;
}

void CSIParser::pairWmiRecord(const uint8_t *record, size_t size, std::vector<CSIData> &frames) {
    if (size < 38)
        return;
    const uint64_t wmi_ns = readU64(record + 8);
    const std::string wmi_mac = formatMac(record + 32);
    if (has_held_) {
        const uint64_t csi_ns = held_.timestamp_ns;
        const uint64_t next_gap = wmi_ns >= csi_ns ? wmi_ns - csi_ns : 0;
        const bool prev_ok = has_last_wmi_ && csi_ns >= last_wmi_ns_;
        const uint64_t prev_gap = prev_ok ? csi_ns - last_wmi_ns_ : UINT64_MAX;
        const bool take_next = next_gap <= kWmiPairWindowNs ||
                               (prev_gap > kWmiPairWindowNs && next_gap <= prev_gap);
        assignPeer(take_next ? wmi_mac : last_wmi_mac_);
        has_held_ = false;
        enqueue(frames);
    }
    last_wmi_mac_ = wmi_mac;
    last_wmi_ns_ = wmi_ns;
    has_last_wmi_ = true;
}

void CSIParser::releaseHeld(std::vector<CSIData> &frames) {
    if (!has_held_)
        return;
    has_held_ = false;
    // No WMI event before the next CSI record: its event came first, so it is the last one seen.
    if (has_last_wmi_)
        assignPeer(last_wmi_mac_);
    else
        ++stats_.frames_unpaired;  // no WMI at all: keep the metadata peer
    enqueue(frames);
}

void CSIParser::assignPeer(const std::string &mac) {
    ++stats_.frames_wmi_paired;
    if (!macEqualsIgnoreCase(held_.peer_mac, mac)) {
        ++stats_.frames_relabelled;
        held_.peer_mac = mac;
    }
}

void CSIParser::finalizeFrame(CSIData &&frame, std::vector<CSIData> &frames) {
    auto &q = stats_.quality[frame.peer_mac];
    ++q.seen;
    q.missing += !frame.has_wmi_rxmeta;
    q.low += frame.low_subband;
    q.mask += frame.channel_bw == 2 && (frame.subband_mask & 15) != 15;
    q.weak += frame.weak_quarter;
    q.invalid_iq += frame.invalid_iq;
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
    if (accept && policy_.require_complete_meta && !frame.has_wmi_rxmeta && !frame.recovered_rxmeta) {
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
        const uint64_t raw_tsf = frame.raw_chip_tsf_us;
        if (frame.recovered_rxmeta && pstate.has_last_tsf && raw_tsf <= pstate.last_raw_tsf_us) {
            ++q.rejected_aux;
            ++stats_.frames_incomplete;
            return;
        }
        if (pstate.has_last_tsf) {
            if (raw_tsf == pstate.last_raw_tsf_us &&
                frame.phy_ppdu_id == pstate.last_phy_ppdu_id) {
                ++stats_.tsf_duplicates;
                if (policy_.deduplicate_tsf) {
                    accept = false;
                }
            } else if (raw_tsf + 1000000ULL < pstate.last_raw_tsf_us) {
                // Hardware TSF reset/rollover -> preserve strictly monotonic progression
                pstate.tsf_offset_us = pstate.last_monotonic_tsf_us + 1000ULL - raw_tsf;
                ++stats_.tsf_resets;
            }
        }
        if (accept) {
            const uint64_t corrected_tsf = raw_tsf + pstate.tsf_offset_us;
            frame.chip_tsf_us = corrected_tsf;
            pstate.has_last_tsf = true;
            pstate.last_raw_tsf_us = raw_tsf;
            pstate.last_monotonic_tsf_us = corrected_tsf;
            pstate.last_phy_ppdu_id = frame.phy_ppdu_id;
            q.recovered += frame.recovered_rxmeta;
            ++q.accepted;
            ++stats_.frames_valid;
            frames.push_back(std::move(frame));
        }
    }
}

void CSIParser::reset() {
    pending_.clear();
    order_ = 0;
    events_.clear();
    csi_times_.clear();
    aux_.clear();
    queue_.clear();
    latest_ns_ = 0;
    layout_verified_ = false;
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
    PeerParserState &pstate = peer_states_[frame.peer_mac];

    bool has_low_subband_snr = false;
    if (metadata_size >= 70) {
        const uint8_t *meta = record + kRelayHeaderSize;
        std::copy_n(meta + 14, 4, frame.subband_bytes.begin());
        frame.blank_rxmeta = metadata_size == 93 && cfr_header_size == 120 &&
            frame.channel_bw == 2 && frame.packet_bw == 0 && chain_count == 3 && payload_size == 2544 &&
            std::all_of(meta + 14, meta + 70, [](uint8_t v) { return v == 0; });
        if (frame.channel_bw == 2) {
            for (size_t sb = 0; sb < 4; ++sb) {
                if (meta[14 + sb] < 18) {
                    has_low_subband_snr = true;
                    break;
                }
            }
        }
        const uint32_t cr7 = readU32(meta + 42);
        if ((cr7 >> 24) == 0xC0) {
            frame.has_wmi_rxmeta = true;
            const uint8_t raw_rssi = cr7 & 0xFF;
            if (raw_rssi > 0) {
                // Qualcomm ath12k: raw_rssi là SNR (dB so với sàn nhiễu noise floor -95 dBm)
                // Càng gần router thì tín hiệu càng mạnh (raw_rssi càng cao: ví dụ 65 ở 0.3m, 51 ở 1.5m, 38 ở 3m)
                // RSSI thực tế (dBm) = raw_rssi - 95 dBm
                frame.rssi_comb_db = static_cast<int8_t>(static_cast<int>(raw_rssi) - 95);
                pstate.last_valid_rssi_db = frame.rssi_comb_db;
            } else if (pstate.last_valid_rssi_db < 0) {
                frame.rssi_comb_db = pstate.last_valid_rssi_db;
            }
        } else if (pstate.last_valid_rssi_db < 0) {
            // Giữ mức RSSI hợp lệ gần nhất theo từng peer khi driver chưa kịp ghép WMI RxStatus
            frame.rssi_comb_db = pstate.last_valid_rssi_db;
        }
        frame.agc_indices[0] = meta[66];
        frame.agc_indices[1] = meta[67];
        frame.agc_indices[2] = meta[68];
    } else if (pstate.last_valid_rssi_db < 0) {
        frame.rssi_comb_db = pstate.last_valid_rssi_db;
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

    frame.low_subband = frame.has_wmi_rxmeta && has_low_subband_snr;
    for (size_t c = 0; c < std::min<size_t>(2, frame.chains.size()); ++c) {
        bool signal = false;
        for (size_t t = 0; t < raw_tones; t += 8)
            signal |= frame.chains[c].amplitudes[t] > 1.0f;
        frame.invalid_iq |= !signal;
    }
    // Kiểm tra gói khuyết subband 20/40 MHz bị đệm giả đủ 212 tone (gây gai đột biến)
    if (frame.channel_bw == 2 && raw_tones >= 16) {
        if ((frame.subband_mask & 0x0F) != 0x0F || has_low_subband_snr) {
            frame.is_partial_bw = true;
        }
        if (!frame.chains.empty()) {
            const auto &amps0 = frame.chains[0].amplitudes;
            const size_t q_sz = raw_tones / 4;
            float q_means[4]{};
            float max_q = 0.0f;
            for (size_t q = 0; q < 4; ++q) {
                const size_t s = q * q_sz;
                const size_t e = (q == 3) ? raw_tones : ((q + 1) * q_sz);
                float sum = 0.0f;
                for (size_t i = s; i < e; ++i)
                    sum += amps0[i];
                q_means[q] = (e > s) ? (sum / static_cast<float>(e - s)) : 0.0f;
                max_q = std::max(max_q, q_means[q]);
            }
            if (max_q > 1.0f) {
                for (size_t q = 0; q < 4; ++q) {
                    if (q_means[q] < 0.15f * max_q) {
                        frame.weak_quarter = true;
                        frame.is_partial_bw = true;
                        break;
                    }
                }
            }
        }
    } else if (frame.channel_bw == 1 && raw_tones >= 8) {
        const uint16_t m2 = frame.subband_mask & 0x0F;
        int active_bits = 0;
        for (int b = 0; b < 4; ++b)
            active_bits += (m2 >> b) & 1;
        if (active_bits < 2) {
            frame.is_partial_bw = true;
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
            if (max_h > 1.0f && std::min(h0, h1) < 0.15f * max_h)
                frame.is_partial_bw = true;
        }
    }

    return true;
}