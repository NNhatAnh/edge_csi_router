#include "../src/csi_parser.hpp"
#include "../src/motion.hpp"
#include "../src/pet_human_classifier.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>

namespace {

CSIData makeSynthetic54ToneFrame(uint64_t ts_ns,
                                 bool moving,
                                 float smoothed_rssi_db,
                                 float los_ratio,
                                 float doppler_db,
                                 float doppler_accel_mps2,
                                 size_t perturb_tones,
                                 float perturb_scale,
                                 double scatter_phase_rad) {
    CSIData f;
    f.timestamp_ns = ts_ns;
    f.chip_tsf_us = ts_ns / 1000ULL;
    f.num_chains = 2;
    f.channel_bw = 2;
    f.packet_bw = 2;
    f.rssi_comb_db = static_cast<int8_t>(std::lround(smoothed_rssi_db));
    f.smoothed_rssi_db = smoothed_rssi_db;
    f.csi_los_ratio = los_ratio;
    f.motion_calibrated = true;
    f.presence_detected = moving;
    f.presence_status = moving ? "human_moving" : "empty_room";
    f.doppler_energy_db = doppler_db;
    f.doppler_accel_mps2 = doppler_accel_mps2;
    f.is_partial_bw = false;

    const size_t n_tones = 54;
    f.chains.resize(2);
    for (size_t c = 0; c < 2; ++c) {
        f.chains[c].i.resize(n_tones);
        f.chains[c].q.resize(n_tones);
        f.chains[c].amplitudes.resize(n_tones);
        f.chains[c].phases.resize(n_tones);
    }

    for (size_t k = 0; k < n_tones; ++k) {
        const bool is_null = (k == 26 || k == 53);
        if (is_null) {
            for (size_t c = 0; c < 2; ++c) {
                f.chains[c].i[k] = 0;
                f.chains[c].q[k] = 0;
                f.chains[c].amplitudes[k] = 0.0f;
                f.chains[c].phases[k] = 0.0f;
            }
            continue;
        }

        const float base_amp = 100.0f + 8.0f * std::sin(static_cast<float>(k) * 0.25f);
        const bool perturbed = (k < perturb_tones);
        const float ripple = perturbed
            ? (1.0f + (perturb_scale - 1.0f) * std::sin(static_cast<float>(k) * 0.85f + static_cast<float>(scatter_phase_rad) * 2.0f))
            : 1.0f;
        const float amp0 = base_amp * std::max(0.25f, ripple);
        const float phase0 = 0.3f + 0.04f * static_cast<float>(k) + (perturbed ? static_cast<float>(scatter_phase_rad) : 0.0f);
        const float amp1 = base_amp;
        const float phase1 = 0.1f + 0.04f * static_cast<float>(k);

        f.chains[0].i[k] = static_cast<int16_t>(std::lround(amp0 * std::cos(phase0)));
        f.chains[0].q[k] = static_cast<int16_t>(std::lround(amp0 * std::sin(phase0)));
        f.chains[0].amplitudes[k] = std::hypot(static_cast<float>(f.chains[0].i[k]),
                                               static_cast<float>(f.chains[0].q[k]));
        f.chains[0].phases[k] = std::atan2(static_cast<float>(f.chains[0].q[k]),
                                           static_cast<float>(f.chains[0].i[k]));

        f.chains[1].i[k] = static_cast<int16_t>(std::lround(amp1 * std::cos(phase1)));
        f.chains[1].q[k] = static_cast<int16_t>(std::lround(amp1 * std::sin(phase1)));
        f.chains[1].amplitudes[k] = std::hypot(static_cast<float>(f.chains[1].i[k]),
                                               static_cast<float>(f.chains[1].q[k]));
        f.chains[1].phases[k] = std::atan2(static_cast<float>(f.chains[1].q[k]),
                                           static_cast<float>(f.chains[1].i[k]));
    }
    return f;
}

void testQuietBaselineReturnsNone() {
    PetHumanClassifier clf;
    for (int i = 0; i < 30; ++i) {
        const uint64_t ts = 1000000000ULL + static_cast<uint64_t>(i) * 20000000ULL;
        CSIData f = makeSynthetic54ToneFrame(ts, false, -46.0f, 0.72f, 0.5f, 0.1f, 0, 1.0f, 0.0);
        clf.update(f, 0.04f);
        assert(f.target_class == "none");
        assert(f.human_confidence == 0.0f);
        assert(f.pet_confidence == 0.0f);
    }
    std::cout << "[PASS] testQuietBaselineReturnsNone\n";
}

void testHumanWalkClassification() {
    PetHumanClassifier clf;
    uint64_t ts = 1000000000ULL;

    for (int i = 0; i < 25; ++i) {
        ts += 20000000ULL;
        CSIData f = makeSynthetic54ToneFrame(ts, false, -46.0f, 0.72f, 0.6f, 0.1f, 0, 1.0f, 0.0);
        clf.update(f, 0.05f);
    }

    CSIData last;
    for (int i = 0; i < 80; ++i) {
        ts += 20000000ULL; // 1.6s motion duration + strong shadowing + wide scattering
        const double osc = 0.65 * std::sin(static_cast<double>(i) * 0.45) + 0.4 * std::cos(static_cast<double>(i) * 0.2);
        last = makeSynthetic54ToneFrame(ts, true, -51.0f, 0.50f, 11.0f, 3.2f, 44, 1.65f, osc);
        clf.update(last, 0.42f);
    }

    assert(last.target_class == "human");
    assert(last.human_confidence >= 0.70f);
    assert(last.pet_confidence <= 0.30f);
    assert(last.rssi_drop_db >= 4.0f);
    assert(last.los_drop >= 0.15f);
    assert(last.affected_tone_ratio >= 0.40f);
    assert(last.csi_ratio_scatter >= 0.05f);
    assert(std::fabs(last.doppler_spectral_spread - 0.42f) < 1e-4f);
    assert(last.toJson(false, true).find("\"target_class\":\"human\"") != std::string::npos);

    std::cout << "[PASS] testHumanWalkClassification\n";
}

void testPetDartClassification() {
    PetHumanClassifier clf;
    uint64_t ts = 1000000000ULL;

    for (int i = 0; i < 25; ++i) {
        ts += 20000000ULL;
        CSIData f = makeSynthetic54ToneFrame(ts, false, -46.0f, 0.72f, 0.6f, 0.1f, 0, 1.0f, 0.0);
        clf.update(f, 0.04f);
    }

    CSIData last;
    for (int i = 0; i < 20; ++i) {
        ts += 20000000ULL; // 0.4s dart, low shadowing, narrow perturbed tones, sharp accel spike
        const double osc = 0.08 * std::sin(static_cast<double>(i) * 0.6);
        last = makeSynthetic54ToneFrame(ts, true, -46.2f, 0.71f, 7.5f, 11.5f, 6, 1.45f, osc);
        clf.update(last, 0.10f);
    }

    assert(last.target_class == "pet");
    assert(last.pet_confidence >= 0.65f);
    assert(last.human_confidence <= 0.35f);
    assert(last.rssi_drop_db < 0.8f);

    std::cout << "[PASS] testPetDartClassification\n";
}

void testMultiTxElevationFusion() {
    // 1. High + Low both excited -> human
    {
        PetHumanClassifier::MultiTxInput hi;
        hi.role = "high";
        hi.live = true;
        hi.motion_calibrated = true;
        hi.moving = true;
        hi.energy_db = 7.5f;
        hi.human_confidence = 0.52f;

        PetHumanClassifier::MultiTxInput lo;
        lo.role = "low";
        lo.live = true;
        lo.motion_calibrated = true;
        lo.moving = true;
        lo.energy_db = 8.0f;
        lo.human_confidence = 0.52f;

        auto res = PetHumanClassifier::fuseMultiTx({hi, lo});
        assert(res.target_class == "human");
        assert(res.human_confidence >= 0.75f);
        assert(res.high_low_ratio > 0.90f);
    }

    // 2. Low-only excited while High stays quiet -> pet
    {
        PetHumanClassifier::MultiTxInput hi;
        hi.role = "high";
        hi.live = true;
        hi.motion_calibrated = true;
        hi.moving = false;
        hi.energy_db = 1.2f;
        hi.human_confidence = 0.0f;

        PetHumanClassifier::MultiTxInput lo;
        lo.role = "low";
        lo.live = true;
        lo.motion_calibrated = true;
        lo.moving = true;
        lo.energy_db = 8.5f;
        lo.human_confidence = 0.45f;

        auto res = PetHumanClassifier::fuseMultiTx({hi, lo});
        assert(res.target_class == "pet");
        assert(res.pet_confidence >= 0.70f);
        assert(res.high_low_ratio < 0.30f);
    }

    // 3. Calm room on both -> none
    {
        PetHumanClassifier::MultiTxInput hi{"high", true, true, false, 0.4f, 0.0f, 0.0f, 0.0f};
        PetHumanClassifier::MultiTxInput lo{"low", true, true, false, 0.5f, 0.0f, 0.0f, 0.0f};
        auto res = PetHumanClassifier::fuseMultiTx({hi, lo});
        assert(res.target_class == "none");
    }

    std::cout << "[PASS] testMultiTxElevationFusion\n";
}

void testMotionSpectralSpreadRange() {
    MotionDetector md;
    assert(md.getLatestSpectralSpread(1.2) == 0.0f);

    uint64_t ts = 1000000000ULL;
    for (int i = 0; i < 650; ++i) {
        ts += 4000000ULL; // 250 Hz -> 2.6s total, triggers STFT traces
        const float mod = (i > 250) ? (15.0f * std::sin(2.0f * 3.1415926f * 12.0f * (static_cast<float>(i) / 250.0f))) : 0.0f;
        CSIData f = makeSynthetic54ToneFrame(ts, false, -46.0f, 0.7f, 0.0f, 0.0f, 40, 1.0f + mod * 0.01f, mod * 0.02);
        md.update(f);
    }

    const float spread = md.getLatestSpectralSpread(1.2);
    assert(spread >= 0.0f && spread <= 1.0f);
    std::cout << "[PASS] testMotionSpectralSpreadRange (spread=" << spread << ")\n";
}

} // namespace

int main() {
    testQuietBaselineReturnsNone();
    testHumanWalkClassification();
    testPetDartClassification();
    testMultiTxElevationFusion();
    testMotionSpectralSpreadRange();
    std::cout << "ALL PET_HUMAN_CLASSIFIER TESTS PASSED\n";
    return 0;
}
