#ifndef WEB_SERVER_HPP
#define WEB_SERVER_HPP

#include "cfr_controller.hpp"
#include "csi_parser.hpp"
#include "distance_estimator.hpp"
#include "link_stability_estimator.hpp"
#include "motion.hpp"
#include "prober.hpp"
#include "wave_detector.hpp"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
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

  private:
    struct RawSubscriber {
        std::mutex mutex;
        std::condition_variable cv;
        std::deque<uint8_t> queue;
        bool closed = false;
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

    mutable std::mutex data_mutex_;
    std::condition_variable data_changed_;
    MotionDetector motion_detector_;
    WaveDetector wave_detector_;
    DistanceEstimator distance_estimator_;
    LinkStabilityEstimator link_stability_estimator_;
    CSIData latest_frame_;
    CSIParser::Stats parser_stats_{};
    uint64_t sequence_ = 0;
    bool has_frame_ = false;

    std::string last_target_mac_;
    std::string last_capture_iface_;
    std::string cached_target_hostname_;
    uint32_t profile_lookup_counter_ = 0;
    int cached_fallback_rssi_ = 0;
    std::chrono::steady_clock::time_point last_rssi_check_time_{};

    void runWebServer();
    void runIngestServer();
    void handleWebClient(int client_fd);
    void handleIngestClient(int client_fd);
    void handleEventStream(int client_fd);
    void handleProberApi(int client_fd, const std::string &method,
                         const std::string &path, const std::string &body);
    void handleCfrApi(int client_fd, const std::string &method,
                      const std::string &body);
    void handleCfrDownload(int client_fd, const std::string &raw_target);
    void handleCfrRawStream(int client_fd, const std::string &raw_target);
    void handleDistanceApi(int client_fd, const std::string &method,
                           const std::string &path, const std::string &body);
    void handleV6Api(int client_fd, const std::string &method,
                     const std::string &path, const std::string &body);
    void startClientWorker(int client_fd, bool web_client);

    std::string readFile(const std::string &filepath) const;
    std::string getLocalIP() const;
};

#endif