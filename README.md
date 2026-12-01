# VNPT Edge CSI Router

Hệ thống thu thập và xử lý thông tin kênh truyền sóng Wi-Fi (CSI - Channel State Information) phục vụ phát hiện chuyển động và nhận diện cử chỉ chạy trực tiếp trên router OpenWrt (chipset Qualcomm IPQ5210 / IPQ9650, driver `ath12k`).

---

## 1. Kiến trúc hệ thống

```mermaid
flowchart TD
    subgraph USER_SPACE["User Space (Không gian người dùng)"]
        subgraph P5243["Port 5243: edge_csi_daemon"]
            PROBER["Active Prober (100Hz ICMP)"]
            PARSER["CSI Parser"]
            MOTION["Motion Engine (Pearson)"]
            DIST["Distance Estimator (IFFT)"]
            LINK["Link Stability Estimator"]
            HTTP1["HTTP & SSE Server"]
            PROBER --> PARSER --> MOTION & DIST & LINK --> HTTP1
        end

        subgraph P8082["Port 8082: wake-score-web"]
            NATIVE["wake_native (ARM64)"]
            FEAT["15-Feature Extractor"]
            M5R["Logistic Regression M5R"]
            FSM["6-Phase State Machine"]
            HTTP2["HTTP Server (score.html)"]
            NATIVE --> FEAT --> M5R --> FSM --> HTTP2
        end

        LOCK[("/tmp/cfr_spool.lock")]
        UI["Web Dashboard UI (Port 5243)"]

        P5243 <-->|Hardware lock| LOCK
        P8082 <-->|Hardware lock| LOCK
        HTTP1 --> UI
        HTTP2 -.->|iframe| UI
    end

    subgraph KERNEL_SPACE["Kernel Space (Không gian nhân Linux)"]
        subgraph DRIVERS["Drivers & BSP"]
            ATH["Qualcomm ath12k Driver"]
            CFR["debugfs Relay (cfr_capture0)"]
            ATH --> CFR
        end
        subgraph CORE["Linux Core & Network"]
            CFG["cfg80211 / mac80211"]
            NET["TCP/IP & Raw Sockets"]
        end
    end

    subgraph HW["Hardware Layer (Tầng phần cứng)"]
        SOC["Qualcomm SoC (IPQ5210 / IPQ9650)"]
        RF["3 Antennas (3x3 MIMO, 5 GHz, 80 MHz)"]
        RF --> SOC
    end

    SOC --> ATH
    CFR -->|CFR Raw Frames| P5243
    CFR -->|CFR Raw Frames| P8082
```

```text
====================================================================================
                                    USER SPACE
  +---------------------------------------+   +------------------------------------+
  |      edge_csi_daemon (Port 5243)      |   |     wake-score-web (Port 8082)     |
  |  - Active Prober (100Hz ICMP)         |   |  - wake_native (ARM64)             |
  |  - CSI Parser                         |   |  - 15-Feature Extractor            |
  |  - Motion Engine (Pearson)            |   |  - M5R Logistic Model              |
  |  - Distance Estimator (IFFT)          |   |  - 6-Phase State Machine           |
  |  - Link Stability Estimator           |   |  - HTTP Server (score.html)        |
  |  - HTTP & SSE Server                  |   +------------------------------------+
  +---------------------------------------+                      |
                      |                                          | (iframe)
                      +--------------------> [ Web Dashboard ] <-+
                                                    |
                      [ Lock Sync ]: /tmp/cfr_spool.lock
====================================================================================
                                   KERNEL SPACE
  [ Drivers & BSP ]:    Qualcomm ath12k Wi-Fi Driver | debugfs CFR relay
  [ Linux Core & Net ]: cfg80211 | mac80211 | TCP/IP Stack | Raw Socket
====================================================================================
                                  HARDWARE LAYER
  [ SoC ]: Qualcomm IPQ5210 / IPQ9650 (ARM64)
  [ RF ]:  3 Antennas (3x3 MIMO, 5 GHz, 80 MHz, 624 Subcarriers)
====================================================================================
```

---

## 2. Giải thích thiết kế hệ thống

### Phân tầng kiến trúc (Layered Architecture)
- **Tầng phần cứng và nhân (Hardware & Kernel)**: Chipset Wi-Fi Qualcomm thu nhận tín hiệu từ 3 ăng-ten (băng tần 5 GHz, băng thông 80 MHz, 624 sóng mang con). Driver `ath12k` trích xuất thông tin CSI thô và đẩy lên không gian người dùng thông qua cơ chế debugfs relay tại đường dẫn `/sys/kernel/debug/.../cfr_capture0`.
- **Tầng không gian người dùng (User Space)**: Toàn bộ thuật toán tiền xử lý, tính toán chuyển động và suy luận AI được thực thi độc lập ở tầng người dùng. Thiết kế này giúp bảo vệ tính ổn định của hệ điều hành OpenWrt, tránh nguy cơ gây lỗi hệ thống hoặc treo router khi tiến trình ứng dụng gặp sự cố.

### Phân tách hai tiến trình độc lập (Dual-Daemon Isolation)
Hệ thống chia làm hai tiến trình riêng biệt để tối ưu tài nguyên tính toán:
- **Tiến trình giám sát môi trường (`edge_csi_daemon` - Port 5243)**: Chịu trách nhiệm gửi gói tin mồi (Active Prober 100Hz ICMP), phân giải khung CSI, tính toán điểm chuyển động (Motion Score), ước lượng khoảng cách (IFFT) và đánh giá độ ổn định liên kết. Tiến trình này chạy nền liên tục với mức tiêu thụ tài nguyên rất thấp (<5% CPU, <3.5 MB RAM).
- **Tiến trình nhận diện cử chỉ AI (`wake-score-web` + `wake_native` - Port 8082)**: Chịu trách nhiệm trích xuất ma trận 15 đặc trưng và chạy mô hình hồi quy Logistic M5R kết hợp máy trạng thái 6 pha. Tách riêng tiến trình này giúp cô lập tác vụ tính toán học máy chuyên sâu khỏi luồng xử lý giám sát chuyển động chính.
- **Cơ chế khóa tài nguyên (`/tmp/cfr_spool.lock`)**: Driver chỉ cho phép một bên đọc trực tiếp luồng dữ liệu CFR tại một thời điểm. Hai tiến trình phối hợp thông qua cơ chế khóa tệp `/tmp/cfr_spool.lock` để đảm bảo không bị xung đột tài nguyên khi chuyển đổi tác vụ.

### Tích hợp giao diện hợp nhất (Unified Web Interface)
- Web server cổng 5243 đóng vai trò là giao diện chính (Dashboard).
- Giao diện nhận diện cử chỉ từ cổng 8082 được nhúng trực tiếp vào Tab 2 thông qua thẻ `iframe`.
- Hai giao diện giao tiếp đồng bộ trạng thái qua API `postMessage` của trình duyệt, cung cấp trải nghiệm điều khiển tập trung trên một địa chỉ IP và một cổng duy nhất.

---

## 3. Kịch bản vận hành (`start_all.sh` và `stop_all.sh`)

Hệ thống được quản lý thông qua hai file script:

### `start_all.sh`
Khởi chạy cả hai dịch vụ trên cổng 5243 và 8082:
- Kiểm tra các file thực thi, file mô hình `models/M5R_logistic.txt` và thư mục web.
- Dọn dẹp tiến trình cũ, xóa file lock `/tmp/cfr_spool.lock` và reset trạng thái CFR trên driver.
- Khởi chạy supervisor chạy ngầm giám sát tiến trình cổng 8082 (tự khởi động lại sau 2 giây nếu tiến trình bị thoát).
- Khởi chạy `edge_csi_daemon` (cổng 5243). Khi nhận tín hiệu dừng (Ctrl+C hoặc kill), script sẽ tự động dừng toàn bộ tiến trình phụ liên quan.

### `stop_all.sh`
Dừng toàn bộ hệ thống và giải phóng tài nguyên:
- Dừng supervisor và các tiến trình: `edge_csi_daemon`, `wake-score-web`, `wake_native`, `cfr_test_app`.
- Xóa các file lock và file tạm trong `/tmp` (`cfr_spool.lock`, `wake_ready_*`, `edge_csi_dump.bin`).
- Tắt chế độ CFR capture trên driver (`echo 0 > enable_cfr`).

---

## 4. Biên dịch và triển khai

### Bước 1: Biên dịch trên máy tính (WSL / Linux)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
```
Mục tiêu `dist` sẽ tự động đóng gói toàn bộ file thực thi, mô hình, script và web vào thư mục `build/build_demo/`.

### Bước 2: Chép sang Router
```bash
scp -O -r build/build_demo/* root@192.168.5.1:/root/build_demo/
```
*(Thay IP router nếu địa chỉ khác, ví dụ 192.168.10.1)*

### Bước 3: Chạy trên Router
SSH vào router và chạy:
```bash
sh /root/build_demo/start_all.sh
```

### Bước 4: Mở giao diện Web
Truy cập qua trình duyệt:
```text
http://192.168.5.1:5243/
```

### Dừng hệ thống
SSH vào router và chạy:
```bash
sh /root/build_demo/stop_all.sh
```

---

## 5. Các thuật toán chính trong mã nguồn

1. **Phát hiện chuyển động - Motion Score (`src/motion.cpp`)**:
   - Tính hệ số tương quan Pearson giữa các khung CSI liên tiếp trên 208 sóng mang con của 3 anten.
   - Kết hợp độ lệch tương quan (decorrelation 75%) và vi sai biên độ nhóm subcarrier mạnh nhất (top difference 25%).
   - Sử dụng cửa sổ trượt 10 mẫu (100ms) và ngưỡng trễ (hysteresis) thích ứng theo mức nền tĩnh để tránh kích hoạt sai khi AGC của phần cứng thay đổi mức khuếch đại.

2. **Nhận diện cử chỉ chữ V (`models/M5R_logistic.txt` & `wake_native`)**:
   - Trích xuất 15 đặc trưng biên độ và pha từ cửa sổ 40 khung CSI (400ms).
   - Phân loại bằng mô hình hồi quy Logistic (M5R), sử dụng đặc trưng đồng pha (`phase_coherence_p90`) để phân biệt chuyển động tay có chủ đích với chuyển động đi lại ngẫu nhiên trong phòng.
   - Máy trạng thái 6 pha kiểm tra tính hợp lệ về thời gian và quỹ đạo của cử chỉ (pha xuống 0.20-0.40s, dừng đáy 0.10-0.20s, pha lên 0.20-0.40s).

3. **Ước lượng khoảng cách (`src/distance_estimator.cpp`)**:
   - Sử dụng thuật toán IFFT 256 điểm để tính hàm đáp ứng xung kênh truyền (Power Delay Profile), tách thành phần truyền thẳng (LoS).
   - Áp dụng mô hình suy hao Log-Distance với hệ số n từ 1.7 đến 1.8 để ước lượng khoảng cách tương đối.

4. **Đánh giá độ ổn định kết nối (`src/link_stability_estimator.cpp`)**:
   - Đánh giá chất lượng liên kết Wi-Fi dựa trên biến thiên biên độ CSI theo thang điểm từ 0 đến 100.

---

## 6. Giao diện Web

Web server cổng 5243 phục vụ giao diện tại thư mục `web/` với 2 tab chính:
- **Wi-Fi Sensing**: Hiển thị trạng thái chuyển động (Tĩnh / Động), biểu đồ CSI thời gian thực, khoảng cách ước lượng, độ ổn định kết nối và công cụ kết nối Wi-Fi.
- **Demo Wi-Fi Sensing**: Nhúng giao diện từ cổng 8082 qua iframe để hiển thị quá trình nhận diện cử chỉ chữ V theo thời gian thực.
