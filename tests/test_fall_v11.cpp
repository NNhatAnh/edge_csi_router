#include "csi_parser.hpp"
#include "motion.hpp"
#include "fall/fall_detector.hpp"

#include <cassert>
#include <cmath>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

int main(int argc, char **argv) {
    assert(argc >= 3);
    const std::string v10_path = argv[1];
    const std::string v11_path = argv[2];
    const std::string raw_20_path = (argc >= 4)
        ? argv[3]
        : "/mnt/c/Users/anhnh/nanh/LongAnh/Bao_cao_CSI_20261216/diagnostics/raw_s3_20261216/cfr.bin";

    // 1. Check both model binaries load with exact metadata
    fall::DeFallModel m10, m11;
    std::string err;
    assert(m10.load(v10_path, err));
    assert(m10.modelVersion() == 1);
    assert(std::abs(m10.carrierHz() - 5.2e9) < 1.0);
    assert(std::abs(m10.config().tau - 0.40f) < 1e-5f);
    assert(m10.supportsCoherenceGate());

    assert(m11.load(v11_path, err));
    assert(m11.modelVersion() == 2);
    assert(std::abs(m11.carrierHz() - 2.412e9) < 1.0);
    assert(std::abs(m11.config().tau - 0.50f) < 1e-5f);
    assert(!m11.supportsCoherenceGate());
    assert(m11.ensembleSize() == 1);

    // 2. Verify carrier_hz scaling between 5.2 GHz (V1.0) and 2.412 GHz (V1.1)
    std::vector<float> win(500 * fall::kCols, 0.0f);
    for (int r = 0; r < 500; ++r) {
        double env = (r >= 200 && r <= 270) ? 4.0 : 0.15;
        double sig = env * std::sin(2.0 * 3.14159265358979323846 * 12.0 * (r * 0.01));
        for (int c = 0; c < fall::kCols; ++c) {
            win[static_cast<size_t>(r * fall::kCols + c)] = static_cast<float>(sig + 0.05 * ((c % 5) - 2));
        }
    }
    fall::WindowFeatures f10, f11;
    fall::extractWindowFeatures(win, m10.aux(), f10, m10.carrierHz());
    fall::extractWindowFeatures(win, m11.aux(), f11, m11.carrierHz());
    float p10 = m10.infer(f10);
    float p11 = m11.infer(f11);
    assert(std::isfinite(p10) && p10 >= 0.0f && p10 <= 1.0f);
    assert(std::isfinite(p11) && p11 >= 0.0f && p11 <= 1.0f);
    // Lower carrier frequency yields larger velocity estimates at identical Doppler lag
    assert(f11.kin_1d[45] > f10.kin_1d[45] || f11.kin_1d[44] >= f10.kin_1d[44]);

    // 3. Replay real 20MHz ESP32-S3 capture through MotionDetector::getShared100HzWindow -> FallDetector V1.1
    std::ifstream in(raw_20_path, std::ios::binary);
    assert(in.is_open());
    CSIParser parser;
    CSIParser::Policy pol;
    pol.deduplicate_tsf = true;
    parser.setPolicy(pol);
    MotionDetector md;
    fall::FallDetector fd;
    fall::FallConfig cfg;
    cfg.doppler_gate = false;
    assert(fd.init(v11_path, cfg, err));

    int valid_wins = 0, alarms = 0;
    fd.setWindowCallback([&](const fall::WindowResult &r) {
        if (r.valid) {
            ++valid_wins;
            assert(std::isfinite(r.prob_raw));
            assert(std::abs(r.score - r.prob_raw) < 1e-6f);
            if (r.alarm) ++alarms;
        }
    });

    double last_pushed_t = -1.0;
    uint8_t buf[32768];
    std::vector<CSIData> frames;
    std::vector<MotionDetector::SharedFrontendFrame> shared;
    size_t packets = 0;
    while (in.read(reinterpret_cast<char *>(buf), sizeof(buf)) || in.gcount() > 0) {
        parser.feed(buf, static_cast<size_t>(in.gcount()), frames);
        for (auto &f : frames) {
            if (f.channel_bw != 0 || f.tonesPerChain() != 54 || f.chains.empty()) continue;
            f.csi_frequency_mhz = 2412.0f;
            md.update(f);
            ++packets;
            if (packets % 25 == 0) {
                md.getShared100HzWindow(5.5, shared);
                for (const auto &sf : shared) {
                    if (sf.t_sec > last_pushed_t + 1.0e-5) {
                        last_pushed_t = sf.t_sec;
                        fd.pushSyncShared100Hz(sf.t_sec, sf.a42, true);
                    }
                }
            }
        }
    }
    md.getShared100HzWindow(5.5, shared);
    for (const auto &sf : shared) {
        if (sf.t_sec > last_pushed_t + 1.0e-5) {
            last_pushed_t = sf.t_sec;
            fd.pushSyncShared100Hz(sf.t_sec, sf.a42, true);
        }
    }

    std::string snap = fd.snapshotJson(10.0);
    assert(valid_wins > 100);
    assert(snap.find("\"model_id\":\"v11\"") != std::string::npos);
    assert(snap.find("\"model\":\"DeFallNet V1.1\"") != std::string::npos);
    assert(snap.find("\"coherence_supported\":false") != std::string::npos);
    assert(snap.find("\"tau\":0.50") != std::string::npos);

    std::cout << "TEST_FALL_V11 PASS: valid_wins=" << valid_wins
              << " alarms_quiet_nogate=" << alarms
              << " synth_p10=" << p10 << " synth_p11=" << p11 << "\n";
    return 0;
}
