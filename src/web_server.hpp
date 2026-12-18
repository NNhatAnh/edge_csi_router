#ifndef WEB_SERVER_HPP
#define WEB_SERVER_HPP

#include "cfr_controller.hpp"
#include "csi_parser.hpp"
#include "distance_estimator.hpp"
#include "link_stability_estimator.hpp"
#include "motion.hpp"
#include "pet_human_classifier.hpp"
#include "prober.hpp"
#include "wave_detector.hpp"

#include <array>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class WebServer {
  public:
    WebServer(int web_port, int ingest_port, std::string web_root,
              ActiveProber *prober = nullptr, CFRController *cfr_controller = nullptr);
    ~WebServer();

    bool start();
    void stop();
    void publish(const CSIData &frame);
    void publishRawBytes(const uint8_t *data, size_t size);
    void updateParserStats(const CSIParser::Stats &stats);
    CSIParser::Stats getParserStats() const;
    void resetMotionCalibration();
    void stopAndResetDeviceContexts();
    void configureReplayDevices(const std::vector<std::string> &macs);

    static bool readHttpRequest(int client_fd, std::string &full_request,
                                std::string &body_out, int &http_error_status);
    static double computeSlidingFps(std::deque<uint64_t> &frame_times_ns, uint64_t now_ns);

  private:
    friend struct WebServerTestAccess;
    struct RawSubscriber {
        std::mutex mutex;
        std::condition_variable cv;
        std::deque<uint8_t> queue;
        bool closed = false;
    };

    struct DeviceContext {
        std::string mac_key;
        std::string mac_upper;
        std::string ip;
        std::string iface = "phy00.0-0";
        std::string hostname;

        std::mutex inbox_mutex;
        std::condition_variable inbox_cv;
        std::deque<CSIData> inbox;
        std::thread worker;
        bool worker_running = false;
        bool stop_worker = false;

        MotionDetector motion_detector;
        WaveDetector wave_detector;
        DistanceEstimator distance_estimator;
        LinkStabilityEstimator link_stability_estimator;
        PetHumanClassifier pet_human_classifier;
        std::string tx_role = "auto"; // "auto" | "high" | "low" (elevation role for Multi-TX pet/human)

        mutable std::mutex state_mutex;
        CSIData latest_frame;
        uint64_t sequence = 0;
        bool has_frame = false;
        int cached_fallback_rssi = 0;
        std::chrono::steady_clock::time_point last_rssi_check_time{};
        double fps_ema = 0.0;
        std::deque<uint64_t> frame_times_ns;
        uint64_t last_frame_mono_ns = 0;
        uint64_t valid_frames = 0;
        uint64_t reassigned_in_frames = 0;
        float capture_frequency_mhz = 0.0f;
        std::string last_capture_iface;
        bool target_profile_synced = false;

        bool has_shared_origin = false;
        uint64_t shared_tsf_origin_us = 0;
        uint64_t shared_host_origin_ns = 0;
        bool has_last_raw_tsf = false;
        uint64_t last_raw_tsf_us = 0;
        uint64_t last_mono_tsf_us = 0;
        uint64_t tsf_offset_us = 0;

        static constexpr size_t kShapeDim = 208;
        static constexpr size_t kRawShapeHistLen = 36;
        std::deque<std::array<float, kShapeDim>> raw_shape_hist;
        uint64_t last_raw_frame_ns = 0;
        std::array<float, kShapeDim> last_kept_shape{};
        bool has_last_kept_shape = false;
        uint64_t last_kept_ns = 0;
    };

    int web_port_;
    int ingest_port_;
    std::string web_root_;
    ActiveProber *prober_ = nullptr;
    CFRController *cfr_controller_ = nullptr;
    std::atomic<int> web_fd_;
    std::atomic<int> ingest_fd_;
    std::atomic<bool> is_running_;

    std::thread web_thread_;
    std::thread ingest_thread_;
    std::mutex workers_mutex_;
    std::condition_variable workers_changed_;
    size_t active_workers_ = 0;
    std::unordered_set<int> clients_;

    std::mutex raw_subs_mutex_;
    std::vector<std::shared_ptr<RawSubscriber>> raw_subscribers_;

    mutable std::mutex devices_mutex_;
    std::unordered_map<std::string, std::shared_ptr<DeviceContext>> devices_;
    std::vector<std::string> device_order_;
    std::string capture_mode_ = "single";
    std::string primary_mac_key_;
    CSIParser::Stats parser_stats_{};
    bool session_origin_ready_ = false;
    uint64_t session_tsf_origin_us_ = 0;
    uint64_t session_host_origin_ns_ = 0;
    uint64_t reassigned_frames_total_ = 0;
    DistanceEstimator fallback_distance_estimator_;

    mutable std::mutex sse_mutex_;
    std::condition_variable sse_cv_;
    uint64_t global_sequence_ = 0;

    std::shared_ptr<DeviceContext> getOrCreateDeviceContext(const std::string &mac_raw,
                                                            const std::string &ip = "",
                                                            const std::string &iface = "",
                                                            const std::string &hostname = "");
    std::shared_ptr<DeviceContext> findDeviceContext(const std::string &mac_raw) const;
    void startDeviceWorker(const std::shared_ptr<DeviceContext> &ctx);
    void processDeviceFrame(const std::shared_ptr<DeviceContext> &ctx, CSIData frame);
    std::string buildMultiSummaryJson() const;
    std::string buildAllDopplerJson(bool compact = false, const std::string &client_sig = "") const;
    std::string buildShared100HzJson(const std::string &req_mac = "", double since_s = -1.0,
                                     double span_s = 5.5) const;

    void runWebServer();
    void runIngestServer();
    void handleWebClient(int client_fd);
    void handleIngestClient(int client_fd);
    void handleEventStream(int client_fd, const std::string &raw_target);
    void handleProberApi(int client_fd, const std::string &method,
                         const std::string &path, const std::string &body);
    void handleCfrApi(int client_fd, const std::string &method,
                      const std::string &body);
    void handleCfrDownload(int client_fd, const std::string &raw_target);
    void handleCfrRawStream(int client_fd, const std::string &raw_target);
    void handleDistanceApi(int client_fd, const std::string &method,
                           const std::string &raw_target,
                           const std::string &path, const std::string &body);
    void handleV6Api(int client_fd, const std::string &method,
                     const std::string &path, const std::string &body);
    void startClientWorker(int client_fd, bool web_client);

    std::string readFile(const std::string &filepath) const;
    std::string getLocalIP() const;
};

#endif