// Streaming 42-subcarrier CSI front-end for DeFallNet V1.0 (C++ port of
// Phat_hien_te_nga/src/stream_frontend.py). Every packet is processed once:
//   group validity (9-packet median, -10 dB) -> per-(chain,block) AGC removal
//   -> fill invalid groups by linear interpolation -> Hampel(7, 3.0) -> 100 Hz grid.
// Output: ring buffer of 100 Hz samples of the 42 ULTRA_FLAT subcarriers (dB).
#ifndef FALL_STREAM_FRONTEND_HPP
#define FALL_STREAM_FRONTEND_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

namespace fall {

constexpr int kCols = 42;
constexpr int kGroups = 6;           // (chain 0..2) x (block 2..3)
constexpr double kFs = 100.0;
constexpr int kWinSamples = 500;     // 5.0 s @ 100 Hz

using Row = std::array<double, kCols>;
using Amp = std::array<std::array<float, 212>, 3>;

struct ColumnLayout {
    std::array<int, kCols> chain{};
    std::array<int, kCols> tone{};
    std::array<int, kCols> group{};  // chain * 2 + (block - 2)
};
const ColumnLayout &ultraFlatLayout();

class StreamFrontend {
  public:
    explicit StreamFrontend(double buffer_s = 12.0, double segment_break_s = 1.0);
    void reset();
    void push(double t, const Amp &amp);
    void flush();
    // Last `n` grid samples with time <= end_t from one segment. Returns false if unavailable.
    bool window(double end_t, int n, std::vector<float> &out) const;  // out: n * 42 row-major
    bool latest(double &t) const;
    // Copy grid samples with time > after_t (for consumers such as the Doppler gate).
    size_t samplesSince(double after_t, std::vector<double> &ts, std::vector<Row> &xs,
                        std::vector<int> &segs) const;

    uint64_t packetsIn() const { return packets_in_; }
    uint64_t packetsDropped() const { return packets_dropped_; }
    uint64_t fillTimeouts() const { return fill_timeouts_; }

  private:
    struct Rec1 {
        double t;
        std::array<double, kGroups> levels;
        std::array<bool, kGroups> finite;
        Row cols;
    };
    struct Rec2 {
        double t;
        Row cols;
        uint8_t pending;  // bit g set = group g still waiting for a later valid packet
        uint8_t valid;
    };
    struct LastValid {
        bool has = false;
        double t = 0.0;
        Row vals{};
    };

    void newSegment();
    void drainS1(bool final);
    void onValid(Rec2 &rec);
    void drainS2(bool final);
    void drainS3(bool final);
    const Row &x3(long i) const;
    const Row &med3(long j);
    void emitSample(double t, const Row &x);
    void out(double g, const Row &x);

    // config
    size_t capacity_;
    double segment_break_s_;
    // output ring
    std::deque<double> out_t_;
    std::deque<std::array<float, kCols>> out_x_;
    std::deque<int> out_seg_;
    int segment_id_ = -1;
    // stats
    uint64_t packets_in_ = 0, packets_dropped_ = 0, fill_timeouts_ = 0;
    bool has_last_t_ = false;
    double last_t_ = 0.0;
    // stage 1
    std::deque<Rec1> s1_;
    std::deque<std::array<double, kGroups>> s1_hist_;
    bool has_first_levels_ = false;
    std::array<double, kGroups> first_levels_{};
    // stage 2
    std::deque<Rec2> s2_;
    std::array<LastValid, kGroups> last_valid_{};
    // stage 3
    std::vector<double> s3_t_;
    std::vector<Row> s3_x_;
    std::vector<Row> s3_med_;
    long s3_done_ = 0, s3_base_ = 0;
    // stage 4
    bool has_grid_ = false;
    double grid_t0_ = 0.0;
    long grid_k_ = 0;
    bool has_prev_ = false;
    double prev_t_ = 0.0;
    Row prev_x_{};
};

}  // namespace fall

#endif
