// DeFallNet V1.0 inference in plain C++ (no external libraries).
// Loads defallnet_v1.bin exported by Phat_hien_te_nga/scripts/router_port/export_cpp.py.
#ifndef FALL_DEFALL_MODEL_HPP
#define FALL_DEFALL_MODEL_HPP

#include "fall/defall_features.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace fall {

struct Tensor {
    std::vector<int> dims;
    std::vector<float> data;
};

struct DecisionConfig {
    float tau = 0.40f;
    float refractory_s = 10.0f;
    float gate_coh_db = 0.30f;
    float stream_break_s = 1.5f;
    int rule_m = 2;
    int rule_n = 3;
};

class DeFallModel {
  public:
    bool load(const std::string &path, std::string &error);
    bool loaded() const { return !models_.empty(); }
    size_t ensembleSize() const { return models_.size(); }
    uint32_t modelVersion() const { return model_version_; }
    double carrierHz() const { return carrier_hz_; }
    bool supportsCoherenceGate() const { return cfg_.gate_coh_db > 0.0f; }
    const DecisionConfig &config() const { return cfg_; }
    const FeatureAux &aux() const { return aux_; }
    const std::array<std::array<float, kSegLen>, 3> &templates(size_t m) const { return templates_[m]; }

    // Full V1 path on one window. Returns mean fall probability of the ensemble.
    // Optional outputs (may be null): per-model logits (n_models * 2) and scalars (n_models * 22).
    float infer(const WindowFeatures &feat, std::vector<float> *logits = nullptr,
                std::vector<float> *scalars = nullptr) const;
    // One model forward pass from prepared inputs.
    void forward(size_t m, const std::vector<float> &acf_2d, const std::vector<float> &kin_1d,
                 const std::array<float, kScalarDim> &scalars, float logits[2]) const;

  private:
    using Weights = std::map<std::string, Tensor>;
    const Tensor &w(size_t m, const std::string &name) const;
    std::vector<Weights> models_;
    std::vector<std::array<std::array<float, kSegLen>, 3>> templates_;
    DecisionConfig cfg_;
    FeatureAux aux_;
    int scalar_dim_ = kScalarDim;
    uint32_t model_version_ = 1;
    double carrier_hz_ = 5.2e9;
};

}  // namespace fall

#endif
