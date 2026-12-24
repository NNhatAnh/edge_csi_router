#include "cfr_controller.hpp"
#include "csi_parser.hpp"
#include "driver_audit_logger.hpp"
#include "prober.hpp"
#include "web_server.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <string>
#include <thread>


namespace {
volatile std::sig_atomic_t stop_requested = 0;

void handleSignal(int) { stop_requested = 1; }

struct Options {
    int web_port = 5243;
    int ingest_port = 10000;
    std::string web_root = "web";
    std::string watch_directory = "/tmp";
    std::string filename_prefix = "cfr_dump_phy00_";
    std::string replay_file;
    std::string probe_ip;
    int probe_interval = 50;
    bool probe_enabled = false;
    std::string probe_iface = "br-lan";
    std::string audit_ip;
    int audit_port = 5140;
    std::string audit_file = "/root/edge_csi_audit.log";
};

void printUsage(const char *program) {
    std::cout
        << "Usage: " << program << " [options]\n"
        << "  --web-port PORT       HTTP and SSE port (default: 5243)\n"
        << "  --ingest-port PORT    TCP relay ingest port (default: 10000)\n"
        << "  --web-root PATH       Directory containing index.html, style.css "
           "and script.js\n"
        << "  --watch-dir PATH      Follow cfr_test_app relay files (default: "
           "/tmp)\n"
        << "  --prefix PREFIX       Relay filename prefix (default: "
           "cfr_dump_phy00_)\n"
        << "  --replay FILE         Replay a captured relay file for testing\n"
        << "  --probe-ip IP         Target client IP for active probing (keep-alive)\n"
        << "  --probe-interval MS   Interval in ms between active probes (default: 50)\n"
        << "  --probe-iface IFACE   Network interface for ARP probing (default: br-lan)\n"
        << "  --probe-enable        Enable active probing on startup\n"
        << "  --audit-ip IP         Remote UDP IP for microsecond driver audit logs\n"
        << "  --audit-port PORT     Remote UDP port for audit logs (default: 5140)\n"
        << "  --audit-file PATH     Local rotating audit log path (default: /root/edge_csi_audit.log)\n";
}

bool parseOptions(int argc, char **argv, Options &options) {
    bool watch_directory_explicit = false;
    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        if (argument == "--help" || argument == "-h") {
            printUsage(argv[0]);
            return false;
        }
        if (argument == "--probe-enable") {
            options.probe_enabled = true;
            continue;
        }
        if (i + 1 >= argc) {
            std::cerr << "Missing value for " << argument << '\n';
            return false;
        }

        const std::string value = argv[++i];
        try {
            if (argument == "--web-port" || argument == "-p")
                options.web_port = std::stoi(value);
            else if (argument == "--ingest-port")
                options.ingest_port = std::stoi(value);
            else if (argument == "--web-root" || argument == "-w")
                options.web_root = value;
            else if (argument == "--watch-dir") {
                options.watch_directory = value;
                watch_directory_explicit = true;
            } else if (argument == "--prefix")
                options.filename_prefix = value;
            else if (argument == "--replay")
                options.replay_file = value;
            else if (argument == "--probe-ip") {
                options.probe_ip = value;
                options.probe_enabled = true;
            } else if (argument == "--probe-interval")
                options.probe_interval = std::stoi(value);
            else if (argument == "--probe-iface")
                options.probe_iface = value;
            else if (argument == "--audit-ip")
                options.audit_ip = value;
            else if (argument == "--audit-port")
                options.audit_port = std::stoi(value);
            else if (argument == "--audit-file")
                options.audit_file = value;
            else {
                std::cerr << "Unknown option: " << argument << '\n';
                return false;
            }
        } catch (const std::exception &error) {
            std::cerr << "Invalid value for " << argument << ": "
                      << error.what() << '\n';
            return false;
        }
    }

    if (options.web_port < 1 || options.web_port > 65535 ||
        options.ingest_port < 1 || options.ingest_port > 65535 ||
        options.web_port == options.ingest_port) {
        std::cerr << "Ports must be in 1..65535 and must be different\n";
        return false;
    }
    if (!options.replay_file.empty() && !watch_directory_explicit)
        options.watch_directory.clear();
    if (!options.watch_directory.empty() && !options.replay_file.empty()) {
        std::cerr << "--watch-dir and --replay cannot be used together\n";
        return false;
    }
    return true;
}

void accumulateParserStats(CSIParser::Stats &dst, const CSIParser::Stats &src) {
    dst.frames_valid += src.frames_valid;
    dst.frames_filtered_mac += src.frames_filtered_mac;
    dst.frames_incomplete += src.frames_incomplete;
    dst.tsf_duplicates += src.tsf_duplicates;
    dst.tsf_resets += src.tsf_resets;
    dst.tsf_out_of_order += src.tsf_out_of_order;
    dst.frame_sync_drops += src.frame_sync_drops;
    dst.frames_zero_rxmeta += src.frames_zero_rxmeta;
    dst.frames_partial_bw += src.frames_partial_bw;
    dst.frames_partial_bw_mask += src.frames_partial_bw_mask;
    dst.frames_partial_bw_amp += src.frames_partial_bw_amp;
    dst.frames_partial_bw_dup += src.frames_partial_bw_dup;
    dst.frames_partial_bw_b23_rescued += src.frames_partial_bw_b23_rescued;
    dst.frames_partial_bw_single_sb_rescued += src.frames_partial_bw_single_sb_rescued;
    dst.frames_wmi_paired += src.frames_wmi_paired;
    dst.frames_relabelled += src.frames_relabelled;
    dst.frames_unpaired += src.frames_unpaired;
}

void publishBytes(CSIParser &parser, WebServer &server, CFRController *cfr_controller,
                  bool dual_band_align, const uint8_t *bytes, size_t size,
                  const std::vector<CSIParser> *all_parsers = nullptr) {
    std::vector<CSIData> frames;
    std::vector<uint8_t> aligned_records;
    std::vector<uint8_t> *raw_out = dual_band_align ? &aligned_records : nullptr;

    if (!dual_band_align) {
        server.publishRawBytes(bytes, size);
    }
    if (!parser.feed(bytes, size, frames, raw_out)) {
        std::cerr << "[Relay] Invalid or oversized relay stream\n";
        return;
    }
    if (dual_band_align && !aligned_records.empty()) {
        if (cfr_controller) {
            cfr_controller->onRawBytesRead(aligned_records.data(), aligned_records.size());
        }
        server.publishRawBytes(aligned_records.data(), aligned_records.size());
    }
    if (all_parsers && !all_parsers->empty()) {
        CSIParser::Stats total_stats{};
        for (const auto &p : *all_parsers) {
            accumulateParserStats(total_stats, p.getStats());
        }
        server.updateParserStats(total_stats);
    } else {
        server.updateParserStats(parser.getStats());
    }
    for (const CSIData &frame : frames)
        server.publish(frame);
}

bool replayFile(const std::string &path, WebServer &server) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        std::cerr << "[Replay] Cannot open " << path << '\n';
        return false;
    }

    CSIParser parser;
    uint8_t buffer[16384];
    std::vector<CSIData> frames;
    uint64_t previous_timestamp = 0;
    while (file) {
        file.read(reinterpret_cast<char *>(buffer), sizeof(buffer));
        const std::streamsize count = file.gcount();
        if (count <= 0)
            break;
        if (!parser.feed(buffer, static_cast<size_t>(count), frames)) {
            std::cerr << "[Replay] Invalid or oversized relay stream in "
                      << path << '\n';
            return false;
        }
        server.updateParserStats(parser.getStats());
        for (size_t i = 0; i < frames.size(); ++i) {
            if (previous_timestamp != 0) {
                const uint64_t current = frames[i].timestamp_ns;
                if (current > previous_timestamp) {
                    const auto delay =
                        std::chrono::nanoseconds(std::min<uint64_t>(
                            current - previous_timestamp, 500000000ULL));
                    std::this_thread::sleep_for(delay);
                }
            }
            previous_timestamp = frames[i].timestamp_ns;
            server.publish(frames[i]);
        }
    }
    parser.flush(frames);
    server.updateParserStats(parser.getStats());
    for (const CSIData &frame : frames) {
        server.publish(frame);
    }
    return true;
}

void followDirectRelay(const Options &options, WebServer &server, CFRController &cfr_controller) {
    (void)options;
    // Tách riêng 1 CSIParser cho mỗi radio (5 GHz / 2.4 GHz) để cặp bản ghi WMI (02 7a 4e cf) không bị trộn chéo
    std::vector<CSIParser> parsers(1);
    std::vector<uint8_t> buffer(32768);
    bool was_running = false;
    std::string active_session_id;
    auto last_status_check = std::chrono::steady_clock::time_point{};

    std::cout << "[Relay] Direct kernel cfr_capture0 reader ready (multi-radio isolated parsers)\n";

    auto resetParsersForStatus = [&](const CFRCaptureStatus &cstat) {
        const size_t n_radios = std::max<size_t>(1, cstat.radios.size());
        parsers.assign(n_radios, CSIParser{});
        for (size_t i = 0; i < n_radios; ++i) {
            CSIParser::Policy pol;
            pol.target_mac = cstat.target_mac;
            if (i < cstat.radios.size() && !cstat.radios[i].target_macs.empty()) {
                pol.target_macs = cstat.radios[i].target_macs;
                pol.target_mac = pol.target_macs.front();
            } else {
                for (const auto &t : cstat.targets) {
                    if (!t.mac.empty()) pol.target_macs.push_back(t.mac);
                }
            }
            pol.require_target_mac = cstat.filter_mac;
            pol.require_80mhz_3x212 = cstat.strict_80mhz;
            pol.require_complete_meta = (cstat.profile == "dataset");
            pol.deduplicate_tsf = (cstat.profile == "dataset" || cstat.probe_interval_ms < 10);
            parsers[i].setPolicy(pol);
        }
    };

    while (!stop_requested) {
        if (!options.replay_file.empty()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            continue;
        }

        const auto now = std::chrono::steady_clock::now();
        bool running = cfr_controller.isCapturingLive();
        if (!running) {
            if (was_running) {
                was_running = false;
                active_session_id.clear();
                parsers.assign(1, CSIParser{});
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }

        if (!was_running || (now - last_status_check > std::chrono::milliseconds(500))) {
            last_status_check = now;
            const CFRCaptureStatus cstat = cfr_controller.getStatus();
            if (!cstat.running) continue;
            if (!was_running || cstat.session_id != active_session_id ||
                parsers.size() != std::max<size_t>(1, cstat.radios.size())) {
                was_running = true;
                active_session_id = cstat.session_id;
                resetParsersForStatus(cstat);
            }
        }

        const CFRController::RelayReadResult res =
            cfr_controller.readRelayAny(buffer.data(), buffer.size(), 50);
        if (res.status > 0) {
            const size_t p_idx = (res.channel_index < parsers.size()) ? res.channel_index : 0;
            const bool dual_band_align = (cfr_controller.getActiveChannelCount() > 1);
            publishBytes(parsers[p_idx], server, &cfr_controller, dual_band_align,
                         buffer.data(), res.bytes, &parsers);
        } else if (res.status == 0) {
            bool any_flushed = false;
            for (auto &p : parsers) {
                std::vector<CSIData> flushed;
                p.flush(flushed);
                if (!flushed.empty()) {
                    any_flushed = true;
                    for (const CSIData &frame : flushed)
                        server.publish(frame);
                }
            }
            if (any_flushed) {
                CSIParser::Stats total_stats{};
                for (const auto &p : parsers) {
                    accumulateParserStats(total_stats, p.getStats());
                }
                server.updateParserStats(total_stats);
            }
        } else {
            std::cerr << "[Relay] cfr_capture0 read error on " << res.iface
                      << " — stopping capture safely\n";
            cfr_controller.stopCapture("Lỗi đọc trực tiếp cfr_capture0");
            was_running = false;
        }
    }
}
} // namespace

int main(int argc, char **argv) {
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--help" || std::string(argv[i]) == "-h") {
            printUsage(argv[0]);
            return 0;
        }
    }

    Options options;
    if (!parseOptions(argc, argv, options))
        return 2;

    std::signal(SIGINT, handleSignal);
    std::signal(SIGTERM, handleSignal);
    std::signal(SIGHUP, SIG_IGN);

    // Khởi tạo DriverAuditLogger: /dev/kmsg, file quay vòng, và UDP (nếu chỉ định)
    DriverAuditLogger::instance().init(options.audit_ip, options.audit_port, options.audit_file);
    DriverAuditLogger::instance().log("DAEMON", "START", "edge_csi_daemon", "Daemon initializing subsystems");

    ActiveProber prober(options.probe_iface);
    if (options.probe_enabled || !options.probe_ip.empty()) {
        std::vector<std::string> targets;
        if (!options.probe_ip.empty())
            targets.push_back(options.probe_ip);
        prober.setConfig(true, "single", targets, options.probe_interval);
    }
    prober.start();

    CFRController cfr_controller;
    WebServer server(options.web_port, options.ingest_port, options.web_root,
                     &prober, &cfr_controller);
    if (!server.start()) {
        cfr_controller.stopCapture();
        prober.stop();
        return 1;
    }

    if (!options.replay_file.empty() &&
        !replayFile(options.replay_file, server))
        return 1;

    std::thread watcher;
    if (options.replay_file.empty()) {
        watcher = std::thread(followDirectRelay, std::cref(options),
                              std::ref(server), std::ref(cfr_controller));
    }

    auto last_target_check = std::chrono::steady_clock::now();
    auto last_stats_log = std::chrono::steady_clock::now();
    bool was_capturing_active = false;
    while (!stop_requested) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));

        // Kiểm tra định kỳ kết nối thiết bị mục tiêu / PC lease nếu đang thu CFR
        const auto now = std::chrono::steady_clock::now();
        if (now - last_target_check >= std::chrono::milliseconds(1000)) {
            last_target_check = now;
            bool is_capturing = cfr_controller.isRunning();
            if (was_capturing_active && !is_capturing) {
                // Chuyển từ RUNNING sang STOPPED: Lưu nốt metadata phiên, dừng prober & reset hiệu chuẩn
                cfr_controller.finalizeSessionMetadata(
                    prober.getStatus(false).toStimulusJson(),
                    server.getParserStats());
                server.stopAndResetDeviceContexts();
                prober.setEnabled(false);
                CFRCaptureStatus cstat = cfr_controller.getStatus();
                std::cerr << "[Main] Capture stopped: "
                          << (cstat.last_error.empty() ? "Capture ended" : cstat.last_error) << '\n';
            }
            was_capturing_active = is_capturing;
        }

        // In log nhịp hoạt động 60s một lần để người dùng dễ theo dõi qua logread -e edge_csi
        if (now - last_stats_log >= std::chrono::seconds(60)) {
            last_stats_log = now;
            std::cout << "[Edge CSI] Heartbeat: prober=" << (prober.isEnabled() ? "ON" : "OFF")
                      << ", capture=" << (cfr_controller.isRunning() ? "RUNNING" : "IDLE")
                      << '\n';
        }
    }

    cfr_controller.stopCapture();
    server.stop();
    prober.stop();
    if (watcher.joinable())
        watcher.join();

    DriverAuditLogger::instance().log("DAEMON", "STOP", "edge_csi_daemon", "Daemon shutdown completed");
    DriverAuditLogger::instance().close();
    return 0;
}
