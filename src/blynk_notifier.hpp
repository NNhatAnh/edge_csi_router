#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <ctime>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class BlynkNotifier {
  public:
    using Names = std::map<std::string,std::string>;
    using Lookup = std::function<Names()>;
    void start(const std::string &path, Lookup lookup);
    ~BlynkNotifier();
    void alarm(uint64_t id, bool first, const std::string &mac, std::time_t occurred);
    bool test(const std::string &mac, const std::string &language);
    bool setLanguage(const std::string &language);
    bool setAlias(const std::string &mac, const std::string &name, bool initial);
    void enable(bool value);
    std::string status();
  private:
    using Clock = std::chrono::steady_clock;
    struct Job {
        uint64_t id;
        Clock::time_point due;
        std::vector<std::string> devices;
        bool english;
        std::time_t timestamp;
    };
    void run();
    std::string deliver(const Job &job, Names names);
    std::mutex mutex_, file_mutex_;
    std::condition_variable cv_;
    std::thread worker_;
    std::deque<Job> queue_;
    Names aliases_;
    Lookup lookup_;
    std::string token_, host_="blynk.cloud", path_, error_;
    std::string language_path_, language_="vi";
    std::string alarm_code_="fall_detected", test_code_="notification_test";
    std::string result_="none", kind_;
    bool enabled_=true, stopping_=false, busy_=false;
    int timeout_=5;
    std::time_t sent_=0;
    Clock::time_point next_test_{};
};
