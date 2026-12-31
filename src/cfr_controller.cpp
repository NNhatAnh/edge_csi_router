#include "cfr_controller.hpp"
#include "driver_audit_logger.hpp"
#include "prober.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <ctime>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <thread>
#include <vector>

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/types.h>
#include <unistd.h>

namespace {
constexpr const char *kSpoolLockDir = "/tmp/cfr_spool.lock";
constexpr const char *kSpoolLockPid = "/tmp/cfr_spool.lock/pid";
constexpr const char *kSessionsRoot = "/tmp/cfr_sessions";
constexpr uint64_t kMinFreeTmpBytes = 32ULL * 1024ULL * 1024ULL; // Giữ an toàn >= 32 MB RAM /tmp

std::string toLower(std::string str) {
    for (char &c : str) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return str;
}

std::string toUpper(std::string str) {
    for (char &c : str) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return str;
}

std::string makeSessionId(const std::string &profile) {
    std::time_t t = std::time(nullptr);
    std::tm tm_now{};
    localtime_r(&t, &tm_now);
    char buf[40]{};
    std::strftime(buf, sizeof(buf), "%Y%m%d_%H%M%S", &tm_now);
    return std::string(buf) + "_" + (profile == "dataset" ? "defall" : "demo");
}

bool findNewestRawInDir(const std::string &root, std::string &out_path,
                        size_t &out_size, const std::string &filename_match = "raw.bin") {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::is_directory(root, ec))
        return false;

    fs::path newest_path;
    fs::file_time_type newest_time{};
    uintmax_t newest_size = 0;

    for (const auto &entry : fs::directory_iterator(root, ec)) {
        if (!entry.is_directory(ec)) continue;
        fs::path candidate = entry.path() / filename_match;
        if (!fs::is_regular_file(candidate, ec)) continue;
        const auto mtime = fs::last_write_time(candidate, ec);
        if (newest_path.empty() || mtime > newest_time) {
            newest_path = candidate;
            newest_time = mtime;
            newest_size = fs::file_size(candidate, ec);
        }
    }
    if (newest_path.empty()) return false;
    out_path = newest_path.string();
    out_size = static_cast<size_t>(newest_size);
    return true;
}
} // namespace

CFRController::CFRController() {
    pci_path_ = findAth12kPciPath();
    DriverAuditLogger::instance().log("STARTUP", "CLEANUP_BEGIN", "all",
        "Checking /tmp/cfr_spool.lock before touching hardware registers");

    namespace fs = std::filesystem;
    std::error_code ec;
    const int owner_pid = getLiveExternalSpoolOwnerPid();
    if (owner_pid > 0) {
        DriverAuditLogger::instance().log("STARTUP", "LOCK_HELD_BY_OTHER", "all",
            "Keeping live external CFR owner pid=" + std::to_string(owner_pid));
        std::cerr << "[CFR] External CFR reader (PID " << owner_pid
                  << ") holds /tmp/cfr_spool.lock — skipping hardware reset.\n";
        return;
    }
    if (fs::exists(kSpoolLockDir, ec)) {
        fs::remove_all(kSpoolLockDir, ec);
    }

    // Chỉ dọn thanh ghi mồ côi khi có enable_cfr đang bật ('1'), tuân thủ thứ tự Driver First (tránh -EINVAL giả)
    std::vector<std::string> enabled_hw_paths;
    const std::string ath12k_dir = "/sys/kernel/debug/ath12k";
    if (fs::is_directory(ath12k_dir, ec)) {
        for (const auto &pci_entry : fs::directory_iterator(ath12k_dir, ec)) {
            if (pci_entry.is_directory(ec)) {
                std::string pci_name = pci_entry.path().filename().string();
                if (pci_name.rfind("pci-", 0) == 0) {
                    for (const auto &mac_entry : fs::directory_iterator(pci_entry.path(), ec)) {
                        if (mac_entry.is_directory(ec)) {
                            std::string mac_name = mac_entry.path().filename().string();
                            if (mac_name.rfind("mac", 0) == 0) {
                                std::string enable_path = mac_entry.path().string() + "/enable_cfr";
                                char ch = '0';
                                if (fs::exists(enable_path, ec) && readSysfsFirstChar(enable_path, ch) && ch == '1') {
                                    enabled_hw_paths.push_back(enable_path);
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    if (!enabled_hw_paths.empty()) {
        const std::string ieee80211_dir = "/sys/kernel/debug/ieee80211";
        if (fs::is_directory(ieee80211_dir, ec)) {
            for (const auto &phy_entry : fs::directory_iterator(ieee80211_dir, ec)) {
                if (!phy_entry.is_directory(ec)) continue;
                for (const auto &dev_entry : fs::directory_iterator(phy_entry.path(), ec)) {
                    if (!dev_entry.is_directory(ec)) continue;
                    std::string stas_dir = dev_entry.path().string() + "/stations";
                    if (!fs::is_directory(stas_dir, ec)) continue;
                    for (const auto &sta_entry : fs::directory_iterator(stas_dir, ec)) {
                        if (!sta_entry.is_directory(ec)) continue;
                        std::string cpath1 = sta_entry.path().string() + "/link-0/cfr_capture";
                        std::string cpath2 = sta_entry.path().string() + "/cfr_capture";
                        if (fs::exists(cpath1, ec)) writeSysfs(cpath1, "0 0 0 0", true);
                        if (fs::exists(cpath2, ec)) writeSysfs(cpath2, "0 0 0 0", true);
                    }
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
        for (const auto &enable_path : enabled_hw_paths) {
            writeSysfs(enable_path, "0");
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(35));
    }

    DriverAuditLogger::instance().log("STARTUP", "CLEANUP_DONE", "all",
        "Hardware registers checked and cleaned cleanly without killing other tools");
}

CFRController::~CFRController() { stopCapture(); }

std::string CFRController::findAth12kPciPath() {
    namespace fs = std::filesystem;
    const std::string default_path =
        "/sys/kernel/debug/ath12k/pci-0000:01:00.0";
    std::error_code ec;
    if (fs::is_directory(default_path, ec)) {
        return default_path;
    }

    const std::string ath12k_dir = "/sys/kernel/debug/ath12k";
    if (fs::is_directory(ath12k_dir, ec)) {
        for (const auto &entry : fs::directory_iterator(ath12k_dir, ec)) {
            if (entry.is_directory(ec)) {
                const std::string name = entry.path().filename().string();
                if (name.find("pci-") == 0) {
                    return entry.path().string();
                }
            }
        }
    }
    return default_path;
}

std::string CFRController::getPhyFromIface(const std::string &iface) {
    size_t dot = iface.find('.');
    if (dot != std::string::npos && dot > 0) {
        return iface.substr(0, dot);
    }
    return "phy00";
}

std::string CFRController::getHwFromIface(const std::string &iface) {
    namespace fs = std::filesystem;
    std::error_code ec;

    // 1. Phân tích cấu trúc tên giao diện Linux mac80211 chuẩn: "phy00.<radio_id>-<sub_id>"
    // Ví dụ trên Dual-Band:
    //   phy00.0-0 -> radio 0 -> ath12k_hw0 (5GHz)
    //   phy00.1-0 -> radio 1 -> ath12k_hw1 (2.4GHz)
    // Ví dụ trên Tri-Band (IPQ9670 / IPQ9574):
    //   phy00.0-0 -> radio 0 -> ath12k_hw0 (6GHz)
    //   phy00.1-0 -> radio 1 -> ath12k_hw1 (2.4GHz)
    //   phy00.2-0 -> radio 2 -> ath12k_hw2 (5GHz)
    //   phy00.2-1 -> radio 2 -> ath12k_hw2 (5GHz guest)
    size_t dot_pos = iface.find('.');
    size_t dash_pos = iface.find('-', dot_pos);
    if (dot_pos != std::string::npos && dash_pos != std::string::npos && dash_pos > dot_pos + 1) {
        std::string radio_idx_str = iface.substr(dot_pos + 1, dash_pos - dot_pos - 1);
        try {
            int radio_idx = std::stoi(radio_idx_str);
            std::string candidate_hw = "ath12k_hw" + std::to_string(radio_idx);
            std::string phy = getPhyFromIface(iface);
            std::string hw_path = "/sys/kernel/debug/ieee80211/" + phy + "/" + candidate_hw;
            if (fs::exists(hw_path, ec)) {
                return candidate_hw;
            }
        } catch (...) {}
    }

    // 2. Fallback heuristic theo từ khóa băng tần nếu không có symlink
    if (iface.find(".2-") != std::string::npos) {
        return "ath12k_hw2";
    }
    if (iface.find(".1-") != std::string::npos ||
        iface.find("2.4G") != std::string::npos ||
        iface.find("2g") != std::string::npos ||
        iface.find("24G") != std::string::npos) {
        return "ath12k_hw1";
    }
    return "ath12k_hw0";
}

std::string CFRController::getMacDevFromIface(const std::string &iface) {
    namespace fs = std::filesystem;
    std::error_code ec;
    std::string phy = getPhyFromIface(iface);
    std::string hw = getHwFromIface(iface);
    std::string hw_link = "/sys/kernel/debug/ieee80211/" + phy + "/" + hw;
    if (fs::exists(hw_link, ec)) {
        fs::path resolved = fs::canonical(hw_link, ec);
        if (!ec && !resolved.empty()) {
            return resolved.filename().string();
        }
    }
    if (hw == "ath12k_hw1" && !fs::exists("/sys/kernel/debug/ath12k/pci-0002:01:00.0", ec)) {
        return "mac1";
    }
    return "mac0";
}

int CFRController::getLiveExternalSpoolOwnerPid() {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::exists(kSpoolLockDir, ec)) return -1;
    int owner_pid = -1;
    std::ifstream pid_in(kSpoolLockPid);
    if (pid_in >> owner_pid && owner_pid > 0 &&
        owner_pid != static_cast<int>(getpid()) &&
        kill(owner_pid, 0) == 0) {
        return owner_pid;
    }
    return -1;
}

bool CFRController::writeSysfs(const std::string &path,
                               const std::string &value,
                               bool ignore_einval) {
    int fd = open(path.c_str(), O_WRONLY);
    if (fd < 0) {
        int err = errno;
        DriverAuditLogger::instance().logSysfsWrite(path, value, false, err);
        std::cerr << "[CFR] Cannot open " << path
                  << " for writing: " << std::strerror(err) << '\n';
        return false;
    }
    const std::string payload = value + "\n";
    ssize_t written = write(fd, payload.c_str(), payload.size());
    int err = (written < 0) ? errno : 0;
    close(fd);
    if (written < 0 || static_cast<size_t>(written) < payload.size()) {
        if (ignore_einval && err == EINVAL) {
            return true;
        }
        DriverAuditLogger::instance().logSysfsWrite(path, value, false, err);
        std::cerr << "[CFR] Incomplete write to " << path << ": "
                  << std::strerror(err) << '\n';
        return false;
    }
    DriverAuditLogger::instance().logSysfsWrite(path, value, true, 0);
    return true;
}

bool CFRController::readSysfsFirstChar(const std::string &path, char &out_ch) {
    int fd = open(path.c_str(), O_RDONLY);
    if (fd < 0) return false;
    char ch = '\0';
    ssize_t n = read(fd, &ch, 1);
    close(fd);
    if (n <= 0) return false;
    out_ch = ch;
    return true;
}

void CFRController::drainRelayFd(int fd) {
    if (fd < 0) return;
    uint8_t sink[8192];
    for (int iter = 0; iter < 512; ++iter) {
        const ssize_t n = read(fd, sink, sizeof(sink));
        if (n <= 0) break;
    }
}

bool CFRController::acquireSpoolLockLocked(std::string &err) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (mkdir(kSpoolLockDir, 0755) != 0) {
        if (errno == EEXIST) {
            const int owner_pid = getLiveExternalSpoolOwnerPid();
            if (owner_pid > 0) {
                err = "Nguồn CSI đang bị công cụ khác giữ (/tmp/cfr_spool.lock, PID " +
                      std::to_string(owner_pid) + "). Hãy dừng tiến trình kia trước.";
                return false;
            }
            // Stale lock -> dọn và chiếm lại an toàn
            fs::remove_all(kSpoolLockDir, ec);
            if (mkdir(kSpoolLockDir, 0755) != 0) {
                err = "Không thể tạo khóa /tmp/cfr_spool.lock: " + std::string(std::strerror(errno));
                return false;
            }
        } else {
            err = "Không thể tạo khóa /tmp/cfr_spool.lock: " + std::string(std::strerror(errno));
            return false;
        }
    }
    lock_owned_ = true;
    std::ofstream pid_out(kSpoolLockPid, std::ios::trunc);
    if (pid_out) {
        pid_out << getpid() << '\n';
    }
    return true;
}

void CFRController::releaseSpoolLockLocked() {
    if (!lock_owned_) return;
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::remove_all(kSpoolLockDir, ec);
    lock_owned_ = false;
}

std::string CFRController::inferBandNameFromFreq(float freq_mhz) {
    if (freq_mhz < 3000.0f) return "2.4 GHz";
    if (freq_mhz >= 5925.0f) return "6 GHz";
    return "5 GHz";
}

std::string CFRController::findAth12kPciPathFor(const std::string &phy,
                                                const std::string &hw,
                                                std::string &out_mac_dev) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const std::string hw_link = "/sys/kernel/debug/ieee80211/" + phy + "/" + hw;
    if (fs::exists(hw_link, ec)) {
        fs::path resolved = fs::canonical(hw_link, ec);
        if (!ec && !resolved.empty()) {
            out_mac_dev = resolved.filename().string();
            return resolved.parent_path().string();
        }
    }
    return findAth12kPciPath();
}

std::string CFRController::resolveEnableCfrPath(const std::string &phy,
                                                const std::string &hw,
                                                const std::string &pci_path,
                                                const std::string &mac_dev) {
    namespace fs = std::filesystem;
    std::error_code ec;
    std::string path = "/sys/kernel/debug/ieee80211/" + phy + "/" + hw + "/enable_cfr";
    if (!fs::exists(path, ec) && !pci_path.empty() && !mac_dev.empty()) {
        path = pci_path + "/" + mac_dev + "/enable_cfr";
    }
    return path;
}

bool CFRController::resolveTargetIfaceLocked(const std::string &mac_upper,
                                             const std::string &hint_iface,
                                             bool strict_station_presence,
                                             std::string &out_iface,
                                             std::string &out_sta_cfr_path) const {
    namespace fs = std::filesystem;
    std::error_code ec;
    const std::string mac_l = toLower(mac_upper);
    auto probeIface = [&](const std::string &cand_iface, std::string &found_path) -> bool {
        if (cand_iface.empty()) return false;
        const std::string phy = getPhyFromIface(cand_iface);
        const std::string sta_dir = "/sys/kernel/debug/ieee80211/" + phy +
                                    "/netdev:" + cand_iface + "/stations/" + mac_l;
        const std::string p_link0 = sta_dir + "/link-0/cfr_capture";
        if (fs::exists(p_link0, ec)) {
            found_path = p_link0;
            return true;
        }
        const std::string p_plain = sta_dir + "/cfr_capture";
        if (fs::exists(p_plain, ec)) {
            found_path = p_plain;
            return true;
        }
        return false;
    };

    if (probeIface(hint_iface, out_sta_cfr_path)) {
        out_iface = hint_iface;
        return true;
    }

    const std::string base = "/sys/kernel/debug/ieee80211";
    if (fs::is_directory(base, ec)) {
        for (const auto &phy_entry : fs::directory_iterator(base, ec)) {
            if (!phy_entry.is_directory(ec)) continue;
            for (const auto &net_entry : fs::directory_iterator(phy_entry.path(), ec)) {
                const std::string dname = net_entry.path().filename().string();
                if (dname.rfind("netdev:", 0) != 0) continue;
                const std::string cand = dname.substr(7);
                if (probeIface(cand, out_sta_cfr_path)) {
                    out_iface = cand;
                    return true;
                }
            }
        }
    }

    if (strict_station_presence) {
        return false;
    }

    out_iface = hint_iface;
    if (out_iface.empty()) {
        if (fs::exists("/sys/kernel/debug/ieee80211/phy00/netdev:phy00.2-0", ec)) {
            out_iface = "phy00.2-0";
        } else if (fs::exists("/sys/kernel/debug/ieee80211/phy00/netdev:phy00.0-0", ec)) {
            out_iface = "phy00.0-0";
        } else {
            out_iface = "phy00.1-0";
        }
    }
    const std::string phy = getPhyFromIface(out_iface);
    out_sta_cfr_path = "/sys/kernel/debug/ieee80211/" + phy + "/netdev:" + out_iface +
                       "/stations/" + mac_l + "/link-0/cfr_capture";
    if (!fs::exists(out_sta_cfr_path, ec)) {
        std::string p2 = "/sys/kernel/debug/ieee80211/" + phy + "/netdev:" + out_iface +
                         "/stations/" + mac_l + "/cfr_capture";
        if (fs::exists(p2, ec)) {
            out_sta_cfr_path = p2;
        }
    }
    return true;
}

bool CFRController::isAnyExternalCfrActiveLocked(std::string &reason) const {
    if (lock_owned_) return false;
    namespace fs = std::filesystem;
    std::error_code ec;
    const int owner_pid = getLiveExternalSpoolOwnerPid();
    if (owner_pid > 0) {
        reason = "Phát hiện khóa /tmp/cfr_spool.lock đang hoạt động (PID " + std::to_string(owner_pid) + ").";
        return true;
    }
    auto checkChannel = [&](const std::string &phy, const std::string &hw,
                            const std::string &pci, const std::string &mac_dev) -> bool {
        const std::string p = resolveEnableCfrPath(phy, hw, pci, mac_dev);
        char ch = '0';
        if (readSysfsFirstChar(p, ch) && ch == '1') {
            reason = "Thanh ghi enable_cfr trên " + phy + "/" + hw + " đang bật (=1) bởi công cụ khác.";
            return true;
        }
        return false;
    };
    if (!channels_.empty()) {
        for (const auto &c : channels_) {
            if (checkChannel(c.phy, c.hw, c.pci_path, c.mac_dev)) return true;
        }
        return false;
    }
    return checkChannel(phy_, hw_, pci_path_, mac_dev_);
}

void CFRController::cleanupDumpFiles(size_t keep_latest) {
    namespace fs = std::filesystem;
    std::error_code ec;

    // Dọn legacy cfr_dump_* cũ nếu còn sót
    if (fs::is_directory("/tmp", ec)) {
        for (const auto &entry : fs::directory_iterator("/tmp", ec)) {
            if (!entry.is_regular_file(ec)) continue;
            const std::string filename = entry.path().filename().string();
            if (filename.find("cfr_dump_phy00_") == 0 && entry.path().extension() == ".bin") {
                fs::remove(entry.path(), ec);
            }
        }
    }

    if (!fs::is_directory(kSessionsRoot, ec))
        return;

    struct DirEntry {
        fs::path path;
        fs::file_time_type mtime;
    };
    std::vector<DirEntry> dirs;
    for (const auto &entry : fs::directory_iterator(kSessionsRoot, ec)) {
        if (entry.is_directory(ec)) {
            dirs.push_back({entry.path(), entry.last_write_time(ec)});
        }
    }
    if (dirs.size() <= keep_latest)
        return;

    std::sort(dirs.begin(), dirs.end(),
              [](const DirEntry &a, const DirEntry &b) { return a.mtime > b.mtime; });
    for (size_t i = keep_latest; i < dirs.size(); ++i) {
        fs::remove_all(dirs[i].path, ec);
    }
}

void CFRController::checkProcessAliveLocked() {
    bool has_open_fd = (relay_fd_ >= 0);
    for (const auto &ch : channels_) {
        if (ch.relay_fd >= 0) {
            has_open_fd = true;
            break;
        }
    }
    if (running_ && !has_open_fd) {
        std::string mac = target_mac_;
        stopCaptureLocked();
        last_error_ = "Kênh relay cfr_capture0 đã đóng. Đã dọn sạch thanh ghi CFR.";
        std::cerr << "[CFR] Relay FD closed unexpectedly, cleaned up CFR registers for " << mac << "\n";
    }
}

void CFRController::checkSafetyGuardLocked() {
    if (!running_) return;

    // Kiểm tra PC lease timeout (12s) nếu chế độ lease đang bật
    if (lease_sec_ > 0) {
        const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::steady_clock::now() - last_lease_at_).count();
        if (elapsed >= lease_sec_) {
            std::string mac = target_mac_;
            stopCaptureLocked();
            last_error_ = "Hết hạn PC heartbeat lease (" + std::to_string(lease_sec_) +
                          "s). Đã tự tắt cfr_capture & enable_cfr = 0.";
            DriverAuditLogger::instance().log("CFR", "LEASE_TIMEOUT_AUTO_STOP", mac, last_error_);
            std::cerr << "[CFR] " << last_error_ << '\n';
        }
    }
}

bool CFRController::isStationConnectedLocked(const std::string &mac, const std::string &iface_hint) const {
    if (mac.empty())
        return true;

    std::string mac_lower = toLower(mac);
    namespace fs = std::filesystem;
    std::error_code ec;

    // 1. Kiểm tra debugfs của driver vô tuyến Linux mac80211 / ath12k
    const std::string base_debugfs = "/sys/kernel/debug/ieee80211";
    if (fs::is_directory(base_debugfs, ec)) {
        const std::string check_iface = !iface_hint.empty() ? iface_hint : iface_;
        const std::string check_phy = !iface_hint.empty() ? getPhyFromIface(iface_hint) : phy_;
        if (!check_phy.empty() && !check_iface.empty()) {
            std::string sta_dir = base_debugfs + "/" + check_phy + "/netdev:" + check_iface + "/stations/" + mac_lower;
            if (fs::exists(sta_dir, ec)) return true;

            std::string sta_link0 = sta_dir + "/link-0";
            if (fs::exists(sta_link0, ec)) return true;
        }

        if (capture_mode_ != "multi" || iface_hint.empty()) {
            // Quét tìm trên bất kỳ netdev nào của phy này (đề phòng client roam băng tần ở single mode)
            std::string phy_base = base_debugfs + "/" + (check_phy.empty() ? "phy00" : check_phy);
            if (fs::is_directory(phy_base, ec)) {
                for (const auto &entry : fs::directory_iterator(phy_base, ec)) {
                    const std::string name = entry.path().filename().string();
                    if (name.find("netdev:") == 0) {
                        std::string test_dir = entry.path().string() + "/stations/" + mac_lower;
                        if (fs::exists(test_dir, ec)) return true;
                    }
                }
            }
        }
    }

    // Tuyệt đối không gọi system("iw dev ... station get") vì sẽ fork hàng trăm process/s làm nghẽn kernel driver
    return false;
}

bool CFRController::isTargetStationConnectedLocked() const {
    if (targets_.empty()) {
        return isStationConnectedLocked(target_mac_, iface_);
    }
    for (const auto &t : targets_) {
        if (t.cfr_enabled && isStationConnectedLocked(t.mac, t.iface)) {
            return true;
        }
    }
    return false;
}

void CFRController::checkTargetConnectionLocked() {
    if (!running_ || (target_mac_.empty() && targets_.empty())) {
        target_disconnect_count_ = 0;
        return;
    }

    auto now = std::chrono::steady_clock::now();
    // Cho phép thời gian ân hạn 10 giây sau khi bắt đầu thu để driver & station hoàn tất bắt tay CFR
    if (std::chrono::duration_cast<std::chrono::seconds>(now - start_time_).count() < 10) {
        return;
    }

    // Giới hạn tần suất kiểm tra tối đa 1 lần mỗi 2000ms để tránh false-trigger từ vòng lặp đọc CFR
    if (std::chrono::duration_cast<std::chrono::milliseconds>(now - last_connection_check_).count() < 2000) {
        return;
    }
    last_connection_check_ = now;

    if (targets_.empty()) {
        if (!isStationConnectedLocked(target_mac_, iface_)) {
            ++target_disconnect_count_;
            if (target_disconnect_count_ >= 2) {
                std::string mac = target_mac_;
                std::string ip = target_ip_;
                stopCaptureLocked();
                last_error_ = "Thiết bị (" + mac + (ip.empty() ? "" : (" / " + ip)) +
                              ") đã ngắt kết nối Wi-Fi. Đã dừng thu và đóng an toàn thanh ghi CFR.";
                DriverAuditLogger::instance().log("CFR", "TARGET_DISCONNECTED_AUTO_STOP", mac, last_error_);
                target_disconnect_count_ = 0;
            }
        } else {
            target_disconnect_count_ = 0;
        }
        return;
    }

    size_t active_remaining = 0;
    std::string last_lost_desc;
    for (auto &t : targets_) {
        const bool online = isStationConnectedLocked(t.mac, t.iface);
        if (!t.cfr_enabled) {
            t.connected = online;
            continue;
        }
        if (!online) {
            ++t.disconnect_count;
            std::cerr << "[CFR] Target station " << t.mac
                      << " connection check failed (" << t.disconnect_count << "/2)\n";
            if (t.disconnect_count >= 2) {
                if (!t.sta_cfr_path.empty()) {
                    writeSysfs(t.sta_cfr_path, "0 0 0 0");
                }
                t.cfr_enabled = false;
                t.connected = false;
                t.error = "Thiết bị (" + t.mac + (t.ip.empty() ? "" : (" / " + t.ip)) +
                          ") đã ngắt kết nối Wi-Fi.";
                last_lost_desc = t.error;
                DriverAuditLogger::instance().log("CFR", "TARGET_DISCONNECTED", t.mac, t.error);
            } else {
                ++active_remaining;
            }
        } else {
            t.disconnect_count = 0;
            t.connected = true;
            ++active_remaining;
        }
    }

    if (active_remaining == 0) {
        stopCaptureLocked();
        last_error_ = last_lost_desc.empty()
            ? "Toàn bộ thiết bị mục tiêu đã ngắt kết nối Wi-Fi. Đã đóng an toàn thanh ghi CFR."
            : (last_lost_desc + " Đã dừng thu và đóng an toàn thanh ghi CFR.");
        DriverAuditLogger::instance().log("CFR", "ALL_TARGETS_DISCONNECTED_AUTO_STOP", target_mac_, last_error_);
        target_disconnect_count_ = 0;
    }
}

bool CFRController::startCapture(const std::string &mac,
                                 const std::string &iface,
                                 const std::string &ip, int period,
                                 int bandwidth, int method) {
    CaptureConfig cfg;
    cfg.mac = mac;
    cfg.iface = iface;
    cfg.ip = ip;
    cfg.period = period;
    cfg.bandwidth = bandwidth;
    cfg.method = method;
    cfg.profile = "demo";
    cfg.probe_interval_ms = (period >= 10) ? period : 10;
    cfg.probe_protocol = "mixed";
    return startCapture(cfg);
}

void CFRController::cleanupOpenedChannelsLocked() {
    for (const auto &t : targets_) {
        if (t.cfr_enabled && !t.sta_cfr_path.empty()) {
            writeSysfs(t.sta_cfr_path, "0 0 0 0", true);
        }
    }
    for (auto &ch : channels_) {
        if (ch.hw_enabled) {
            if (!ch.enable_cfr_path.empty()) writeSysfs(ch.enable_cfr_path, "0");
            if (!ch.pci_path.empty() && !ch.mac_dev.empty()) {
                writeSysfs(ch.pci_path + "/" + ch.mac_dev + "/enable_cfr", "0");
            }
            ch.hw_enabled = false;
        }
        if (ch.relay_fd >= 0) {
            close(ch.relay_fd);
            ch.relay_fd = -1;
        }
    }
    channels_.clear();
    relay_fd_ = -1;
    if (raw_stream_.is_open()) {
        raw_stream_.close();
    }
    recording_active_ = false;
}

bool CFRController::startCapture(const CaptureConfig &cfg) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (running_) {
        stopCaptureLocked();
    }

    namespace fs = std::filesystem;
    std::error_code ec;

    // 1. Chuẩn hóa danh sách target (hỗ trợ cả single payload cũ lẫn targets[] mới đa băng tần)
    std::vector<CaptureTargetConfig> req_targets;
    if (!cfg.targets.empty()) {
        for (const auto &t : cfg.targets) {
            std::string u = toUpper(t.mac);
            if (u.empty()) continue;
            bool dup = false;
            for (const auto &ex : req_targets) {
                if (ex.mac == u) { dup = true; break; }
            }
            if (!dup) {
                req_targets.push_back({
                    u,
                    t.ip,
                    (t.bandwidth >= 0 ? t.bandwidth : cfg.bandwidth),
                    !t.iface.empty() ? t.iface : cfg.iface
                });
            }
        }
    } else if (!cfg.mac.empty()) {
        req_targets.push_back({toUpper(cfg.mac), cfg.ip, cfg.bandwidth, cfg.iface});
    }

    if (req_targets.empty()) {
        last_error_ = "Chưa có thiết bị mục tiêu nào để bật thu CFR.";
        return false;
    }

    std::string req_mode = (cfg.capture_mode == "multi" || req_targets.size() > 1) ? "multi" : "single";
    if (req_mode == "multi" && req_targets.size() > kMaxMultiTargets) {
        last_error_ = "Chế độ đa thiết bị hỗ trợ tối đa " +
                      std::to_string(kMaxMultiTargets) + " thiết bị (tổng 2.4 GHz + 5 GHz).";
        return false;
    }

    // 2. Xác định interface thực tế và sta_cfr_path cho từng target, đồng thời gom nhóm theo radio (phy, hw)
    targets_.clear();
    channels_.clear();
    poll_cursor_ = 0;

    for (size_t i = 0; i < req_targets.size(); ++i) {
        const auto &rt = req_targets[i];
        std::string resolved_iface;
        std::string sta_cfr_path;
        if (!resolveTargetIfaceLocked(rt.mac, rt.iface, (req_mode == "multi"), resolved_iface, sta_cfr_path)) {
            targets_.clear();
            channels_.clear();
            last_error_ = "Thiết bị " + rt.mac + " không còn kết nối trên băng tần 2.4 GHz hoặc 5 GHz.";
            return false;
        }

        const std::string t_phy = getPhyFromIface(resolved_iface);
        const std::string t_hw = getHwFromIface(resolved_iface);
        size_t ch_idx = channels_.size();
        for (size_t j = 0; j < channels_.size(); ++j) {
            if (channels_[j].phy == t_phy && channels_[j].hw == t_hw) {
                ch_idx = j;
                break;
            }
        }
        if (ch_idx == channels_.size()) {
            RadioChannel ch;
            ch.iface = resolved_iface;
            ch.phy = t_phy;
            ch.hw = t_hw;
            ch.mac_dev = getMacDevFromIface(resolved_iface);
            ch.pci_path = findAth12kPciPathFor(t_phy, t_hw, ch.mac_dev);
            ch.center_freq_mhz = getFrequencyFromIface(resolved_iface);
            ch.band = inferBandNameFromFreq(ch.center_freq_mhz);
            ch.enable_cfr_path = resolveEnableCfrPath(t_phy, t_hw, ch.pci_path, ch.mac_dev);
            ch.relay_path = "/sys/kernel/debug/ieee80211/" + t_phy + "/" + t_hw + "/cfr_capture0";
            channels_.push_back(std::move(ch));
        }

        CaptureTargetStatus st;
        st.mac = rt.mac;
        st.ip = rt.ip;
        st.iface = resolved_iface;
        st.band = channels_[ch_idx].band;
        st.channel_index = ch_idx;
        st.bandwidth = rt.bandwidth;
        st.requested_bandwidth = rt.bandwidth;
        st.bandwidth_fallback = false;
        st.sta_cfr_path = std::move(sta_cfr_path);
        channels_[ch_idx].target_indices.push_back(targets_.size());
        targets_.push_back(std::move(st));
    }

    const RadioChannel &primary_ch = channels_.front();
    capture_mode_ = req_mode;
    iface_ = primary_ch.iface;
    phy_ = primary_ch.phy;
    hw_ = primary_ch.hw;
    mac_dev_ = primary_ch.mac_dev;
    pci_path_ = primary_ch.pci_path;
    target_mac_ = req_targets.front().mac;
    target_ip_ = req_targets.front().ip;

    // 3. Kiểm tra thanh ghi ngoài / spool lock trên TẤT CẢ các radio sẽ mở
    std::string ext_reason;
    if (isAnyExternalCfrActiveLocked(ext_reason)) {
        targets_.clear();
        channels_.clear();
        last_error_ = ext_reason;
        DriverAuditLogger::instance().log("CFR", "START_CONFLICT", target_mac_, ext_reason);
        return false;
    }
    if (!acquireSpoolLockLocked(ext_reason)) {
        targets_.clear();
        channels_.clear();
        last_error_ = ext_reason;
        DriverAuditLogger::instance().log("CFR", "LOCK_CONFLICT", target_mac_, ext_reason);
        return false;
    }

    // 4. Kiểm tra/chuẩn hóa băng thông khả dụng theo từng target & băng tần riêng
    for (auto &t : targets_) {
        std::vector<int> avail = getAvailableBandwidths(t.iface, t.mac);
        if (cfg.strict_80mhz && std::find(avail.begin(), avail.end(), 2) == avail.end()) {
            releaseSpoolLockLocked();
            targets_.clear();
            channels_.clear();
            last_error_ = "Chế độ Dataset/DeFallNet yêu cầu trạm " + t.mac + " hoạt động ở 80 MHz (5 GHz).";
            return false;
        }
        if (!avail.empty() && std::find(avail.begin(), avail.end(), t.bandwidth) == avail.end()) {
            int adjusted = avail.back();
            std::cout << "[CFR] Requested BW code " << t.bandwidth << " not supported for "
                      << t.mac << " on " << t.iface
                      << ". Auto-adjusting to max available: " << adjusted << '\n';
            t.bandwidth = adjusted;
            t.bandwidth_fallback = (t.bandwidth < t.requested_bandwidth);
        }
    }
    const int primary_bw = targets_.front().bandwidth;

    profile_ = (cfg.profile == "dataset") ? "dataset" : "demo";
    bandwidth_ = primary_bw;
    requested_bandwidth_ = targets_.front().requested_bandwidth;
    bandwidth_fallback_ = false;
    period_ = std::max(0, std::min(cfg.period, 2000));
    method_ = cfg.method;
    probe_interval_ms_ = std::max(1, std::min(cfg.probe_interval_ms, 2000));
    probe_protocol_ = (cfg.probe_protocol == "icmp") ? "icmp" : "mixed";
    record_raw_ = cfg.record_raw;
    strict_80mhz_ = cfg.strict_80mhz;
    strict_80mhz_fast_.store(cfg.strict_80mhz, std::memory_order_relaxed);
    filter_mac_ = cfg.filter_mac;
    lease_sec_ = std::max(0, cfg.lease_sec);

    std::cout << "[CFR] Preparing direct cfr_capture0 (" << capture_mode_
              << ", targets=" << targets_.size() << ", radios=" << channels_.size()
              << "): profile=" << profile_ << " Station=" << target_mac_
              << " IFACE=" << iface_ << " PHY=" << phy_ << " HW=" << hw_
              << " BW=" << bandwidth_ << " cfr_period=" << period_
              << " probe_ms=" << probe_interval_ms_
              << " record_raw=" << (record_raw_ ? 1 : 0) << '\n';

    DriverAuditLogger::instance().log("CFR", "START_REQUEST", target_mac_,
        "mode=" + capture_mode_ + " count=" + std::to_string(targets_.size()) +
        " radios=" + std::to_string(channels_.size()) +
        " profile=" + profile_ + " iface=" + iface_ + " bw=" + std::to_string(bandwidth_) +
        " period=" + std::to_string(period_) + " probe_ms=" + std::to_string(probe_interval_ms_));

    refreshFrequencyCacheLocked(iface_);
    cleanupDumpFiles(1);

    // 5. Dọn trước nếu có enable_cfr mồ côi & mở cfr_capture0 cho TỪNG radio
    bool any_was_enabled = false;
    for (const auto &ch : channels_) {
        if (!ch.pci_path.empty()) {
            writeSysfs(ch.pci_path + "/set_fw_recovery", "1");
        }
        char en_ch = '0';
        if (fs::exists(ch.enable_cfr_path, ec) &&
            readSysfsFirstChar(ch.enable_cfr_path, en_ch) && en_ch == '1') {
            any_was_enabled = true;
            for (size_t idx : ch.target_indices) {
                const auto &t = targets_[idx];
                if (!t.sta_cfr_path.empty() && fs::exists(t.sta_cfr_path, ec)) {
                    writeSysfs(t.sta_cfr_path, "0 0 0 0", true);
                }
            }
        }
    }
    writeSysfs("/sys/kernel/debug/ath12k/pci-0000:01:00.0/set_fw_recovery", "1");
    if (any_was_enabled) {
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
        for (const auto &ch : channels_) {
            writeSysfs(ch.enable_cfr_path, "0");
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }

    for (auto &ch : channels_) {
        const int rfd = open(ch.relay_path.c_str(), O_RDONLY | O_NONBLOCK);
        if (rfd < 0) {
            last_error_ = "Không mở được kênh relay trực tiếp " + ch.relay_path + ": " + std::strerror(errno);
            DriverAuditLogger::instance().log("CFR", "RELAY_OPEN_FAIL", target_mac_, last_error_);
            cleanupOpenedChannelsLocked();
            releaseSpoolLockLocked();
            return false;
        }
        drainRelayFd(rfd);
        ch.relay_fd = rfd;
    }

    // 6. Chuẩn bị phiên ghi raw.bin + SHA-256 nếu bật record_raw
    session_id_ = makeSessionId(profile_);
    session_dir_ = std::string(kSessionsRoot) + "/" + session_id_;
    raw_file_path_ = session_dir_ + "/raw.bin";
    stimulus_file_path_ = session_dir_ + "/stimulus.json";
    session_file_path_ = session_dir_ + "/session.json";
    raw_sha256_ = Sha256{};
    final_sha256_.clear();
    raw_bytes_ = 0;
    bytes_since_space_check_ = 0;
    recording_active_ = false;
    if (raw_stream_.is_open()) raw_stream_.close();

    if (record_raw_) {
        struct statvfs vfs {};
        if (statvfs("/tmp", &vfs) == 0) {
            const uint64_t avail_bytes = static_cast<uint64_t>(vfs.f_bavail) * static_cast<uint64_t>(vfs.f_frsize);
            if (avail_bytes < kMinFreeTmpBytes) {
                cleanupOpenedChannelsLocked();
                releaseSpoolLockLocked();
                last_error_ = "Dung lượng RAM trống /tmp dưới 32 MB, không đủ ghi raw.bin an toàn.";
                return false;
            }
        }
        fs::create_directories(session_dir_, ec);
        raw_stream_.open(raw_file_path_, std::ios::binary | std::ios::trunc);
        if (!raw_stream_.is_open()) {
            cleanupOpenedChannelsLocked();
            releaseSpoolLockLocked();
            last_error_ = "Không thể tạo file ghi thô " + raw_file_path_;
            return false;
        }
        recording_active_ = true;
        last_captured_file_ = raw_file_path_;
        last_captured_size_ = 0;
    }

    // 7. Bật enable_cfr=1 trên từng radio, chờ 50ms, rồi bật từng station
    for (auto &ch : channels_) {
        if (!writeSysfs(ch.enable_cfr_path, "1")) {
            last_error_ = "Failed to write 1 to " + ch.enable_cfr_path;
            cleanupOpenedChannelsLocked();
            releaseSpoolLockLocked();
            return false;
        }
        ch.hw_enabled = true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    size_t enabled_count = 0;
    std::vector<size_t> channel_enabled_counts(channels_.size(), 0);
    std::string partial_err;
    for (auto &t : targets_) {
        const int initial_bw = t.bandwidth;
        const std::string cfr_val = "1 " + std::to_string(initial_bw) + " " +
                                    std::to_string(period_) + " " +
                                    std::to_string(method_);
        if (writeSysfs(t.sta_cfr_path, cfr_val)) {
            t.cfr_enabled = true;
            t.connected = true;
            ++enabled_count;
            if (t.channel_index < channel_enabled_counts.size()) {
                ++channel_enabled_counts[t.channel_index];
            }
        } else if (!cfg.strict_80mhz) {
            bool fallback_ok = false;
            std::vector<int> candidates;
            if (initial_bw >= 2) candidates.push_back(1);
            if (initial_bw >= 1) candidates.push_back(0);
            for (int fb_bw : candidates) {
                const std::string fallback_val = "1 " + std::to_string(fb_bw) + " " +
                                                 std::to_string(period_) + " " +
                                                 std::to_string(method_);
                if (writeSysfs(t.sta_cfr_path, fallback_val)) {
                    t.bandwidth = fb_bw;
                    t.bandwidth_fallback = (fb_bw < t.requested_bandwidth);
                    t.cfr_enabled = true;
                    t.connected = true;
                    ++enabled_count;
                    if (t.channel_index < channel_enabled_counts.size()) {
                        ++channel_enabled_counts[t.channel_index];
                    }
                    fallback_ok = true;
                    DriverAuditLogger::instance().log("CFR", "BW_FALLBACK", t.mac,
                        "requested_bw=" + std::to_string(t.requested_bandwidth) +
                        " active_bw=" + std::to_string(fb_bw));
                    break;
                }
            }
            if (!fallback_ok) {
                t.cfr_enabled = false;
                t.error = "Không cấu hình được cfr_capture tại " + t.sta_cfr_path;
                partial_err = t.error;
            }
        } else {
            t.cfr_enabled = false;
            t.error = "Station " + t.mac + " từ chối strict 80 MHz cfr_capture.";
            partial_err = t.error;
        }
    }

    if (enabled_count == 0) {
        cleanupOpenedChannelsLocked();
        releaseSpoolLockLocked();
        last_error_ = partial_err.empty() ? "Failed to enable cfr_capture for all targets" : partial_err;
        return false;
    }

    // Nếu một radio có tất cả target đều lỗi cfr_capture thì đóng gọn radio đó để không lãng phí ring buffer
    for (size_t ci = 0; ci < channels_.size(); ++ci) {
        if (channel_enabled_counts[ci] == 0) {
            auto &ch = channels_[ci];
            if (ch.hw_enabled && !ch.enable_cfr_path.empty()) {
                writeSysfs(ch.enable_cfr_path, "0");
                ch.hw_enabled = false;
            }
            if (ch.relay_fd >= 0) {
                close(ch.relay_fd);
                ch.relay_fd = -1;
            }
        }
    }

    std::string bw_list;
    summarizeTargetBandwidths(targets_, bandwidth_, requested_bandwidth_, bandwidth_fallback_, bw_list);

    relay_fd_ = -1;
    for (const auto &ch : channels_) {
        if (ch.relay_fd >= 0) {
            relay_fd_ = ch.relay_fd;
            break;
        }
    }
    pid_ = static_cast<int>(getpid());
    running_ = true;
    start_time_ = std::chrono::steady_clock::now();
    last_lease_at_ = start_time_;
    last_error_ = partial_err;
    target_disconnect_count_ = 0;

    DriverAuditLogger::instance().log("CFR", "START_COMPLETE", target_mac_,
        "mode=" + capture_mode_ + " enabled=" + std::to_string(enabled_count) + "/" + std::to_string(targets_.size()) +
        " radios=" + std::to_string(channels_.size()) +
        " direct_fd=" + std::to_string(relay_fd_) + " bw=" + std::to_string(bandwidth_) +
        (targets_.size() > 1 ? (" targets_bw=" + bw_list) : "") +
        " profile=" + profile_);

    std::cout << "[CFR] Direct cfr_capture0 started (radios=" << channels_.size()
              << ", primary_FD=" << relay_fd_
              << ", mode=" << capture_mode_ << ", enabled=" << enabled_count
              << "/" << targets_.size() << ", profile=" << profile_
              << ", primary_MAC=" << target_mac_ << ")\n";
    return true;
}

bool CFRController::updatePeriod(int period) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!running_) return false;
    if (period < 0 || period > 2000) return false;
    period_ = period;

    namespace fs = std::filesystem;
    std::error_code ec;
    bool any_ok = false;
    for (const auto &t : targets_) {
        if (!t.cfr_enabled || t.sta_cfr_path.empty()) continue;
        if (fs::exists(t.sta_cfr_path, ec)) {
            const std::string cfr_val = "1 " + std::to_string(t.bandwidth) + " " +
                                        std::to_string(period_) + " " +
                                        std::to_string(method_);
            if (writeSysfs(t.sta_cfr_path, cfr_val)) {
                DriverAuditLogger::instance().log("CFR", "UPDATE_PERIOD", t.mac, "val=" + cfr_val);
                any_ok = true;
            }
        }
    }
    return any_ok;
}

int CFRController::getRelayFd() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return relay_fd_;
}

size_t CFRController::getActiveChannelCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    size_t count = 0;
    for (const auto &ch : channels_) {
        if (ch.relay_fd >= 0) ++count;
    }
    return count;
}

CFRController::RelayReadResult CFRController::readRelayAny(uint8_t *buf, size_t max_bytes, int timeout_ms) {
    struct FdSlot {
        size_t channel_index;
        int fd;
        std::string iface;
        std::string hw;
    };
    std::vector<FdSlot> slots;
    size_t cursor = 0;
    size_t total_channels = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!running_) return {};
        total_channels = channels_.size();
        for (size_t i = 0; i < channels_.size(); ++i) {
            if (channels_[i].relay_fd >= 0) {
                slots.push_back({i, channels_[i].relay_fd, channels_[i].iface, channels_[i].hw});
            }
        }
        if (slots.empty() && relay_fd_ >= 0) {
            slots.push_back({0, relay_fd_, iface_, hw_});
            total_channels = 1;
        }
        cursor = poll_cursor_;
    }
    if (slots.empty()) return {};

    std::vector<struct pollfd> pfds(slots.size());
    for (size_t i = 0; i < slots.size(); ++i) {
        pfds[i].fd = slots[i].fd;
        pfds[i].events = POLLIN;
        pfds[i].revents = 0;
    }
    const int pret = poll(pfds.data(), pfds.size(), timeout_ms);
    if (pret <= 0) return {};

    const size_t nslots = slots.size();
    for (size_t step = 0; step < nslots; ++step) {
        const size_t i = (cursor + step) % nslots;
        if (pfds[i].revents & (POLLERR | POLLNVAL)) {
            RelayReadResult err_res;
            err_res.status = -1;
            err_res.channel_index = slots[i].channel_index;
            err_res.iface = slots[i].iface;
            err_res.hw = slots[i].hw;
            return err_res;
        }
    }

    for (size_t step = 0; step < nslots; ++step) {
        const size_t i = (cursor + step) % nslots;
        if (!(pfds[i].revents & POLLIN)) continue;
        const ssize_t n = read(slots[i].fd, buf, max_bytes);
        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) continue;
            RelayReadResult err_res;
            err_res.status = -1;
            err_res.channel_index = slots[i].channel_index;
            err_res.iface = slots[i].iface;
            err_res.hw = slots[i].hw;
            return err_res;
        }
        if (n > 0) {
            {
                std::lock_guard<std::mutex> lock(mutex_);
                poll_cursor_ = (i + 1) % nslots;
            }
            if (total_channels <= 1) {
                onRawBytesRead(buf, static_cast<size_t>(n));
            }
            RelayReadResult ok;
            ok.status = 1;
            ok.bytes = static_cast<size_t>(n);
            ok.channel_index = slots[i].channel_index;
            ok.iface = slots[i].iface;
            ok.hw = slots[i].hw;
            return ok;
        }
    }
    return {};
}

ssize_t CFRController::readRelay(uint8_t *buf, size_t max_bytes, int timeout_ms) {
    RelayReadResult r = readRelayAny(buf, max_bytes, timeout_ms);
    if (r.status < 0) return -1;
    if (r.status == 0) return 0;
    return static_cast<ssize_t>(r.bytes);
}

void CFRController::onRawBytesRead(const uint8_t *buf, size_t len) {
    if (!buf || len == 0) return;
    std::lock_guard<std::mutex> lock(mutex_);
    if (!running_) return;
    raw_sha256_.update(buf, len);
    raw_bytes_ += len;

    if (recording_active_ && raw_stream_.is_open()) {
        bytes_since_space_check_ += len;
        if (bytes_since_space_check_ >= 2ULL * 1024ULL * 1024ULL) {
            bytes_since_space_check_ = 0;
            struct statvfs vfs {};
            if (statvfs("/tmp", &vfs) == 0) {
                const uint64_t avail_bytes = static_cast<uint64_t>(vfs.f_bavail) * static_cast<uint64_t>(vfs.f_frsize);
                if (avail_bytes < kMinFreeTmpBytes) {
                    raw_stream_.close();
                    recording_active_ = false;
                    last_error_ = "Cảnh báo: /tmp dưới 32 MB trống — đã ngừng ghi đĩa raw.bin (live stream vẫn chạy).";
                    return;
                }
            }
        }
        raw_stream_.write(reinterpret_cast<const char *>(buf), static_cast<std::streamsize>(len));
        last_captured_size_ = static_cast<size_t>(raw_bytes_);
    }
}

void CFRController::renewLease() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (running_) {
        last_lease_at_ = std::chrono::steady_clock::now();
    }
}

void CFRController::finalizeSessionMetadata(const std::string &stimulus_json,
                                            const CSIParser::Stats &parser_stats) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (session_dir_.empty()) return;

    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::is_directory(session_dir_, ec)) return;

    if (!stimulus_json.empty()) {
        std::ofstream stim_out(stimulus_file_path_, std::ios::trunc);
        if (stim_out) {
            stim_out << stimulus_json << '\n';
        }
    }

    const std::string sha = final_sha256_.empty() ? raw_sha256_.finalHex() : final_sha256_;
    final_sha256_ = sha;

    std::ofstream sess_out(session_file_path_, std::ios::trunc);
    if (sess_out) {
        sess_out << "{\"session_id\":\"" << session_id_ << "\""
                 << ",\"capture_mode\":\"" << capture_mode_ << "\""
                 << ",\"profile\":\"" << profile_ << "\""
                 << ",\"target_mac\":\"" << target_mac_ << "\""
                 << ",\"target_ip\":\"" << target_ip_ << "\""
                 << ",\"targets\":[";
        for (size_t i = 0; i < targets_.size(); ++i) {
            if (i > 0) sess_out << ",";
            sess_out << "{\"mac\":\"" << targets_[i].mac << "\""
                     << ",\"ip\":\"" << targets_[i].ip << "\""
                     << ",\"bandwidth\":" << targets_[i].bandwidth
                     << ",\"requested_bandwidth\":" << targets_[i].requested_bandwidth
                     << ",\"bandwidth_fallback\":" << (targets_[i].bandwidth_fallback ? "true" : "false")
                     << ",\"cfr_enabled\":" << (targets_[i].cfr_enabled ? "true" : "false") << "}";
        }
        sess_out << "]"
                 << ",\"iface\":\"" << iface_ << "\""
                 << ",\"bandwidth\":" << bandwidth_
                 << ",\"requested_bandwidth\":" << requested_bandwidth_
                 << ",\"bandwidth_fallback\":" << (bandwidth_fallback_ ? "true" : "false")
                 << ",\"period_ms\":" << period_
                 << ",\"probe_interval_ms\":" << probe_interval_ms_
                 << ",\"probe_protocol\":\"" << probe_protocol_ << "\""
                 << ",\"raw_bytes\":" << raw_bytes_
                 << ",\"sha256\":\"" << sha << "\""
                 << ",\"frames_valid\":" << parser_stats.frames_valid
                 << ",\"frames_filtered_mac\":" << parser_stats.frames_filtered_mac
                 << ",\"frames_incomplete\":" << parser_stats.frames_incomplete
                 << ",\"tsf_duplicates\":" << parser_stats.tsf_duplicates
                 << ",\"tsf_resets\":" << parser_stats.tsf_resets
                 << ",\"tsf_out_of_order\":" << parser_stats.tsf_out_of_order
                 << ",\"frame_sync_drops\":" << parser_stats.frame_sync_drops
                 << ",\"frames_zero_rxmeta\":" << parser_stats.frames_zero_rxmeta
                 << ",\"frames_partial_bw\":" << parser_stats.frames_partial_bw
                 << ",\"frames_partial_bw_mask\":" << parser_stats.frames_partial_bw_mask
                 << ",\"frames_partial_bw_amp\":" << parser_stats.frames_partial_bw_amp
                 << ",\"frames_partial_bw_dup\":" << parser_stats.frames_partial_bw_dup
                 << ",\"frames_partial_bw_b23_rescued\":" << parser_stats.frames_partial_bw_b23_rescued
                 << ",\"frames_partial_bw_single_sb_rescued\":" << parser_stats.frames_partial_bw_single_sb_rescued
                 << "}\n";
    }
}

bool CFRController::stopCapture(const std::string &reason) {
    std::lock_guard<std::mutex> lock(mutex_);
    bool ret = stopCaptureLocked();
    if (!reason.empty()) {
        last_error_ = reason;
    }
    return ret;
}

bool CFRController::isRunning() {
    std::lock_guard<std::mutex> lock(mutex_);
    checkProcessAliveLocked();
    checkTargetConnectionLocked();
    checkSafetyGuardLocked();
    return running_;
}

bool CFRController::isCapturingLive() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!running_ || target_mac_.empty()) return false;
    if (relay_fd_ >= 0) return true;
    for (const auto &ch : channels_) {
        if (ch.relay_fd >= 0) return true;
    }
    return false;
}

std::string CFRController::getCaptureIface() const {
    return iface_;
}

std::string CFRController::getTargetMac() const {
    return target_mac_;
}

float CFRController::getFrequencyFromIface(const std::string &iface) {
    if (iface.empty()) return 5210.0f;

    std::string cmd = "iw dev " + iface + " info 2>/dev/null";
    FILE *pipe = popen(cmd.c_str(), "r");
    if (pipe) {
        char buf[256];
        float found_freq = 0.0f;
        while (fgets(buf, sizeof(buf), pipe)) {
            std::string line(buf);
            size_t cpos = line.find("center1:");
            if (cpos != std::string::npos) {
                try {
                    found_freq = std::stof(line.substr(cpos + 8));
                    break;
                } catch (...) {}
            }
            size_t mpos = line.find(" MHz)");
            if (mpos != std::string::npos) {
                size_t lparen = line.rfind('(', mpos);
                if (lparen != std::string::npos && mpos > lparen + 1) {
                    try {
                        found_freq = std::stof(line.substr(lparen + 1, mpos - lparen - 1));
                    } catch (...) {}
                }
            }
        }
        pclose(pipe);
        if (found_freq > 1000.0f) {
            return found_freq;
        }
    }

    // Heuristic fallback
    if (iface.find(".1-") != std::string::npos || iface.find("2.4") != std::string::npos ||
        iface.find("2g") != std::string::npos) {
        return 2412.0f;
    } else if (iface.find("6g") != std::string::npos || iface.find("6G") != std::string::npos) {
        return 6130.0f;
    }
    return 5210.0f;
}

void CFRController::refreshFrequencyCacheLocked(const std::string &iface) const {
    std::string target_iface = iface.empty() ? iface_ : iface;
    if (target_iface.empty()) target_iface = "phy00.0-0";
    if (target_iface == cached_iface_for_freq_ && cached_center_freq_mhz_ > 1000.0f) {
        return;
    }
    cached_iface_for_freq_ = target_iface;
    cached_center_freq_mhz_ = getFrequencyFromIface(target_iface);
    if (cached_center_freq_mhz_ < 3000.0f) {
        cached_band_name_ = "2.4 GHz";
    } else if (cached_center_freq_mhz_ >= 5925.0f) {
        cached_band_name_ = "6 GHz";
    } else {
        cached_band_name_ = "5.2 GHz";
    }
}

float CFRController::getCenterFreqMHz() const {
    if (cached_iface_for_freq_ != iface_ || cached_center_freq_mhz_ <= 0.0f) {
        std::lock_guard<std::mutex> lock(const_cast<std::mutex &>(mutex_));
        refreshFrequencyCacheLocked(iface_);
    }
    return cached_center_freq_mhz_;
}

std::string CFRController::getBandName() const {
    if (cached_iface_for_freq_ != iface_ || cached_band_name_.empty()) {
        std::lock_guard<std::mutex> lock(const_cast<std::mutex &>(mutex_));
        refreshFrequencyCacheLocked(iface_);
    }
    return cached_band_name_;
}

bool CFRController::isTargetConnected() {
    std::lock_guard<std::mutex> lock(mutex_);
    return isTargetStationConnectedLocked();
}

bool CFRController::stopCaptureLocked() {
    const int ext_pid = getLiveExternalSpoolOwnerPid();
    if (!running_ && !lock_owned_) {
        if (ext_pid > 0) {
            DriverAuditLogger::instance().log("CFR", "STOP_SKIPPED_EXTERNAL_LOCK", target_mac_,
                "pid=" + std::to_string(ext_pid));
            return true;
        }
        for (auto &ch : channels_) {
            if (ch.relay_fd >= 0) {
                close(ch.relay_fd);
                ch.relay_fd = -1;
            }
        }
        channels_.clear();
        if (relay_fd_ >= 0) {
            close(relay_fd_);
            relay_fd_ = -1;
        }
        if (raw_stream_.is_open()) {
            raw_stream_.flush();
            raw_stream_.close();
        }
        recording_active_ = false;
        pid_ = -1;
        return true;
    }

    DriverAuditLogger::instance().log("CFR", "STOP_BEGIN", target_mac_,
        "iface=" + iface_ + " radios=" + std::to_string(channels_.size()) +
        " pid=" + std::to_string(pid_));

    // =========================================================================
    // NGUYÊN TẮC BẢO VỆ DRIVER ATH12K & KERNEL KHI DỪNG:
    // DRIVER FIRST, PROCESS SECOND (PHẦN CỨNG TRƯỚC, TIẾN TRÌNH SAU)
    // =========================================================================

    // 1. Tắt cfr_capture trên mọi station debugfs ĐẦU TIÊN (Driver First)
    namespace fs = std::filesystem;
    std::error_code ec;
    for (auto &t : targets_) {
        if (t.cfr_enabled && !t.sta_cfr_path.empty() && fs::exists(t.sta_cfr_path, ec)) {
            writeSysfs(t.sta_cfr_path, "0 0 0 0", true);
        }
        t.cfr_enabled = false;
    }
    if (targets_.empty() && !target_mac_.empty() && !iface_.empty()) {
        std::string mac_lower = toLower(target_mac_);
        std::string sta_cfr_path = "/sys/kernel/debug/ieee80211/" + phy_ +
                                   "/netdev:" + iface_ + "/stations/" +
                                   mac_lower + "/link-0/cfr_capture";
        if (!fs::exists(sta_cfr_path, ec)) {
            sta_cfr_path = "/sys/kernel/debug/ieee80211/" + phy_ +
                           "/netdev:" + iface_ + "/stations/" + mac_lower +
                           "/cfr_capture";
        }
        if (fs::exists(sta_cfr_path, ec)) {
            writeSysfs(sta_cfr_path, "0 0 0 0", true);
        }
    }

    // 2. Chờ 50ms để DMA và ngắt phần cứng của chip Wi-Fi hoàn tất các frame dở dang
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    // 3. Tắt enable_cfr trên TẤT CẢ các radio đang mở TIẾP THEO để tắt hoàn toàn CFR engine
    if (!channels_.empty()) {
        for (auto &ch : channels_) {
            if (!ch.enable_cfr_path.empty() && fs::exists(ch.enable_cfr_path, ec)) {
                writeSysfs(ch.enable_cfr_path, "0");
            }
            if (!ch.pci_path.empty() && !ch.mac_dev.empty()) {
                std::string pci_enable_path = ch.pci_path + "/" + ch.mac_dev + "/enable_cfr";
                if (fs::exists(pci_enable_path, ec)) {
                    writeSysfs(pci_enable_path, "0");
                }
            }
            ch.hw_enabled = false;
        }
    } else {
        std::string hw_enable_path = "/sys/kernel/debug/ieee80211/" + phy_ + "/" + hw_ + "/enable_cfr";
        if (fs::exists(hw_enable_path, ec)) {
            writeSysfs(hw_enable_path, "0");
        }
        if (!pci_path_.empty() && !mac_dev_.empty()) {
            std::string pci_enable_path = pci_path_ + "/" + mac_dev_ + "/enable_cfr";
            if (fs::exists(pci_enable_path, ec)) {
                writeSysfs(pci_enable_path, "0");
            }
        }
    }

    // 4. Chờ 50ms để relayfs channel xả hết buffer còn đọng và unmap an toàn
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    // 5. Xả nốt byte cuối trên các relay_fd đang mở rồi đóng FD trực tiếp, đóng raw.bin & nhả /tmp/cfr_spool.lock
    const bool single_channel = (channels_.size() <= 1);
    auto drainChannelFd = [&](int fd) {
        if (fd < 0) return;
        uint8_t tail_buf[8192];
        if (single_channel) {
            for (int iter = 0; iter < 64; ++iter) {
                const ssize_t n = read(fd, tail_buf, sizeof(tail_buf));
                if (n <= 0) break;
                raw_sha256_.update(tail_buf, static_cast<size_t>(n));
                raw_bytes_ += static_cast<uint64_t>(n);
                if (recording_active_ && raw_stream_.is_open()) {
                    raw_stream_.write(reinterpret_cast<const char *>(tail_buf), n);
                }
            }
        } else {
            // Dual-band: tách từng bản ghi nguyên vẹn khi xả tail để không cắt ngang record giữa 2 radio
            CSIParser tail_parser;
            std::vector<CSIData> dummy_frames;
            std::vector<uint8_t> aligned;
            for (int iter = 0; iter < 64; ++iter) {
                const ssize_t n = read(fd, tail_buf, sizeof(tail_buf));
                if (n <= 0) break;
                if (recording_active_ && raw_stream_.is_open()) {
                    tail_parser.feed(tail_buf, static_cast<size_t>(n), dummy_frames, &aligned);
                    if (!aligned.empty()) {
                        raw_sha256_.update(aligned.data(), aligned.size());
                        raw_bytes_ += static_cast<uint64_t>(aligned.size());
                        raw_stream_.write(reinterpret_cast<const char *>(aligned.data()),
                                          static_cast<std::streamsize>(aligned.size()));
                    }
                }
            }
        }
        close(fd);
    };

    if (!channels_.empty()) {
        for (auto &ch : channels_) {
            if (ch.relay_fd >= 0) {
                drainChannelFd(ch.relay_fd);
                ch.relay_fd = -1;
            }
        }
        channels_.clear();
        relay_fd_ = -1;
    } else if (relay_fd_ >= 0) {
        drainChannelFd(relay_fd_);
        relay_fd_ = -1;
    }

    if (raw_stream_.is_open()) {
        raw_stream_.flush();
        raw_stream_.close();
    }
    recording_active_ = false;
    if (raw_bytes_ > 0 && final_sha256_.empty()) {
        final_sha256_ = raw_sha256_.finalHex();
    }
    if (record_raw_ && !raw_file_path_.empty()) {
        std::error_code f_ec;
        if (fs::exists(raw_file_path_, f_ec)) {
            last_captured_file_ = raw_file_path_;
            last_captured_size_ = static_cast<size_t>(fs::file_size(raw_file_path_, f_ec));
        }
    }

    pid_ = -1;
    running_ = false;
    targets_.clear();
    releaseSpoolLockLocked();
    DriverAuditLogger::instance().log("CFR", "STOP_COMPLETE", target_mac_,
        "last_file=" + last_captured_file_ + " size=" + std::to_string(last_captured_size_) +
        " sha256=" + final_sha256_);
    std::cout << "[CFR] Capture stopped (raw_bytes=" << raw_bytes_
              << ", sha256=" << (final_sha256_.empty() ? "N/A" : final_sha256_) << ")\n";
    return true;
}

CFRCaptureStatus CFRController::getStatus() {
    std::lock_guard<std::mutex> lock(mutex_);
    checkProcessAliveLocked();
    checkTargetConnectionLocked();
    checkSafetyGuardLocked();

    CFRCaptureStatus status;
    status.running = running_;
    status.capture_mode = capture_mode_;
    status.max_multi_targets = kMaxMultiTargets;
    status.target_mac = target_mac_;
    status.target_ip = target_ip_;
    status.targets = targets_;
    for (const auto &ch : channels_) {
        if (ch.relay_fd < 0) continue;
        ActiveRadioInfo ri;
        ri.iface = ch.iface;
        ri.phy = ch.phy;
        ri.hw = ch.hw;
        ri.mac_dev = ch.mac_dev;
        ri.band = ch.band;
        ri.center_freq_mhz = ch.center_freq_mhz;
        for (size_t idx : ch.target_indices) {
            if (idx < targets_.size()) {
                ri.target_macs.push_back(targets_[idx].mac);
            }
        }
        status.radios.push_back(std::move(ri));
    }
    status.iface = iface_;
    status.phy = phy_;
    status.hw = hw_;
    status.mac_dev = mac_dev_;
    status.pci_path = pci_path_;
    status.profile = profile_;
    status.pid = pid_;
    status.bandwidth = bandwidth_;
    status.requested_bandwidth = requested_bandwidth_;
    status.bandwidth_fallback = bandwidth_fallback_;
    status.period = period_;
    status.probe_interval_ms = probe_interval_ms_;
    status.probe_protocol = probe_protocol_;
    status.record_raw = record_raw_;
    status.recording_active = recording_active_;
    status.strict_80mhz = strict_80mhz_;
    status.filter_mac = filter_mac_;
    status.lease_sec = lease_sec_;
    status.session_id = session_id_;
    status.sha256 = final_sha256_;
    status.raw_bytes = raw_bytes_;
    if (running_) {
        const auto now = std::chrono::steady_clock::now();
        status.uptime_sec = static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::seconds>(now - start_time_)
                .count());
    } else {
        status.uptime_sec = 0;
    }
    status.last_error = last_error_;

    if (last_captured_file_.empty()) {
        std::string dump_path;
        size_t dump_size = 0;
        if (findNewestRawInDir(kSessionsRoot, dump_path, dump_size, "raw.bin")) {
            last_captured_file_ = dump_path;
            last_captured_size_ = dump_size;
        }
    }

    if (!last_captured_file_.empty()) {
        namespace fs = std::filesystem;
        status.latest_file = fs::path(last_captured_file_).parent_path().filename().string() +
                             "/" + fs::path(last_captured_file_).filename().string();
        status.latest_file_size = last_captured_size_;
    }
    status.stimulus_file = stimulus_file_path_;
    status.session_file = session_file_path_;

    status.available_bandwidths = getAvailableBandwidths(iface_, target_mac_);
    if (cached_iface_for_freq_ != iface_ || cached_center_freq_mhz_ <= 0.0f) {
        refreshFrequencyCacheLocked(iface_);
    }
    status.center_freq_mhz = cached_center_freq_mhz_;
    status.band_name = cached_band_name_;

    return status;
}

std::vector<int> CFRController::getAvailableBandwidths(const std::string &iface,
                                                      const std::string &mac) const {
    std::string test_iface = iface.empty() ? (iface_.empty() ? "phy00.0-0" : iface_) : iface;
    std::string cache_key = test_iface + "_" + mac;
    auto now = std::chrono::steady_clock::now();
    if (cache_key == cached_iface_for_bw_ && !cached_available_bandwidths_.empty() &&
        std::chrono::duration_cast<std::chrono::seconds>(now - last_bw_query_time_).count() < 10) {
        return cached_available_bandwidths_;
    }

    int iface_max_bw = 0; // 0: 20MHz, 1: 40MHz, 2: 80MHz, 3: 160MHz, 4: 320MHz

    // 1. Kiểm tra băng thông hoạt động thực tế của interface qua `iw dev <iface> info`
    std::string cmd = "iw dev " + test_iface + " info 2>/dev/null";
    FILE *pipe = popen(cmd.c_str(), "r");
    if (pipe) {
        char buf[256];
        while (fgets(buf, sizeof(buf), pipe)) {
            std::string line(buf);
            size_t pos = line.find("width:");
            if (pos != std::string::npos) {
                if (line.find("320 MHz", pos) != std::string::npos)
                    iface_max_bw = 4;
                else if (line.find("160 MHz", pos) != std::string::npos)
                    iface_max_bw = 3;
                else if (line.find("80 MHz", pos) != std::string::npos)
                    iface_max_bw = 2;
                else if (line.find("40 MHz", pos) != std::string::npos)
                    iface_max_bw = 1;
                else if (line.find("20 MHz", pos) != std::string::npos)
                    iface_max_bw = 0;
                break;
            }
        }
        pclose(pipe);
    } else {
        if (test_iface.find(".2-") != std::string::npos ||
            test_iface.find(".0-") != std::string::npos ||
            test_iface.find("5G") != std::string::npos ||
            test_iface.find("6G") != std::string::npos) {
            iface_max_bw = 2; // 80 MHz cho 5GHz/6GHz
        } else {
            iface_max_bw = 0; // 20 MHz cho 2.4GHz
        }
    }

    // 2. Nếu có MAC cụ thể, đối chiếu năng lực hỗ trợ của client qua debugfs
    int station_max_bw = iface_max_bw;
    if (!mac.empty()) {
        std::string mac_lower = toLower(mac);
        std::string phy = getPhyFromIface(test_iface);
        std::string base = "/sys/kernel/debug/ieee80211/" + phy + "/netdev:" + test_iface + "/stations/" + mac_lower + "/link-0/";
        namespace fs = std::filesystem;
        std::error_code ec;
        if (!fs::is_directory(base, ec)) {
            base = "/sys/kernel/debug/ieee80211/" + phy + "/netdev:" + test_iface + "/stations/" + mac_lower + "/";
        }

        if (fs::is_directory(base, ec)) {
            auto readCap = [&](const std::string &fname) -> std::string {
                std::ifstream f(base + fname);
                if (!f) return "";
                std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
                return s;
            };

            std::string eht = readCap("eht_capa");
            std::string he = readCap("he_capa");
            std::string vht = readCap("vht_capa");
            std::string ht = readCap("ht_capa");

            if (!eht.empty() && eht.find("not supported") == std::string::npos) {
                station_max_bw = (eht.find("320") != std::string::npos) ? 4 : 3;
            } else if (!he.empty() && he.find("not supported") == std::string::npos) {
                station_max_bw = (he.find("160") != std::string::npos) ? 3 : 2;
            } else if (!vht.empty() && vht.find("not supported") == std::string::npos) {
                station_max_bw = (vht.find("160") != std::string::npos) ? 3 : 2;
            } else if (!ht.empty()) {
                if (ht.find("HT40") != std::string::npos && ht.find("No DSSS/CCK HT40") == std::string::npos) {
                    station_max_bw = 1;
                } else {
                    station_max_bw = 0;
                }
            } else {
                station_max_bw = 0;
            }
        }

        // Đối chiếu băng thông đàm phán thực tế (max_STA_phymode) để tránh hứa ảo 80 MHz cho STA phymode 9 (40 MHz)
        if (station_max_bw > 0) {
            std::string hcmd = "hostapd_cli -i " + test_iface + " sta " + mac_lower + " 2>/dev/null";
            FILE *hpipe = popen(hcmd.c_str(), "r");
            if (hpipe) {
                char hbuf[256];
                while (fgets(hbuf, sizeof(hbuf), hpipe)) {
                    std::string hline(hbuf);
                    if (hline.rfind("max_STA_phymode=", 0) == 0) {
                        const int neg_bw = ActiveProber::parseMaxStaPhymodeBw(hline);
                        if (neg_bw >= 0) {
                            station_max_bw = std::min(station_max_bw, neg_bw);
                        }
                        break;
                    }
                }
                pclose(hpipe);
            }
        }
    }

    int effective_max = std::min(iface_max_bw, station_max_bw);
    std::vector<int> result;
    for (int i = 0; i <= effective_max; ++i) {
        result.push_back(i);
    }
    std::vector<int> final_res = result.empty() ? std::vector<int>{0} : result;
    cached_iface_for_bw_ = cache_key;
    cached_available_bandwidths_ = final_res;
    last_bw_query_time_ = now;
    return final_res;
}

std::string CFRController::getLatestCaptureFilePath(size_t *file_size,
                                                    const std::string &kind) {
    std::lock_guard<std::mutex> lock(mutex_);
    namespace fs = std::filesystem;
    std::error_code ec;

    std::string target_path;
    if (kind == "stimulus") {
        target_path = stimulus_file_path_;
    } else if (kind == "session") {
        target_path = session_file_path_;
    } else {
        target_path = last_captured_file_;
        if (target_path.empty()) {
            std::string dump_path;
            size_t dump_size = 0;
            if (findNewestRawInDir(kSessionsRoot, dump_path, dump_size, "raw.bin")) {
                last_captured_file_ = dump_path;
                last_captured_size_ = dump_size;
                target_path = dump_path;
            }
        }
    }

    if (!target_path.empty() && fs::exists(target_path, ec) &&
        fs::is_regular_file(target_path, ec)) {
        const size_t sz = static_cast<size_t>(fs::file_size(target_path, ec));
        if (file_size) *file_size = sz;
        return target_path;
    }
    return "";
}

void CFRController::summarizeTargetBandwidths(const std::vector<CaptureTargetStatus> &targets,
                                              int &out_bw, int &out_req_bw,
                                              bool &out_fallback, std::string &out_bw_list) {
    out_bw = 0;
    out_req_bw = 0;
    out_fallback = false;
    out_bw_list.clear();
    if (targets.empty()) return;

    int max_active_bw = 0;
    int max_req_bw = 0;
    bool has_enabled = false;
    for (const auto &t : targets) {
        if (!out_bw_list.empty()) out_bw_list += "/";
        out_bw_list += std::to_string(t.cfr_enabled ? t.bandwidth : -1);
        if (t.bandwidth_fallback) out_fallback = true;
        if (t.cfr_enabled) {
            if (!has_enabled || t.bandwidth > max_active_bw) max_active_bw = t.bandwidth;
            if (!has_enabled || t.requested_bandwidth > max_req_bw) max_req_bw = t.requested_bandwidth;
            has_enabled = true;
        }
    }
    out_bw = has_enabled ? max_active_bw : targets.front().bandwidth;
    out_req_bw = has_enabled ? max_req_bw : targets.front().requested_bandwidth;
}
