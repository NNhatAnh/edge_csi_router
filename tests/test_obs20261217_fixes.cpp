#include "csi_parser.hpp"
#include "motion.hpp"
#include "prober.hpp"
#include "cfr_controller.hpp"
#include "distance_estimator.hpp"
#include "link_stability_estimator.hpp"
#include "web_server.hpp"
#include "fall/fall_detector.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <deque>
#include <fstream>
#include <iostream>
#include <vector>

namespace {
void putU16(uint8_t *p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFF);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
}
void putU32(uint8_t *p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFF);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
    p[2] = static_cast<uint8_t>((v >> 16) & 0xFF);
    p[3] = static_cast<uint8_t>((v >> 24) & 0xFF);
}
void putU64(uint8_t *p, uint64_t v) {
    putU32(p, static_cast<uint32_t>(v & 0xFFFFFFFFULL));
    putU32(p + 4, static_cast<uint32_t>((v >> 32) & 0xFFFFFFFFULL));
}

// Build a valid ath12k cfr_capture0 relay record (3 chains x 212 tones) with selectable active blocks mask
std::vector<uint8_t> makeRelay80MHzRecord(uint64_t tsf_us, uint64_t ts_ns, uint16_t ppdu_id,
                                          uint16_t subband_mask, uint8_t pkt_bw,
                                          int active_block_mask, bool dup_blocks, float scale = 1.0f) {
    const uint32_t meta_sz = 70;
    const uint8_t cfr_hdr_words = 23; // 92 bytes >= 90
    const size_t cfr_hdr_sz = cfr_hdr_words * 4;
    const size_t chains = 3;
    const size_t tones = 212;
    const uint32_t payload_sz = static_cast<uint32_t>(chains * tones * 4);
    const size_t total = 22 + meta_sz + cfr_hdr_sz + payload_sz + 4;
    std::vector<uint8_t> buf(total, 0);

    // Relay header [0..21]
    buf[0] = 0xaf; buf[1] = 0xbe; buf[2] = 0xad; buf[3] = 0xde;
    putU32(&buf[10], meta_sz);
    putU64(&buf[14], ts_ns);

    // Metadata [22..91]
    uint8_t *meta = &buf[22];
    meta[8] = 0xc4; meta[9] = 0x2c; meta[10] = 0x7b;
    meta[11] = 0xa8; meta[12] = 0x34; meta[13] = 0x99;
    putU32(meta + 42, 0xC0000038U); // valid WMI RXMETA (-39 dBm)
    meta[66] = 12; meta[67] = 13; meta[68] = 14;

    // CFR header [92..183]
    uint8_t *hdr = &buf[22 + meta_sz];
    hdr[0] = 0xba; hdr[1] = 0x00; hdr[2] = 0xde; hdr[3] = 0xc0;
    hdr[7] = cfr_hdr_words;
    putU32(hdr + 8, payload_sz);
    putU16(hdr + 16, ppdu_id);
    hdr[18] = static_cast<uint8_t>(chains);
    hdr[19] = 1; // nss
    hdr[20] = 2; // channel_bw = 80 MHz
    hdr[21] = pkt_bw;
    putU16(hdr + 54, subband_mask);
    hdr[76] = 0x00; hdr[77] = 0x03; hdr[78] = 0x7f;
    hdr[79] = 0x12; hdr[80] = 0x0e; hdr[81] = 0xc3;
    putU64(hdr + 82, tsf_us);

    // Payload: 3 chains x 212 tones
    uint8_t *pl = hdr + cfr_hdr_sz;
    for (size_t c = 0; c < chains; ++c) {
        for (size_t t = 0; t < tones; ++t) {
            const int blk = static_cast<int>(t / 53);
            const size_t k = t % 53;
            int16_t iv = 0, qv = 0;
            if ((active_block_mask & (1 << blk)) != 0 && k != 26) {
                const float base_amp = (dup_blocks ? 1100.0f : (900.0f + blk * 75.0f + c * 40.0f + (k % 9) * 15.0f)) * scale;
                const float angle = dup_blocks ? 0.3f : (0.15f * k + 0.4f * c + 0.7f * blk);
                iv = static_cast<int16_t>(base_amp * std::cos(angle));
                qv = static_cast<int16_t>(base_amp * std::sin(angle));
            }
            const size_t off = (c * tones + t) * 4;
            putU16(pl + off, static_cast<uint16_t>(iv));
            putU16(pl + off + 2, static_cast<uint16_t>(qv));
        }
    }

    // End magic
    buf[total - 4] = 0xad; buf[total - 3] = 0xde; buf[total - 2] = 0xaf; buf[total - 1] = 0xbe;
    return buf;
}
} // namespace

struct ProberBackoffTestAccess {
    static void pushPending(ActiveProber &p, uint16_t seq, const std::string &ip, uint64_t sent_ns) {
        std::lock_guard<std::mutex> lock(p.mutex_);
        p.pending_pings_.push_back({seq, ip, sent_ns});
    }
    static size_t pendingSize(ActiveProber &p) {
        std::lock_guard<std::mutex> lock(p.mutex_);
        return p.pending_pings_.size();
    }
    static void runExpire(ActiveProber &p, uint64_t now_ns) { p.expireTimeouts(now_ns); }
    static void triggerTimeout(ActiveProber &p, const std::string &ip, uint64_t now_ns) {
        std::lock_guard<std::mutex> lock(p.mutex_);
        p.recordTimeoutLocked(ip, now_ns);
    }
    static void triggerArpReply(ActiveProber &p, const std::string &ip, const std::string &mac, uint64_t now_ns) {
        std::lock_guard<std::mutex> lock(p.mutex_);
        p.recordArpReplyLocked(ip, mac, now_ns);
    }
    static void triggerIcmpReply(ActiveProber &p, const std::string &ip, double rtt_ms, uint64_t now_ns) {
        std::lock_guard<std::mutex> lock(p.mutex_);
        p.recordReplyLocked(ip, rtt_ms, now_ns);
    }
};

static void testSingleSubbandRescueAndStrictMode() {
    // 1A. Cam .114 5 GHz (3x212, subband_mask=4, only Block 2 live) with !strict_80mhz + mixed 8% B2-B3
    CSIParser parser;
    CSIParser::Policy pol;
    pol.require_80mhz_3x212 = false;
    parser.setPolicy(pol);

    MotionDetector motion;
    fall::FallDetector fall_v11;
    fall::FallConfig fcfg;
    fcfg.doppler_gate = false;
    std::string ferr;
    assert(fall_v11.init("models/defallnet_v11.bin", fcfg, ferr));
    int v11_valid_wins = 0;
    fall_v11.setWindowCallback([&](const fall::WindowResult &r) {
        if (r.valid) {
            assert(std::isfinite(r.prob_raw));
            ++v11_valid_wins;
        }
    });

    const uint64_t t0_ns = 1000000000000ULL;
    std::vector<CSIData> decoded;
    for (int i = 0; i < 650; ++i) {
        const bool occasional_b23 = (i % 12 == 5); // ~8.3% matching session-audit-utc 13/160
        const uint16_t mask = occasional_b23 ? 0x0C : 0x04;
        const int live_blocks = occasional_b23 ? 0x0C : 0x04;
        const float mod = 1.0f + 0.12f * std::sin(0.01 * i * 2.0 * 3.14159 * 6.0);
        auto rec = makeRelay80MHzRecord(1000000ULL + i * 10000ULL,
                                        t0_ns + i * 10000000ULL,
                                        static_cast<uint16_t>(100 + i),
                                        mask, 0, live_blocks, false, mod);
        std::vector<CSIData> batch;
        parser.feed(rec.data(), rec.size(), batch);
        for (auto &f : batch) decoded.push_back(std::move(f));
    }
    std::vector<CSIData> tail;
    parser.flush(tail);
    for (auto &f : tail) decoded.push_back(std::move(f));

    assert(decoded.size() == 650);
    const auto pstats = parser.getStats();
    assert(pstats.frames_valid == 650);
    assert(pstats.frames_partial_bw_single_sb_rescued > 580);
    assert(pstats.frames_partial_bw_b23_rescued > 45);

    bool ever_doppler_ready = false;
    double last_pushed_t = -1.0;
    std::vector<MotionDetector::SharedFrontendFrame> shared_w;
    size_t idx = 0;
    for (auto &f : decoded) {
        f.csi_frequency_mhz = 5210.0f;
        motion.update(f);
        if (f.doppler_ready) ever_doppler_ready = true;
        if ((++idx) % 25 == 0) {
            motion.getShared100HzWindow(5.5, shared_w);
            for (const auto &sf : shared_w) {
                if (sf.t_sec > last_pushed_t + 1.0e-5) {
                    last_pushed_t = sf.t_sec;
                    fall_v11.pushSyncShared100Hz(sf.t_sec, sf.a42, true);
                }
            }
        }
    }
    assert(ever_doppler_ready);
    assert(decoded.back().doppler_ready && decoded.back().motion_window_samples >= 32);

    motion.getShared100HzWindow(5.5, shared_w);
    assert(shared_w.size() >= 500);
    assert(v11_valid_wins >= 1);

    // 1B. Duplicate block corrupted 3x212 must stay blocked
    CSIParser dup_parser;
    auto dup_rec = makeRelay80MHzRecord(2000000ULL, t0_ns, 1, 0x0F, 2, 0x0F, true, 1.0f);
    std::vector<CSIData> dup_out;
    dup_parser.feed(dup_rec.data(), dup_rec.size(), dup_out);
    dup_parser.flush(tail);
    if (!tail.empty()) dup_out.push_back(std::move(tail.front()));
    assert(dup_out.size() == 1);
    assert(!dup_out[0].doppler_b23_usable);
    assert(dup_out[0].usable_20mhz_block == -1);

    // 1C. Dataset profile (strict_80mhz = require_80mhz_3x212 = true) must still drop subband_mask=4
    CSIParser strict_parser;
    CSIParser::Policy strict_pol;
    strict_pol.require_80mhz_3x212 = true;
    strict_parser.setPolicy(strict_pol);
    auto part_rec = makeRelay80MHzRecord(3000000ULL, t0_ns, 2, 0x04, 0, 0x04, false, 1.0f);
    std::vector<CSIData> strict_out;
    strict_parser.feed(part_rec.data(), part_rec.size(), strict_out);
    strict_parser.flush(tail);
    assert(strict_out.empty() && tail.empty());
    assert(strict_parser.getStats().frames_valid == 0);

    // 1D. Phone .218 (98.7% full 80 MHz + 1.3% single-subband outlier) stays calibrated in 212-tone mode
    MotionDetector phone_motion;
    bool phone_doppler_ready = false;
    for (int i = 0; i < 300; ++i) {
        const bool outlier = (i == 220 || i == 255);
        const uint16_t mask = outlier ? 0x04 : 0x0F;
        const int live = outlier ? 0x04 : 0x0F;
        auto rec = makeRelay80MHzRecord(4000000ULL + i * 10000ULL,
                                        t0_ns + i * 10000000ULL,
                                        static_cast<uint16_t>(200 + i),
                                        mask, outlier ? 0 : 2, live, false, 1.0f);
        CSIParser tp;
        std::vector<CSIData> tout;
        tp.feed(rec.data(), rec.size(), tout);
        tp.flush(tail);
        for (auto &t : tail) tout.push_back(std::move(t));
        assert(tout.size() == 1);
        tout[0].csi_frequency_mhz = 5210.0f;
        phone_motion.update(tout[0]);
        if (tout[0].doppler_ready) phone_doppler_ready = true;
    }
    assert(phone_doppler_ready);
    std::vector<MotionDetector::SharedFrontendFrame> phone_shared;
    phone_motion.getShared100HzWindow(5.5, phone_shared);
    assert(phone_shared.size() >= 150);

    std::cout << "[PASS] testSingleSubbandRescueAndStrictMode\n";
}

static void testProberCsiAndArpAwareness() {
    ActiveProber prober("br-lan");
    prober.setMultiConfig(true, {{"192.168.5.114", "C4:2C:7B:A8:34:99"}}, 10, "mixed");

    const uint64_t t0 = 50000000000ULL;
    // 2a. Timeout window is 1500 ms -> pending ping at 700 ms must NOT expire (fixes 662 ms drops)
    ProberBackoffTestAccess::pushPending(prober, 101, "192.168.5.114", t0);
    ProberBackoffTestAccess::runExpire(prober, t0 + 700000000ULL);
    assert(ProberBackoffTestAccess::pendingSize(prober) == 1);
    assert(prober.getStatus(false).timeouts == 0);

    // Expiring past 1500 ms counts timeout
    ProberBackoffTestAccess::runExpire(prober, t0 + 1600000000ULL);
    assert(ProberBackoffTestAccess::pendingSize(prober) == 0);
    assert(prober.getStatus(false).timeouts == 1);

    // 2b. Fresh CSI activity (<= 400 ms) keeps backoff_level == 0 even after 15 ICMP timeouts
    prober.notifyCsiActivity("C4:2C:7B:A8:34:99", "192.168.5.114", t0 + 2000000000ULL);
    for (int i = 0; i < 15; ++i) {
        ProberBackoffTestAccess::triggerTimeout(prober, "192.168.5.114", t0 + 2200000000ULL);
    }
    auto st = prober.getStatus(false);
    assert(st.target_stats.size() == 1);
    assert(st.target_stats[0].backoff_level == 0);
    assert(st.target_stats[0].effective_interval_ms == 10);

    // 2c. When CSI & ARP both become stale, timeouts enter backoff level 1
    const uint64_t t_dead = t0 + 5000000000ULL;
    for (int i = 0; i < 6; ++i) {
        ProberBackoffTestAccess::triggerTimeout(prober, "192.168.5.114", t_dead + i * 10000000ULL);
    }
    st = prober.getStatus(false);
    assert(st.target_stats[0].backoff_level == 1);

    // 2d. Receiving an ARP reply immediately recovers backoff_level to 0
    ProberBackoffTestAccess::triggerArpReply(prober, "192.168.5.114", "C4:2C:7B:A8:34:99", t_dead + 100000000ULL);
    st = prober.getStatus(false);
    assert(st.target_stats[0].backoff_level == 0);
    assert(st.target_stats[0].effective_interval_ms == 10);

    std::cout << "[PASS] testProberCsiAndArpAwareness\n";
}

static void testSlidingWindowFps() {
    std::deque<uint64_t> times;
    const uint64_t t0 = 10000000000ULL;
    // Burst of 10 packets 10 ms apart (t = 0..90 ms)
    for (int i = 0; i < 10; ++i) {
        times.push_back(t0 + static_cast<uint64_t>(i) * 10000000ULL);
    }
    const double fps_burst = WebServer::computeSlidingFps(times, t0 + 90000000ULL);
    assert(fps_burst >= 90.0 && fps_burst <= 110.0);

    // After 1.90 s of silence, sliding FPS must drop to ~5.26 FPS (NOT stuck at ~100 FPS!)
    const double fps_decay = WebServer::computeSlidingFps(times, t0 + 1900000000ULL);
    assert(fps_decay > 4.5 && fps_decay < 6.0);

    // After > 2.0 s of silence, sliding FPS must drop to 0.0
    const double fps_zero = WebServer::computeSlidingFps(times, t0 + 2150000000ULL);
    assert(fps_zero == 0.0);

    // Steady 80 Hz stream over 2.5 s -> ~80 FPS
    std::deque<uint64_t> steady;
    for (int i = 0; i < 200; ++i) {
        const uint64_t t = t0 + static_cast<uint64_t>(i) * 12500000ULL;
        steady.push_back(t);
        WebServer::computeSlidingFps(steady, t);
    }
    const double fps_steady = WebServer::computeSlidingFps(steady, t0 + 200ULL * 12500000ULL);
    assert(fps_steady >= 78.0 && fps_steady <= 82.0);

    std::cout << "[PASS] testSlidingWindowFps (burst->decay=" << fps_decay << ", steady=" << fps_steady << ")\n";
}

struct WebServerTestAccess {
    static CSIData runProcessFrame(WebServer &ws, const CSIData &input) {
        auto ctx = ws.getOrCreateDeviceContext(input.peer_mac, "192.168.5.114", "phy00.0-0", "cam");
        ws.processDeviceFrame(ctx, input);
        std::lock_guard<std::mutex> lock(ctx->state_mutex);
        return ctx->latest_frame;
    }
};

static void testDownstream54ToneAndMultiTxAndPhymode() {
    // 4a. makeRescued20MHzSubbandFrame preserves 54 tones of i, q, amplitudes, phases
    CSIParser p;
    auto rec = makeRelay80MHzRecord(5000000ULL, 1000000000000ULL, 77, 0x04, 0, 0x04, false, 1.0f);
    std::vector<CSIData> frames, tail;
    p.feed(rec.data(), rec.size(), frames);
    p.flush(tail);
    for (auto &t : tail) frames.push_back(std::move(t));
    assert(frames.size() == 1);
    frames[0].csi_frequency_mhz = 5210.0f;
    assert(frames[0].tonesPerChain() == 212);
    assert(frames[0].usable_20mhz_block == 2);

    CSIData sliced = makeRescued20MHzSubbandFrame(frames[0], 2);
    assert(sliced.channel_bw == 0);
    assert(sliced.tonesPerChain() == 54);
    assert(std::abs(sliced.csi_frequency_mhz - 5220.0f) < 0.01f);
    assert(sliced.chains[0].i.size() == 54 && sliced.chains[0].q.size() == 54 &&
           sliced.chains[0].amplitudes.size() == 54 && sliced.chains[0].phases.size() == 54);
    assert(sliced.chains[0].amplitudes[26] == 0.0f && sliced.chains[0].amplitudes[53] == 0.0f);
    assert(sliced.chains[0].amplitudes[0] > 100.0f);

    // 4b. DistanceEstimator Rician-K is NOT crushed to floor 0.2 by 159 zero tones when using view54
    DistanceEstimator dist_raw, dist_clean;
    dist_raw.setFrequencyMHz(5210.0f);
    dist_clean.setFrequencyMHz(5210.0f);
    CSIData raw_f = frames[0], clean_f = sliced;
    dist_raw.process(raw_f, -45);
    dist_clean.process(clean_f, -45);
    assert(clean_f.csi_rician_k > raw_f.csi_rician_k);

    // 4c. WebServer::processDeviceFrame delivers 54-tone latest_frame to Distance/Link/UI in !strict_80mhz
    CFRController cfr;
    WebServer ws(18080, 19999, "web", nullptr, &cfr);
    CSIData out_ws = WebServerTestAccess::runProcessFrame(ws, frames[0]);
    assert(out_ws.tonesPerChain() == 54);
    assert(out_ws.channel_bw == 0);

    // 4d. Multi-TX bandwidth summarization preserves max active bandwidth (80 MHz) when TX0 falls back
    std::vector<CaptureTargetStatus> tgts(2);
    tgts[0].mac = "C4:2C:7B:A8:34:99";
    tgts[0].requested_bandwidth = 2;
    tgts[0].bandwidth = 0;
    tgts[0].bandwidth_fallback = true;
    tgts[0].cfr_enabled = true;
    tgts[1].mac = "62:DC:59:28:C3:34";
    tgts[1].requested_bandwidth = 2;
    tgts[1].bandwidth = 2;
    tgts[1].bandwidth_fallback = false;
    tgts[1].cfr_enabled = true;
    int bw_sum = -1, req_sum = -1;
    bool fb_sum = false;
    std::string bw_list;
    CFRController::summarizeTargetBandwidths(tgts, bw_sum, req_sum, fb_sum, bw_list);
    assert(bw_sum == 2);
    assert(req_sum == 2);
    assert(fb_sum == true);
    assert(bw_list == "0/2");

    // 4e. hostapd_cli max_STA_phymode parser clamps VHT40/HT20 accurately
    assert(ActiveProber::parseMaxStaPhymodeBw("max_STA_phymode=[11AC][40]") == 1);
    assert(ActiveProber::parseMaxStaPhymodeBw("max_STA_phymode=[11AX][80]") == 2);
    assert(ActiveProber::parseMaxStaPhymodeBw("max_STA_phymode=[11N][20]") == 0);
    assert(ActiveProber::parseMaxStaPhymodeBw("max_STA_phymode=[11BE][320]") == 4);
    assert(ActiveProber::parseMaxStaPhymodeBw("unrelated=foo") == -1);

    std::cout << "[PASS] testDownstream54ToneAndMultiTxAndPhymode (k_raw=" << raw_f.csi_rician_k
              << " k_clean=" << clean_f.csi_rician_k << ")\n";
}

int main() {
    testSingleSubbandRescueAndStrictMode();
    testProberCsiAndArpAwareness();
    testSlidingWindowFps();
    testDownstream54ToneAndMultiTxAndPhymode();
    std::cout << "ALL OBS20261217 FIX TESTS PASSED.\n";
    return 0;
}
