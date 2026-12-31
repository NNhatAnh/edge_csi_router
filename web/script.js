// ============================================================================
// Edge CSI Dashboard · Bilingual & Multi-Device Active Prober
// ============================================================================

const i18n = {
    vi: {
        brand_sub: 'AI GATEWAY · EDGE CSI',
        nav_workspace: 'WORKSPACE',
        tab_overview: 'Wi-Fi Sensing',
        tab_gesture_v: 'Demo Wi-Fi Sensing',
        btn_v_reset: 'Vẽ lại / Reset',
        sidebar_footer: 'Edge processing<br>Local network only',
        topbar_eyebrow: 'ĐO ĐẠC ROUTER / GIÁM SÁT CSI',
        btn_calibrate: 'Hiệu chuẩn lại',
        status_live: 'ĐÃ BẬT · LIVE',
        status_waiting: 'ĐANG CHỜ DỮ LIỆU',
        status_offline: 'MẤT KẾT NỐI',
        status_connecting: 'ĐANG KẾT NỐI',
        status_connected: 'Đã nối backend · chờ CSI',
        status_disrupted: 'Stream gián đoạn · đang nối lại',
        status_calibrating: 'Đang chờ hiệu chuẩn nền mới',
        status_packet_wait: 'Đang chờ gói (Client ngủ hoặc chu kỳ beacon thưa)',
        metric_sc: 'SUBCARRIERS',
        metric_chains: 'ANTENNA CHAINS',
        metric_stability: 'ĐỘ ỔN ĐỊNH & CHẤT LƯỢNG',
        lbl_signal: 'Sóng',
        lbl_smoothness: 'Độ mượt',
        lbl_space: 'Không gian',
        tech_details_show: '[+] Chi tiết kỹ thuật',
        tech_details_hide: '[-] Thu gọn',
        metric_motion: 'NĂNG LƯỢNG DOPPLER',
        metric_distance: 'KHOẢNG CÁCH',
        env_los: 'Truyền thẳng',
        env_standard: 'Tiêu chuẩn',
        env_nlos: 'Nhiều vật cản',
        path_loss_n: 'Hệ số n:',
        btn_calibrate: 'Hiệu chuẩn',
        metric_presence: 'CHUYỂN ĐỘNG & CỬ CHỈ',
        opt_empty_room: 'Tĩnh lặng',
        opt_human_moving: 'Có di chuyển',
        regime_macro: 'VĨ MÔ · DOPPLER 42S',
        regime_calib: 'ĐANG HIỆU CHUẨN',
        chart_tab_motion: 'Đường Doppler (dB)',
        chart_tab_heatmap: 'Heatmap Doppler',
        dkpi_energy: 'NĂNG LƯỢNG',
        dkpi_vel: 'VẬN TỐC v(t)',
        dkpi_acc: 'GIA TỐC a(t)',
        dkpi_rms: 'RMS 42 SÓNG',
        metric_wave: 'CỬ CHỈ VẪY TAY',
        wave_idle: 'KHÔNG CÓ',
        wave_detected: 'PHÁT HIỆN',
        wave_waiting: 'CHỜ DỮ LIỆU',
        caption_wave_idle: 'Chưa phát hiện cử chỉ',
        caption_wave_detected: 'Cử chỉ vẫy tay đang diễn ra',
        caption_wave_waiting: 'Cần luồng CSI 80 MHz (BW=2)',
        metric_framerate: 'TỐC ĐỘ GÓI',
        caption_waiting_csi: 'Chờ dữ liệu CSI',
        caption_framerate: 'Tốc độ nhận gần nhất',
        presence_moving: 'CÓ CHUYỂN ĐỘNG',
        presence_empty: 'TĨNH LẶNG',
        presence_calibrating: 'ĐANG HIỆU CHUẨN',
        caption_moving: 'Phát hiện chuyển động người / bước đi / cử động',
        caption_empty: 'Không phát hiện chuyển động vĩ mô',
        caption_calibrating: 'Đang tích lũy tín hiệu Doppler để hiệu chuẩn nền',
        label_chain: 'CHAIN',
        chart_empty_title: 'Đang chờ dữ liệu CSI',
        chart_empty_desc: 'Kết nối relay stream trên router để bắt đầu quan sát',
        ctx_eyebrow: 'BỐI CẢNH THU THẬP',
        ctx_title: 'Frame hiện tại',
        ctx_bw: 'Mã băng thông kênh',
        note_eyebrow: 'GHI CHÚ TÍN HIỆU',
        note_title: 'Đọc dữ liệu chính xác',
        note_p1: 'Hệ thống phân tích chuyển động vĩ mô bằng STFT Doppler 2,5–45 Hz trên 42 sóng mang siêu phẳng tự hiệu chuẩn (bù AGC Block 2–3, lọc Hampel, Butterworth HP 2 Hz, Energy Gate mềm).',
        note_p2: 'Biên độ là giá trị I/Q thô, chưa quy đổi sang dBm. Tính năng Active Probing duy trì xung nhịp liên tục 20-50 Hz kể cả khi người dùng không dùng mạng.',
        footer_title: 'EDGE CSI DASHBOARD',
        footer_right: 'DỮ LIỆU XỬ LÝ TRỰC TIẾP TRÊN ROUTER',
        // Prober panel
        prober_badge: 'ACTIVE PROBING',
        prober_title: 'Ping Giữ Nhịp Vô Tuyến (Device Keep-alive)',
        prober_desc: 'Router tự động phát gói tin thăm dò (ARP / UDP) để kích thích gói phản hồi từ điện thoại, duy trì luồng CSI liên tục ngay cả khi người dùng không chạm vào máy.',
        prober_on: 'Đang phát',
        prober_off: 'Đang tắt',
        target_client_label: 'Thiết bị Wi-Fi mục tiêu:',
        auto_select_wifi: '-- Tự động chọn client Wi-Fi mạnh nhất --',
        custom_ip_placeholder: 'Nhập IP thủ công (vd: 192.168.10.238)',
        cards_section_title: 'Danh Sách Thiết Bị Kết Nối Theo Card Wi-Fi',
        auto_strongest_btn: 'Tự động chọn sóng mạnh nhất',
        manual_ip_btn: 'Nhập IP thủ công',
        refresh_btn: 'Quét lại',
        col_select: 'Chọn',
        col_device: 'Tên thiết bị',
        col_ip: 'Địa chỉ IP',
        col_mac: 'Địa chỉ MAC',
        col_signal: 'RSSI',
        col_distance: 'Khoảng cách',
        col_bitrate: 'Tốc độ TX',
        col_activity: 'Hoạt động',
        badge_capturing: 'ĐANG THU',
        zone_immediate: 'Sát (<0.6m)',
        zone_near: 'Gần (0.6-1.8m)',
        zone_mid: 'Vừa (1.8-4m)',
        zone_far: 'Xa (>4m)',
        no_card_stations: 'Không có thiết bị nào đang kết nối trên card này',
        no_ip_assigned: 'Chưa cấp IP',
        selecting_auto: 'Chưa chọn thiết bị (Nhấp chọn thiết bị bên dưới để thu)',
        unselected_device: 'Chưa chọn thiết bị (Nhấp chọn thiết bị bên dưới để thu)',
        prompt_select_device: 'Vui lòng nhấp chọn một thiết bị Wi-Fi trong danh sách bên dưới trước khi bắt đầu thu!',
        option_default_tag: 'Mặc định',
        selecting_manual: 'Đang chọn thủ công: ',
        selecting_device: 'Đang chọn: ',
        devices_count: 'thiết bị',
        searching_wifi_clients: 'Đang tải thông tin Card Wi-Fi và thiết bị kết nối...',
        no_wifi_clients: 'Không tìm thấy Card Wi-Fi hoặc thiết bị kết nối.',
        interval_label: 'Chu kỳ phát (Interval):',
        apply_btn: 'Áp dụng',
        applying: 'Đang lưu…',
        saved_btn: 'Đã lưu!',
        stat_sent: 'Đã gửi',
        stat_status: 'Trạng thái',
        prober_active: 'Đang ping',
        prober_idle: 'Tạm dừng',
        // CFR Panel
        cfr_badge: 'VNPT TECHNOLOGY · SENSING PIPELINE',
        cfr_title: 'Điều Khiển Thu Thập CSI (CFR Capture Control)',
        cfr_desc: 'Tự động cấu hình thanh ghi debugfs nhân Linux (enable_cfr, cfr_capture) và điều khiển tiến trình cfr_test_app trên router để thu thập luồng CSI trực tiếp.',
        cfr_status_idle: 'Chưa thu thập',
        cfr_status_running: 'Đang thu thập',
        cfr_status_error: 'Lỗi khởi chạy',
        cfr_btn_start: 'Bắt đầu thu CSI',
        cfr_btn_stop: 'Dừng thu',
        cfr_btn_download: 'Tải file vừa thu (.bin)',
        cfr_bw_label: 'Băng thông CFR:',
        cfr_bw_20: '20 MHz (Chuẩn)',
        cfr_bw_320: '320 MHz (Wi-Fi 7)',
        cfr_bandwidth: 'Băng thông',
        cfr_file: 'Tệp tin vừa thu',
        cfr_no_file: 'Chưa có file',
        download_btn_title: 'Nhấp để tải file',
        bw_supported: 'Khả dụng',
        bw_unsupported: 'Không hỗ trợ',
        bw_available_prefix: 'Khả dụng',
        cfr_auto_probe_label: 'Tự động Ping giữ nhịp (Active Probing) để duy trì luồng CSI liên tục',
        cfr_target_device: 'Thiết bị mục tiêu',
        cfr_iface: 'Giao diện Wi-Fi',
        cfr_chipset: 'Phần cứng / Driver',
        cfr_pid: 'Tiến trình (PID)',
        cfr_uptime: 'Thời gian thu',
        btn_quick_capture: 'Thu CSI',
        pill_capturing: 'ĐANG THU',
        cfr_no_client_alert: 'Không tìm thấy thiết bị Wi-Fi nào đang kết nối. Vui lòng kết nối thiết bị vào Wi-Fi trước.',
        // Gesture V
        gesture_badge: 'GIÁM SÁT CỬ CHỈ THỜI GIAN THỰC',
        gesture_title: 'Demo công nghệ Wi-Fi Sensing (V-Shape Gesture)',
        gesture_subtitle: 'Nét xuống ➔ Dừng tại đáy ➔ Nét lên. Hệ thống tự động ghi nhận khi hoàn thành đúng chu kỳ cử chỉ.',
        gesture_state_idle: 'Chờ tín hiệu',
        gesture_state_not_capturing: 'Chờ thu CSI',
        gesture_guide_not_capturing: 'Vui lòng nhấn [Bắt đầu thu CSI] trên thiết bị mục tiêu để kích hoạt nhận diện cử chỉ',
        gesture_celebrate_title: 'GHI NHẬN CỬ CHỈ CHỮ V THÀNH CÔNG!',
        gesture_celebrate_desc: 'Đã hoàn thành đầy đủ chu kỳ cử chỉ (Xuống ➔ Đáy ➔ Lên) đạt độ chuẩn xác cao.',
        v_canvas_title: 'TRỰC QUAN HÓA QUỸ ĐẠO CỬ CHỈ',
        v_label_start: '① Bắt đầu nét xuống',
        v_label_pause: '② Dừng tại đáy',
        v_label_end: '③ Hoàn tất nét lên',
        v_guide_title: 'QUY TRÌNH THỰC HIỆN CỬ CHỈ',
        v_step_1_title: 'Nét vẽ xuống (Down-stroke)',
        v_step_1_desc: 'Thực hiện nét chuyển động từ trên xuống dưới liên tục ≥ 0.5s. Quỹ đạo bên trái sẽ sáng kích hoạt.',
        v_step_2_title: 'Dừng tại đáy (Apex Pause)',
        v_step_2_desc: 'Tạm dừng chuyển động rõ ràng tại đáy ≥ 0.2s. Điểm chóp đáy phát xung nhịp xác nhận.',
        v_step_3_title: 'Nét vẽ lên (Up-stroke)',
        v_step_3_desc: 'Thực hiện nét chuyển động từ dưới lên trên liên tục ≥ 0.5s. Quỹ đạo bên phải sẽ sáng vút lên.',
        v_step_4_title: 'Hoàn tất chu kỳ',
        v_step_4_desc: 'Hoàn tất cả 3 bước trong ≤ 5.0s ➔ Toàn bộ ký hiệu chữ V xác nhận thành công!',
        v_tele_model: 'LOẠI CỬ CHỈ',
        v_tele_threshold: 'NGƯỠNG KÍCH HOẠT',
        v_tele_score: 'ĐIỂM TIN CẬY (CONFIDENCE)',
        v_tele_label: 'TRẠNG THÁI VẬN ĐỘNG',
        v_tele_stage: 'PHA HIỆN TẠI',
        v_tele_timing: 'THỜI LƯỢNG (XUỐNG / ĐÁY / LÊN)',
        m5r_chart_kicker: 'THEO DÕI LIÊN TỤC',
        m5r_chart_title: 'Đồ Thị Điểm Tin Cậy & Ngưỡng Kích Hoạt',
        legend_m5r_score: 'Điểm tin cậy',
        legend_m5r_thresh: 'Ngưỡng kích hoạt (0.68)',
        v_guide_ready: 'Sẵn sàng thực hiện cử chỉ...',
        // Views
        views: {
            overview: { title: 'Wi-Fi Sensing', kicker: 'ROUTER TELEMETRY / RADAR & DOPPLER MONITOR', chart: 'Biến thiên mức độ chuyển động (Motion Score)' }
        }
    },
    en: {
        brand_sub: 'AI GATEWAY · EDGE CSI',
        nav_workspace: 'WORKSPACE',
        tab_overview: 'Wi-Fi Sensing',
        tab_gesture_v: 'Demo Wi-Fi Sensing',
        btn_v_reset: 'Redraw / Reset',
        sidebar_footer: 'Edge processing<br>Local network only',
        topbar_eyebrow: 'ROUTER TELEMETRY / CSI MONITOR',
        btn_calibrate: 'Recalibrate',
        status_live: 'ENABLED · LIVE',
        status_waiting: 'WAITING FOR DATA',
        status_offline: 'DISCONNECTED',
        status_connecting: 'CONNECTING',
        status_connected: 'Backend connected · waiting for CSI',
        status_disrupted: 'Stream disrupted · reconnecting',
        status_calibrating: 'Waiting for new baseline calibration',
        status_packet_wait: 'Waiting for packets (Client asleep or slow beacons)',
        metric_sc: 'SUBCARRIERS',
        metric_chains: 'ANTENNA CHAINS',
        metric_stability: 'STABILITY & QUALITY',
        lbl_signal: 'Signal',
        lbl_smoothness: 'Smoothness',
        lbl_space: 'Space',
        tech_details_show: '[+] Tech details',
        tech_details_hide: '[-] Collapse',
        metric_motion: 'DOPPLER ENERGY',
        metric_distance: 'DISTANCE',
        env_los: 'Direct LoS',
        env_standard: 'Standard',
        env_nlos: 'Dense NLoS',
        path_loss_n: 'Exponent n:',
        btn_calibrate: 'Calibrate',
        metric_presence: 'MOTION & ACTIVITY',
        opt_empty_room: 'Static',
        opt_human_moving: 'Moving',
        regime_macro: 'MACRO · DOPPLER 42S',
        regime_calib: 'CALIBRATING',
        chart_tab_motion: 'Doppler Line (dB)',
        chart_tab_heatmap: 'Doppler Heatmap',
        dkpi_energy: 'ENERGY',
        dkpi_vel: 'VELOCITY v(t)',
        dkpi_acc: 'ACCEL a(t)',
        dkpi_rms: '42-TONE RMS',
        metric_wave: 'HAND-WAVE GESTURE',
        wave_idle: 'NONE',
        wave_detected: 'DETECTED',
        wave_waiting: 'WAITING',
        caption_wave_idle: 'No gesture detected',
        caption_wave_detected: 'Waving gesture in progress',
        caption_wave_waiting: 'Requires 80 MHz CSI stream',
        metric_framerate: 'FRAME RATE',
        caption_waiting_csi: 'Waiting for CSI data',
        caption_framerate: 'Latest received rate',
        presence_moving: 'MOTION DETECTED',
        presence_empty: 'STATIC',
        presence_calibrating: 'CALIBRATING',
        caption_moving: 'Detected body movement / walking / gestures',
        caption_empty: 'Static channel · No macro motion detected',
        caption_calibrating: 'Accumulating Doppler baseline for analysis',
        label_chain: 'CHAIN',
        chart_empty_title: 'Waiting for CSI data',
        chart_empty_desc: 'Connect the router relay stream to begin telemetry',
        ctx_eyebrow: 'CAPTURE CONTEXT',
        ctx_title: 'Current Frame',
        ctx_bw: 'Channel bandwidth code',
        note_eyebrow: 'SIGNAL NOTES',
        note_title: 'Accurate Data Reading',
        note_p1: 'Macro activity is analyzed via 2.5–45 Hz STFT Doppler over 42 auto-calibrated flattones (Block 2–3 AGC compensation, Hampel(7,3), 2 Hz Butterworth HP, and soft Energy Gate).',
        note_p2: 'Amplitude values are raw I/Q without dBm conversion. Active Probing maintains continuous 20-50 Hz packet rate even when users are idle.',
        footer_title: 'EDGE CSI DASHBOARD',
        footer_right: 'DATA PROCESSED ON-ROUTER',
        // Prober panel
        prober_badge: 'METHOD 1 · ACTIVE PROBING',
        prober_title: 'Active Wi-Fi Keep-Alive Probing',
        prober_desc: 'Router automatically transmits probe packets (ARP / UDP) to trigger client responses, maintaining a continuous CSI stream even when phones are locked or sleeping.',
        prober_on: 'Probing',
        prober_off: 'Disabled',
        target_client_label: 'Target Wi-Fi Device(s):',
        auto_select_wifi: '-- Auto-select strongest Wi-Fi client --',
        custom_ip_placeholder: 'Custom IP (e.g. 192.168.10.238)',
        cards_section_title: 'Wi-Fi Interfaces & Connected Stations',
        auto_strongest_btn: 'Auto Strongest Signal',
        manual_ip_btn: 'Manual IP',
        refresh_btn: 'Refresh',
        col_select: 'Select',
        col_device: 'Device Name',
        col_ip: 'IP Address',
        col_mac: 'MAC Address',
        col_signal: 'RSSI',
        col_distance: 'Distance',
        col_bitrate: 'TX Rate',
        col_activity: 'Activity',
        badge_capturing: 'CAPTURING',
        zone_immediate: 'Immediate (<0.6m)',
        zone_near: 'Near (0.6-1.8m)',
        zone_mid: 'Mid (1.8-4m)',
        zone_far: 'Far (>4m)',
        no_card_stations: 'No stations connected on this interface',
        no_ip_assigned: 'No IP',
        selecting_auto: 'No device selected (Click a device below to capture)',
        unselected_device: 'No device selected (Click a device below to capture)',
        prompt_select_device: 'Please select a Wi-Fi device from the list below before starting capture!',
        option_default_tag: 'Default',
        selecting_manual: 'Target Manual IP: ',
        selecting_device: 'Target: ',
        devices_count: 'device(s)',
        searching_wifi_clients: 'Loading Wi-Fi cards and connected devices...',
        no_wifi_clients: 'No Wi-Fi cards or stations detected.',
        interval_label: 'Ping Interval:',
        apply_btn: 'Apply Settings',
        applying: 'Saving…',
        saved_btn: 'Saved!',
        stat_sent: 'Packets sent',
        stat_status: 'Status',
        prober_active: 'Probing',
        prober_idle: 'Idle',
        // CFR Panel
        cfr_badge: 'VNPT TECHNOLOGY · SENSING PIPELINE',
        cfr_title: 'CSI CFR Capture Control',
        cfr_desc: 'Automatically configures Linux kernel debugfs registers (enable_cfr, cfr_capture) and orchestrates cfr_test_app on the router for direct live CSI streaming.',
        cfr_status_idle: 'Idle',
        cfr_status_running: 'Capturing',
        cfr_status_error: 'Launch Error',
        cfr_btn_start: 'Start CSI Capture',
        cfr_btn_stop: 'Stop Capture',
        cfr_btn_download: 'Download capture (.bin)',
        cfr_bw_label: 'CFR Bandwidth:',
        cfr_bw_20: '20 MHz (Default)',
        cfr_bw_320: '320 MHz (Wi-Fi 7)',
        cfr_bandwidth: 'Bandwidth',
        cfr_file: 'Captured file',
        cfr_no_file: 'No file yet',
        download_btn_title: 'Click to download file',
        bw_supported: 'Supported',
        bw_unsupported: 'Not supported',
        bw_available_prefix: 'Available',
        cfr_auto_probe_label: 'Auto-enable Active Probing keep-alive to maintain continuous CSI stream',
        cfr_target_device: 'Target Station',
        cfr_iface: 'Wi-Fi Interface',
        cfr_chipset: 'Hardware / Driver',
        cfr_pid: 'Process PID',
        cfr_uptime: 'Capture Uptime',
        btn_quick_capture: 'Capture',
        pill_capturing: 'CAPTURING',
        cfr_no_client_alert: 'No connected Wi-Fi station found. Please connect a phone/laptop to Wi-Fi first.',
        // Gesture V
        gesture_badge: 'REALTIME GESTURE TELEMETRY',
        gesture_title: 'V-Shape Gesture Recognition',
        gesture_subtitle: 'Down-stroke ➔ Apex pause ➔ Up-stroke. Automatically registered upon completing the cycle.',
        gesture_state_idle: 'Waiting for signal',
        gesture_state_not_capturing: 'Awaiting Capture',
        gesture_guide_not_capturing: 'Please click [Start CSI Capture] on target device to activate gesture recognition',
        gesture_celebrate_title: 'GESTURE REGISTERED SUCCESSFULLY!',
        gesture_celebrate_desc: 'Completed V-shape gesture cycle with high confidence.',
        v_canvas_title: 'GESTURE TRAJECTORY VISUALIZATION',
        v_label_start: '① Start Down-Stroke',
        v_label_pause: '② Pause at Apex',
        v_label_end: '③ Finish Up-Stroke',
        v_guide_title: 'GESTURE EXECUTION PROCEDURE',
        v_step_1_title: 'Down-stroke',
        v_step_1_desc: 'Execute downward motion continuously for ≥ 0.5s. Left trajectory illuminates active.',
        v_step_2_title: 'Apex Pause',
        v_step_2_desc: 'Pause motion steadily at the vertex for ≥ 0.2s. Apex beacon pulses to confirm.',
        v_step_3_title: 'Up-stroke',
        v_step_3_desc: 'Execute upward motion continuously for ≥ 0.5s. Right trajectory illuminates upwards.',
        v_step_4_title: 'Cycle Complete',
        v_step_4_desc: 'Complete all steps within ≤ 5.0s ➔ Gesture registered successfully!',
        v_tele_model: 'GESTURE TYPE',
        v_tele_threshold: 'DECISION THRESHOLD',
        v_tele_score: 'CONFIDENCE SCORE',
        v_tele_label: 'MOTION STATE',
        v_tele_stage: 'ACTIVE PHASE',
        v_tele_timing: 'DOWN / PAUSE / UP',
        m5r_chart_kicker: 'CONTINUOUS MONITORING',
        m5r_chart_title: 'Confidence Score & Trigger Threshold',
        legend_m5r_score: 'Confidence Score',
        legend_m5r_thresh: 'Trigger Threshold (0.68)',
        v_guide_ready: 'Ready for gesture execution...',
        // Views
        views: {
            overview: { title: 'Wi-Fi Sensing', kicker: 'ROUTER TELEMETRY / RADAR & DOPPLER MONITOR', chart: 'Motion Score Activity' }
        }
    }
};

let currentLang = localStorage.getItem('edge_csi_lang') === 'en' ? 'en' : 'vi';
function ui(vi, en) {
    return currentLang === 'en' ? en : vi;
}

function translateLabels(root) {
    root.querySelectorAll('[data-en]').forEach(el => {
        el.dataset.vi ??= el.textContent;
        el.textContent = ui(el.dataset.vi, el.dataset.en);
    });
    for (const attr of ['title', 'aria-label', 'placeholder', 'alt']) {
        root.querySelectorAll('[data-en-' + attr + ']').forEach(el => {
            const original = 'data-vi-' + attr;
            if (!el.hasAttribute(original)) el.setAttribute(original, el.getAttribute(attr));
            el.setAttribute(attr, ui(el.getAttribute(original), el.getAttribute('data-en-' + attr)));
        });
    }
}
function t(key) {
    return i18n[currentLang]?.[key] || i18n.vi[key] || key;
}

function applyLanguage(lang) {
    if (!i18n[lang]) return;
    currentLang = lang;
    localStorage.setItem('edge_csi_lang', lang);
    document.documentElement.lang = lang;
    translateLabels(document);
    const guide = document.querySelector('.sidebar-qr-link');
    if (guide) guide.href = '/gioithieu?lang=' + lang;
    if (document.querySelector('#sidebarQrBox canvas')) initSidebarQr();
    window.dispatchEvent(new CustomEvent('csi-language', {detail: lang}));

    document.querySelectorAll('.lang-btn').forEach(b => {
        b.classList.toggle('active', b.dataset.lang === lang);
    });

    document.querySelectorAll('[data-i18n]').forEach(el => {
        const key = el.dataset.i18n;
        const translation = t(key);
        if (translation) {
            if (translation.includes('<br>')) {
                el.innerHTML = translation;
            } else {
                el.textContent = translation;
            }
        }
    });

    if (activeView !== 'fall_detection' && activeView !== 'fall_log') setView(activeView);
    if (latestFrame) {
        updateDomMetrics(latestFrame, false, performance.now());
    }
    renderProberUI(currentProberConfig);
    renderCfrUI();
    updateAvailableBandwidths();
    lastRenderedMultiSig = '';
    lastDopplerSig = '';
    if (document.readyState !== 'loading') {
        setRadarAutoFocus(radarAutoFocusEnabled);
        const drawerButton = document.getElementById('cfr-drawer-toggle-btn');
        if (drawerButton?.getAttribute('aria-expanded') === 'true') {
            drawerButton.querySelector('span').textContent = ui('Chi tiết & Danh sách ▴', 'Details & devices ▴');
        }
        updateDopplerKpiUI(getInspectedDopplerBundle().mon);
        renderRadarTopology();
        updateInspectorHeaderUI();
        scheduleRender();
    }
}

const colors = ['#00e5ff', '#ff2a85', '#8b5cf6', '#0072ce', '#38bdf8'];
const canvas = document.getElementById('signal-chart');
const context = canvas.getContext('2d');
const emptyOverlay = document.getElementById('chart-empty');
const energyCanvas = document.getElementById('energy-line-chart');
const energyContext = energyCanvas ? energyCanvas.getContext('2d') : null;
const energyEmptyOverlay = document.getElementById('energy-chart-empty');
const chainSelect = document.getElementById('chain-select');

// Custom device aliases (MAC lowercase -> custom name, e.g. "Phòng ngủ")
const DEVICE_ALIAS_STORAGE_KEY = 'edge_csi_device_aliases';
let deviceAliases = (() => {
    try {
        const raw = localStorage.getItem(DEVICE_ALIAS_STORAGE_KEY);
        const parsed = raw ? JSON.parse(raw) : {};
        return (parsed && typeof parsed === 'object') ? parsed : {};
    } catch (_) {
        return {};
    }
})();
let radarAutoFocusEnabled = true;
let lastAutoFocusSwitchAt = 0;
let activeRenameMac = '';

function getDeviceAlias(mac) {
    if (!mac) return '';
    const v = deviceAliases[String(mac).trim().toLowerCase()];
    return typeof v === 'string' ? v.trim() : '';
}

function setDeviceAlias(mac, alias) {
    if (!mac) return;
    const key = String(mac).trim().toLowerCase();
    const clean = String(alias || '').trim();
    if (clean) {
        deviceAliases[key] = clean;
    } else {
        delete deviceAliases[key];
    }
    try {
        localStorage.setItem(DEVICE_ALIAS_STORAGE_KEY, JSON.stringify(deviceAliases));
    } catch (_) {}
    window.dispatchEvent(new CustomEvent('csi-alias-change', {detail: {mac: key, name: clean}}));
}

function getDeviceDisplayName(mac, fallbackName = '') {
    const alias = getDeviceAlias(mac);
    if (alias) return alias;
    if (fallbackName && fallbackName !== '*') return fallbackName;
    if (mac && currentProberConfig && Array.isArray(currentProberConfig.clients)) {
        const hit = currentProberConfig.clients.find(c => c.mac && c.mac.toLowerCase() === String(mac).toLowerCase());
        if (hit && hit.hostname && hit.hostname !== '*') return hit.hostname;
    }
    return mac || ui('Thiết bị', 'Device');
}

function getDeviceShortTag(mac, fallbackTag = 'TX') {
    const alias = getDeviceAlias(mac);
    return alias || fallbackTag;
}
const calibrateButton = document.getElementById('calibrate-button');

const domElements = {
    stabilityScoreVal: document.getElementById('stability-score-val'),
    stabilityStatusChip: document.getElementById('stability-status-chip'),
    stabilityRatingLabel: document.getElementById('stability-rating-label'),
    stabilityNeedle: document.getElementById('stability-needle'),
    gaugeCenterCap: document.getElementById('gauge-center-cap'),
    pillSignal: document.getElementById('pill-signal'),
    pillSignalVal: document.getElementById('pill-signal-val'),
    pillJitter: document.getElementById('pill-jitter'),
    pillJitterVal: document.getElementById('pill-jitter-val'),
    pillEnv: document.getElementById('pill-env'),
    pillEnvVal: document.getElementById('pill-env-val'),
    stabilityTechToggleBtn: document.getElementById('stability-tech-toggle-btn'),
    techToggleText: document.getElementById('tech-toggle-text'),
    stabilityTechDetails: document.getElementById('stability-tech-details'),
    techAgcVal: document.getElementById('tech-agc-val'),
    techFadeVal: document.getElementById('tech-fade-val'),
    techKVal: document.getElementById('tech-k-val'),
    techLosVal: document.getElementById('tech-los-val'),
    techCorrVal: document.getElementById('tech-corr-val'),
    techVarVal: document.getElementById('tech-var-val'),
    stabilityAgcPill: document.getElementById('stability-agc-pill'),
    stabilityAgcText: document.getElementById('stability-agc-text'),
    stabilityFadePill: document.getElementById('stability-fade-pill'),
    stabilityFadeText: document.getElementById('stability-fade-text'),
    stabilityKPill: document.getElementById('stability-k-pill'),
    stabilityKText: document.getElementById('stability-k-text'),
    stabilityCaption: document.getElementById('stability-caption'),
    stabilityLiveDot: document.getElementById('stability-live-dot'),
    motionValue: document.getElementById('motion-value'),
    motionUnit: document.getElementById('motion-unit'),
    motionCaption: document.getElementById('motion-caption'),
    presenceRegimeChip: document.getElementById('presence-regime-chip'),
    optPresenceEmpty: document.getElementById('opt-presence-empty'),
    optPresenceMoving: document.getElementById('opt-presence-moving'),
    presenceValue: document.getElementById('presence-value'),
    presenceDetailChip: document.getElementById('presence-detail-chip'),
    presenceCaption: document.getElementById('presence-caption'),
    chartModeMotion: document.getElementById('chart-mode-motion'),
    chartModeHeatmap: document.getElementById('chart-mode-heatmap'),
    dopplerKpiBar: document.getElementById('doppler-kpi-bar'),
    dkpiF90: document.getElementById('dkpi-f90'),
    dkpiF90Pk: document.getElementById('dkpi-f90-pk'),
    dkpiEnergy: document.getElementById('dkpi-energy'),
    dkpiEnergyPk: document.getElementById('dkpi-energy-pk'),
    dkpiVel: document.getElementById('dkpi-vel'),
    dkpiVelPk: document.getElementById('dkpi-vel-pk'),
    dkpiAcc: document.getElementById('dkpi-acc'),
    dkpiAccPk: document.getElementById('dkpi-acc-pk'),
    dkpiRms: document.getElementById('dkpi-rms'),
    dkpiRmsPk: document.getElementById('dkpi-rms-pk'),
    distanceVal: document.getElementById('distance-val'),
    distanceZoneChip: document.getElementById('distance-zone-chip'),
    distanceCaption: document.getElementById('distance-caption'),
    fsplBandBadge: document.getElementById('fspl-band-badge'),
    distLiveDot: document.getElementById('dist-live-dot'),
    distDiagInfo: document.getElementById('dist-diag-info'),
    distCalBtn: document.getElementById('dist-cal-btn'),
    distEnvTabs: document.getElementById('dist-env-tabs'),
    envTabLoS: document.getElementById('env-tab-los'),
    envTabStandard: document.getElementById('env-tab-standard'),
    envTabNLoS: document.getElementById('env-tab-nlos'),
    distErrorTag: document.getElementById('dist-error-tag'),
    distErrorVal: document.getElementById('dist-error-val'),
    distNInput: document.getElementById('dist-n-input'),
    distNDec: document.getElementById('dist-n-dec'),
    distNInc: document.getElementById('dist-n-inc'),
    gestureVPanel: document.getElementById('gesture-v-panel'),
    vShape: document.getElementById('vShape'),
    vDown: document.getElementById('vDown'),
    vUp: document.getElementById('vUp'),
    vPoint: document.getElementById('vPoint'),
    v6StateLabel: document.getElementById('v6StateLabel'),
    v6GuideDetail: document.getElementById('v6GuideDetail'),
    v6GuideBox: document.getElementById('v6GuideBox'),
    v6SyncedTarget: document.getElementById('v6-synced-target'),
    v6TeleScore: document.getElementById('v6-tele-score'),
    v6TeleLabel: document.getElementById('v6-tele-label'),
    v6TelePass: document.getElementById('v6-tele-pass'),
    v6TeleFail: document.getElementById('v6-tele-fail'),
    v6Notice: document.getElementById('v6Notice'),
    v6TimingDetails: document.getElementById('v6TimingDetails')
};

let currentProberConfig = {
    enabled: false,
    mode: 'single',
    target_ip: '',
    target_ips: [],
    interval_ms: 50,
    packets_sent: 0,
    cards: [],
    clients: []
};

const MAX_MULTI_TARGETS_DEFAULT = 10;
const TX_PALETTE = [
    '#00e5ff', '#f97316', '#22c55e', '#ec4899', '#a78bfa',
    '#eab308', '#38bdf8', '#f43f5e', '#14b8a6', '#c084fc'
];

let activeView = 'overview';
let overviewChartMode = 'heatmap'; // 'heatmap' | 'motion'
let latestFrame = null;
let latestDopplerSnapshot = null;
let motionHistory = [];
let receiveTimes = [];
let frameRate = 0;
let lastFrameAt = 0;
let renderRequested = false;
let lastDomUpdateAt = 0;

let selectedMultiTargets = []; // [{ mac, ip, iface, band, hostname, bandwidth }]
function inferBandFromClientOrIface(band, iface) {
    const b = String(band || '').trim().toLowerCase();
    if (b === '2.4ghz' || b === '2.4 ghz' || b === '2.4g' || b.includes('2.4')) return '2.4GHz';
    if (b === '6ghz' || b === '6 ghz' || b === '6g' || b.startsWith('6')) return '6GHz';
    if (b === '5ghz' || b === '5 ghz' || b === '5g' || b.startsWith('5')) return '5GHz';
    if (iface && iface.includes('.1-')) return '2.4GHz';
    if (iface && (iface.includes('.0-') || iface.includes('.2-'))) return '5GHz';
    return '';
}

function getBandDisplayMeta(bandStr) {
    const b = inferBandFromClientOrIface(bandStr, '');
    if (b === '2.4GHz') return { label: '2.4 GHz', cls: 'band-2g' };
    if (b === '6GHz') return { label: '6 GHz', cls: 'band-6g' };
    if (b === '5GHz') return { label: '5 GHz', cls: 'band-5g' };
    return { label: bandStr || 'Wi-Fi', cls: 'band-generic' };
}

const radarSlotOrder = new Map();
const radarTxMap = new Map();
const radarLinkMap = new Map();
let radarBackdropSig = '';
let radarSvgRouterG = null;
let radarTooltipMac = '';
let focusedMultiMac = '';
let inspectedPreviewMac = '';
let inspectorOpen = false;
let inspectorRelayoutTimerA = null;
let inspectorRelayoutTimerB = null;

function openInspectorPanel() {
    const splitEl = document.getElementById('radar-doppler-split');
    const panelEl = document.getElementById('inspector-panel');
    inspectorOpen = true;
    if (panelEl) {
        panelEl.hidden = false;
        panelEl.setAttribute('aria-hidden', 'false');
    }
    if (splitEl) {
        splitEl.setAttribute('data-panel-open', 'true');
        splitEl.classList.remove('inspector-closed');
    }
    clearTimeout(inspectorRelayoutTimerA);
    clearTimeout(inspectorRelayoutTimerB);
    requestAnimationFrame(() => {
        renderRadarTopology();
        resizeCanvas();
        drawCurrent();
    });
    inspectorRelayoutTimerA = setTimeout(() => {
        renderRadarTopology();
        resizeCanvas();
        drawCurrent();
    }, 120);
    inspectorRelayoutTimerB = setTimeout(() => {
        renderRadarTopology();
        resizeCanvas();
        drawCurrent();
    }, 340);
}

function closeInspectorPanel() {
    const splitEl = document.getElementById('radar-doppler-split');
    const panelEl = document.getElementById('inspector-panel');
    inspectorOpen = false;
    if (panelEl) {
        panelEl.setAttribute('aria-hidden', 'true');
    }
    if (splitEl) {
        splitEl.setAttribute('data-panel-open', 'false');
        splitEl.classList.add('inspector-closed');
    }
    renderRadarTopology();
    clearTimeout(inspectorRelayoutTimerA);
    clearTimeout(inspectorRelayoutTimerB);
    inspectorRelayoutTimerA = setTimeout(() => {
        renderRadarTopology();
    }, 120);
    inspectorRelayoutTimerB = setTimeout(() => {
        renderRadarTopology();
    }, 340);
}

const SVG_NS = 'http://www.w3.org/2000/svg';
function svgEl(tag, attrs = {}) {
    const el = document.createElementNS(SVG_NS, tag);
    for (const [k, v] of Object.entries(attrs)) {
        if (v !== undefined && v !== null) el.setAttribute(k, String(v));
    }
    return el;
}

const RADAR_STATE_META = {
    still: { get label() { return ui('Không chuyển động', 'No motion'); }, color: '#22D3EE', halo: 'url(#halo-still)' },
    motion: { get label() { return ui('Có chuyển động', 'Motion'); }, color: '#F59E0B', halo: 'url(#halo-motion)' },
    fall: { get label() { return ui('Phát hiện ngã', 'Fall detected'); }, color: '#EF4444', halo: 'url(#halo-fall)' },
    offline: { get label() { return ui('Xung quanh', 'Nearby'); }, color: '#64748B', halo: 'url(#halo-offline)' }
};

function computeRadarLayoutMetrics() {
    const stage = document.getElementById('radar-stage');
    const rect = stage && typeof stage.getBoundingClientRect === 'function'
        ? stage.getBoundingClientRect()
        : { width: 960, height: 640 };
    const W = Math.max(320, Math.round(rect.width || 960));
    const H = Math.max(300, Math.round(rect.height || 640));
    const cx = Math.round(W / 2);
    const cy = Math.round(H / 2) + 4;
    const fullR = Math.ceil(Math.hypot(W / 2, H / 2));

    const padX = W < 680 ? 86 : 112;
    const padY = H < 560 ? 82 : 96;
    const availRx = Math.max(105, (W / 2) - padX);
    const availRy = Math.max(96, (H / 2) - padY);
    const txRy = Math.round(availRy * 0.88);
    const txRx = Math.round(Math.max(Math.min(availRx, txRy), Math.min(availRx * 0.82, Math.min(availRx, txRy * 2.05))));
    return { W, H, cx, cy, fullR, txRx, txRy };
}

function renderRadarBackdropAndRouter(m) {
    const svg = document.getElementById('radar-svg');
    const ringsLayer = document.getElementById('radar-rings-layer');
    const sweepLayer = document.getElementById('radar-sweep-layer');
    const sweepRotor = document.getElementById('radar-sweep-rotor');
    const routerLayer = document.getElementById('radar-router-layer');
    if (!svg || !ringsLayer || !sweepRotor || !routerLayer) return;

    const sig = `${m.W}x${m.H}`;
    if (sig !== radarBackdropSig) {
        radarBackdropSig = sig;
        const { W, H, cx, cy, fullR, txRx, txRy } = m;

        svg.setAttribute('viewBox', `0 0 ${W} ${H}`);
        if (sweepLayer) sweepLayer.setAttribute('transform', `translate(${cx}, ${cy})`);

        const sweepGrad = document.getElementById('sweep-radial-fade');
        if (sweepGrad) {
            sweepGrad.setAttribute('cx', '0');
            sweepGrad.setAttribute('cy', '0');
            sweepGrad.setAttribute('r', String(fullR));
        }

        // 1. Expansive full-canvas concentric rings, axes & subtle compass ticks (exact radar_ui_sim)
        const ringChildren = [];
        ringChildren.push(svgEl('line', {
            x1: 0, y1: cy, x2: W, y2: cy,
            stroke: 'rgba(34, 211, 238, 0.085)', 'stroke-width': 1, 'stroke-dasharray': '4 7'
        }));
        ringChildren.push(svgEl('line', {
            x1: cx, y1: 0, x2: cx, y2: H,
            stroke: 'rgba(34, 211, 238, 0.085)', 'stroke-width': 1, 'stroke-dasharray': '4 7'
        }));
        ringChildren.push(svgEl('line', {
            x1: cx - fullR, y1: cy - fullR, x2: cx + fullR, y2: cy + fullR,
            stroke: 'rgba(34, 211, 238, 0.04)', 'stroke-width': 1
        }));
        ringChildren.push(svgEl('line', {
            x1: cx + fullR, y1: cy - fullR, x2: cx - fullR, y2: cy + fullR,
            stroke: 'rgba(34, 211, 238, 0.04)', 'stroke-width': 1
        }));

        const baseStep = Math.max(76, Math.min(128, Math.round(Math.min(W, H) * 0.145)));
        const ringCount = Math.max(5, Math.ceil(fullR / baseStep));
        const tickRingR = Math.round(Math.min(Math.max(txRx, txRy) * 1.18, fullR * 0.88));

        for (let i = 1; i <= ringCount; i++) {
            const r = i * baseStep;
            const fade = Math.max(0.25, Math.min(1, 1 - (r / (fullR * 1.25))));
            const strokeOpacity = (0.16 * fade).toFixed(3);
            ringChildren.push(svgEl('circle', {
                cx, cy, r,
                fill: 'none',
                stroke: `rgba(34, 211, 238, ${strokeOpacity})`,
                'stroke-width': 1,
                'stroke-dasharray': i % 3 === 0 ? '4 6' : 'none'
            }));
        }

        const tickPath = [];
        for (let deg = 0; deg < 360; deg += 5) {
            const rad = (deg * Math.PI) / 180;
            const major = deg % 30 === 0;
            const r1 = tickRingR;
            const r2 = tickRingR + (major ? 8 : 4);
            const x1 = (cx + Math.cos(rad) * r1).toFixed(1);
            const y1 = (cy + Math.sin(rad) * r1).toFixed(1);
            const x2 = (cx + Math.cos(rad) * r2).toFixed(1);
            const y2 = (cy + Math.sin(rad) * r2).toFixed(1);
            tickPath.push(`M${x1},${y1}L${x2},${y2}`);
        }
        ringChildren.push(svgEl('path', {
            d: tickPath.join(' '),
            stroke: 'rgba(34, 211, 238, 0.19)',
            'stroke-width': 1
        }));
        ringsLayer.replaceChildren(...ringChildren);

        // 2. Full-canvas Radar Sweep Wedge centered at (0, 0) inside translated sweepLayer
        const sweepChildren = [];
        [
            { deg: 56, opacity: 0.48 },
            { deg: 30, opacity: 0.56 },
            { deg: 12, opacity: 0.68 }
        ].forEach(slice => {
            const rad = (-slice.deg * Math.PI) / 180;
            const x = (Math.cos(rad) * fullR).toFixed(2);
            const y = (Math.sin(rad) * fullR).toFixed(2);
            sweepChildren.push(svgEl('path', {
                d: `M 0 0 L ${x} ${y} A ${fullR} ${fullR} 0 0 1 ${fullR} 0 Z`,
                fill: 'url(#sweep-radial-fade)',
                opacity: slice.opacity
            }));
        });
        sweepChildren.push(svgEl('line', {
            x1: 0, y1: 0, x2: fullR, y2: 0,
            stroke: 'url(#sweep-edge-grad)',
            'stroke-width': 1.6,
            filter: 'url(#glow-soft)'
        }));
        sweepRotor.replaceChildren(...sweepChildren);
    }

    // 3. Ensure Central Router RX SVG hub (exact radar_ui_sim)
    if (!radarSvgRouterG) {
        const g = svgEl('g', { class: 'router-node', id: 'router-rx-node' });
        g.appendChild(svgEl('circle', { cx: 0, cy: 0, r: 58, fill: 'url(#router-ambient-grad)' }));
        g.appendChild(svgEl('circle', { cx: 0, cy: 0, r: 41, class: 'router-outer-ring' }));
        g.appendChild(svgEl('circle', { cx: 0, cy: 0, r: 32, class: 'router-core' }));

        const iconG = svgEl('g', { class: 'router-icon', transform: 'translate(-15, -15) scale(1.25)' });
        iconG.appendChild(svgEl('rect', { x: 2, y: 14, width: 20, height: 7, rx: 2 }));
        iconG.appendChild(svgEl('path', { d: 'M6 17.5h.01M10 17.5h.01' }));
        iconG.appendChild(svgEl('path', { d: 'M15 14v-4M19 14v-6' }));
        iconG.appendChild(svgEl('path', { d: 'M12.2 7.2a4.5 4.5 0 0 1 5.6 0' }));
        iconG.appendChild(svgEl('path', { d: 'M9.8 4.8a8 8 0 0 1 10.4 0' }));
        g.appendChild(iconG);

        g.appendChild(svgEl('rect', { x: -76, y: 40, width: 152, height: 38, rx: 7, class: 'router-badge-bg' }));
        const titleT = svgEl('text', { x: 0, y: 56, class: 'router-title-text' });
        titleT.textContent = 'VNPT Wi-Fi 8 Router';
        const subT = svgEl('text', { x: 0, y: 71, class: 'router-sub-text', id: 'radar-router-sub-svg' });
        subT.textContent = 'RX · Thu CSI';
        g.appendChild(titleT);
        g.appendChild(subT);

        routerLayer.replaceChildren(g);
        radarSvgRouterG = { group: g, titleText: titleT, subText: subT };
    }
    radarSvgRouterG.group.setAttribute('transform', `translate(${m.cx}, ${m.cy})`);
}
let multiSummaryData = null;
let multiDopplerMap = {};
let multiMotionHistory = {};
let multiLastRenderKey = '';
let userModeSwitchAt = 0;
let lastDopplerSig = '';
let lastRenderedMultiSig = '';
let dopplerPollTimer = null;
let dopplerFetchInFlight = false;
let lastRenderedDopplerEndT = -1;
let lastRenderedDopplerReady = false;
let chartTabsInitialized = false;

function scheduleRender() {
    if (!renderRequested) {
        renderRequested = true;
        requestAnimationFrame(() => {
            renderRequested = false;
            if (document.hidden || activeView === 'gesture_v') return; // Không tốn CPU render canvas khi tab ẩn hoặc đang xem tab V
            drawCurrent();
        });
    }
}

function getDistanceZoneMeta(distOrZone) {
    let zone = distOrZone;
    if (typeof distOrZone === 'number') {
        if (distOrZone < 0.6) zone = 'immediate';
        else if (distOrZone < 1.8) zone = 'near';
        else if (distOrZone < 4.0) zone = 'mid';
        else zone = 'far';
    }
    switch (zone) {
        case 'immediate':
            return {
                label: t('zone_immediate'),
                cls: 'zone-immediate'
            };
        case 'near':
            return {
                label: t('zone_near'),
                cls: 'zone-near'
            };
        case 'mid':
            return {
                label: t('zone_mid'),
                cls: 'zone-mid'
            };
        case 'far':
        default:
            return {
                label: t('zone_far'),
                cls: 'zone-far'
            };
    }
}

function updateStabilityUI(frame, isNewFrame) {
    if (!domElements.stabilityScoreVal || !frame) return;

    if (domElements.stabilityLiveDot && isNewFrame) {
        if (!domElements.stabilityLiveDot.classList.contains('pulse')) {
            domElements.stabilityLiveDot.classList.add('pulse');
            setTimeout(() => {
                if (domElements.stabilityLiveDot) domElements.stabilityLiveDot.classList.remove('pulse');
            }, 300);
        }
    }

    const score = Number(frame.link_stability_score);
    const hasScore = !isNaN(score) && score > 0;
    const statusText = frame.link_status_text || 'calibrating';
    const isAgcEvent = Boolean(frame.is_agc_event);
    const deepFadeWarn = Boolean(frame.deep_fade_warning);
    const fadeRatio = Number(frame.deep_fade_ratio) || 1.0;
    const spectralCorr = Number(frame.spectral_correlation) || 1.0;
    const kRician = Number(frame.csi_rician_k) || 0.0;
    const losRatio = Number(frame.csi_los_ratio) || 0.0;
    const varTime = Number(frame.temporal_csi_variance) || 0.0;

    if (hasScore) {
        domElements.stabilityScoreVal.textContent = Math.round(score);

        // Update Analog Gauge Needle Rotation (-90deg at 0 to +90deg at 100) + Arc fill
        const clampedScore = Math.min(100, Math.max(0, score));
        if (domElements.stabilityNeedle) {
            const angle = -90 + (clampedScore / 100) * 180;
            domElements.stabilityNeedle.setAttribute('transform', `rotate(${angle.toFixed(1)} 90 84)`);
        }
        const arcEl = document.getElementById('dp-gauge-arc');
        if (arcEl) {
            arcEl.setAttribute('stroke-dashoffset', String(Math.round(220 * (1 - clampedScore / 100))));
        }

        // 1. Rating Label & Top Chip
        let ratingText = '';
        let ratingClass = 'stability-rating-badge rating-none';
        let chipText = ui('KHỞI TẠO', 'INITIALIZING');
        let chipCls = 'motion-chip';
        let captionText = '';

        if (score >= 85) {
            ratingText = currentLang === 'vi' ? 'Xuất sắc · Rất mượt' : 'Excellent · Smooth';
            ratingClass = 'stability-rating-badge rating-excellent';
            chipText = currentLang === 'vi' ? 'XUẤT SẮC' : 'EXCELLENT';
            chipCls = 'motion-chip chip-los';
            captionText = currentLang === 'vi'
                ? 'Phù hợp: Video 4K/8K, họp HD, game'
                : 'Best for: 4K/8K video, HD calls, gaming';
        } else if (score >= 70) {
            ratingText = currentLang === 'vi' ? 'Tốt · Ổn định' : 'Good · Stable';
            ratingClass = 'stability-rating-badge rating-good';
            chipText = currentLang === 'vi' ? 'ỔN ĐỊNH' : 'STABLE';
            chipCls = 'motion-chip chip-multipath';
            captionText = currentLang === 'vi'
                ? 'Phù hợp: Phim Full HD, họp trực tuyến'
                : 'Good for: Full HD video, meetings, web';
        } else if (score >= 50) {
            ratingText = currentLang === 'vi' ? 'Khá · Bình thường' : 'Fair · Normal';
            ratingClass = 'stability-rating-badge rating-fair';
            chipText = currentLang === 'vi' ? 'BÌNH THƯỜNG' : 'NORMAL';
            chipCls = 'motion-chip chip-dynamic';
            captionText = currentLang === 'vi'
                ? 'Phù hợp: Lướt web, mạng xã hội, nhạc'
                : 'Fair for: Social media, music, browsing';
        } else {
            ratingText = currentLang === 'vi' ? 'Yếu · Chập chờn' : 'Poor · Unstable';
            ratingClass = 'stability-rating-badge rating-poor';
            chipText = currentLang === 'vi' ? 'SÓNG YẾU' : 'WEAK';
            chipCls = 'motion-chip chip-weak';
            captionText = currentLang === 'vi'
                ? 'Sóng yếu · Đưa thiết bị gần router hơn'
                : 'Weak signal · Move closer to router';
        }

        if (domElements.stabilityRatingLabel) {
            domElements.stabilityRatingLabel.textContent = ratingText;
            domElements.stabilityRatingLabel.className = ratingClass;
        }

        if (domElements.stabilityStatusChip) {
            domElements.stabilityStatusChip.textContent = chipText;
            domElements.stabilityStatusChip.className = chipCls;
        }

        // 2. Friendly Pill 1: Signal strength
        const rssi = frame.rssi_comb_db !== undefined ? Number(frame.rssi_comb_db) : -60;
        if (domElements.pillSignalVal) {
            if (rssi >= -50) {
                domElements.pillSignalVal.textContent = currentLang === 'vi' ? `Mạnh (${rssi})` : `Strong (${rssi})`;
                if (domElements.pillSignal) {
                    domElements.pillSignal.className = 'friendly-pill pill-status-excellent';
                    domElements.pillSignal.title = currentLang === 'vi' ? `Rất mạnh (${rssi} dBm)` : `Very strong (${rssi} dBm)`;
                }
            } else if (rssi >= -65) {
                domElements.pillSignalVal.textContent = currentLang === 'vi' ? `Tốt (${rssi})` : `Good (${rssi})`;
                if (domElements.pillSignal) {
                    domElements.pillSignal.className = 'friendly-pill pill-status-good';
                    domElements.pillSignal.title = currentLang === 'vi' ? `Tốt (${rssi} dBm)` : `Good (${rssi} dBm)`;
                }
            } else if (rssi >= -75) {
                domElements.pillSignalVal.textContent = currentLang === 'vi' ? `Khá (${rssi})` : `Fair (${rssi})`;
                if (domElements.pillSignal) {
                    domElements.pillSignal.className = 'friendly-pill pill-status-warn';
                    domElements.pillSignal.title = currentLang === 'vi' ? `Khá (${rssi} dBm)` : `Fair (${rssi} dBm)`;
                }
            } else {
                domElements.pillSignalVal.textContent = currentLang === 'vi' ? `Yếu (${rssi})` : `Weak (${rssi})`;
                if (domElements.pillSignal) {
                    domElements.pillSignal.className = 'friendly-pill pill-status-bad';
                    domElements.pillSignal.title = currentLang === 'vi' ? `Yếu (${rssi} dBm)` : `Weak (${rssi} dBm)`;
                }
            }
        }

        // 3. Friendly Pill 2: Smoothness / stability
        if (domElements.pillJitterVal) {
            if (varTime <= 0.025) {
                domElements.pillJitterVal.textContent = currentLang === 'vi' ? 'Rất mượt' : 'High';
                if (domElements.pillJitter) {
                    domElements.pillJitter.className = 'friendly-pill pill-status-excellent';
                    domElements.pillJitter.title = currentLang === 'vi' ? 'Rất cao (Không trễ)' : 'High (Zero Lag)';
                }
            } else if (varTime <= 0.070) {
                domElements.pillJitterVal.textContent = currentLang === 'vi' ? 'Ổn định' : 'Good';
                if (domElements.pillJitter) {
                    domElements.pillJitter.className = 'friendly-pill pill-status-good';
                    domElements.pillJitter.title = currentLang === 'vi' ? 'Tốt (Dao động nhẹ)' : 'Good (Slight Jitter)';
                }
            } else {
                domElements.pillJitterVal.textContent = currentLang === 'vi' ? 'Dao động' : 'Dynamic';
                if (domElements.pillJitter) {
                    domElements.pillJitter.className = 'friendly-pill pill-status-warn';
                    domElements.pillJitter.title = currentLang === 'vi' ? 'Có dao động / Cử động' : 'Dynamic / Movement';
                }
            }
        }

        // 4. Friendly Pill 3: Space / Environment
        if (domElements.pillEnvVal) {
            if (statusText === 'clean_los' || losRatio >= 0.70) {
                domElements.pillEnvVal.textContent = currentLang === 'vi' ? 'Trực diện' : 'Direct LoS';
                if (domElements.pillEnv) {
                    domElements.pillEnv.className = 'friendly-pill pill-status-excellent';
                    domElements.pillEnv.title = currentLang === 'vi' ? 'Trực diện (LoS)' : 'Direct LoS';
                }
            } else if (statusText === 'multipath_stable' || losRatio >= 0.35) {
                domElements.pillEnvVal.textContent = currentLang === 'vi' ? 'Trong phòng' : 'Indoor';
                if (domElements.pillEnv) {
                    domElements.pillEnv.className = 'friendly-pill pill-status-good';
                    domElements.pillEnv.title = currentLang === 'vi' ? 'Trong phòng (Đa đường ổn định)' : 'Indoor Room';
                }
            } else if (statusText === 'deep_fade') {
                domElements.pillEnvVal.textContent = currentLang === 'vi' ? 'Lõm sóng' : 'Deep Fade';
                if (domElements.pillEnv) {
                    domElements.pillEnv.className = 'friendly-pill pill-status-bad';
                    domElements.pillEnv.title = currentLang === 'vi' ? 'Lõm sóng tần số (Deep Fade)' : 'Deep Fade';
                }
            } else {
                domElements.pillEnvVal.textContent = currentLang === 'vi' ? 'Khuất NLoS' : 'NLoS';
                if (domElements.pillEnv) {
                    domElements.pillEnv.className = 'friendly-pill pill-status-warn';
                    domElements.pillEnv.title = currentLang === 'vi' ? 'Góc khuất (NLoS)' : 'Blocked / NLoS';
                }
            }
        }

        // 5. Update Caption
        if (domElements.stabilityCaption) {
            domElements.stabilityCaption.textContent = captionText;
            domElements.stabilityCaption.title = captionText;
        }

        // 6. Update Technical details (Collapsible)
        if (domElements.techAgcVal) {
            domElements.techAgcVal.textContent = isAgcEvent
                ? (currentLang === 'vi' ? 'Bù trừ nấc' : 'Gain hop')
                : (currentLang === 'vi' ? 'Ổn định' : 'Stable');
        }
        if (domElements.techFadeVal) {
            domElements.techFadeVal.textContent = `${fadeRatio.toFixed(1)}x` + (deepFadeWarn ? ' (!)' : '');
            domElements.techFadeVal.title = `${fadeRatio.toFixed(1)}x` + (deepFadeWarn ? (currentLang === 'vi' ? ' (Cảnh báo Deep Fade)' : ' (Deep Fade Warning)') : '');
        }
        if (domElements.techKVal) {
            domElements.techKVal.textContent = `${kRician.toFixed(1)}`;
        }
        if (domElements.techLosVal) {
            domElements.techLosVal.textContent = `${Math.round(losRatio * 100)}%`;
        }
        if (domElements.techCorrVal) {
            domElements.techCorrVal.textContent = `${spectralCorr.toFixed(3)}`;
        }
        if (domElements.techVarVal) {
            domElements.techVarVal.textContent = `${varTime.toFixed(4)}`;
        }
    } else {
        domElements.stabilityScoreVal.textContent = '—';
        if (domElements.stabilityNeedle) {
            domElements.stabilityNeedle.setAttribute('transform', 'rotate(-90 90 84)');
        }
        const arcEl = document.getElementById('dp-gauge-arc');
        if (arcEl) {
            arcEl.setAttribute('stroke-dashoffset', '220');
        }
        if (domElements.stabilityRatingLabel) {
            domElements.stabilityRatingLabel.textContent = currentLang === 'vi' ? 'Chờ dữ liệu' : 'Waiting for data';
            domElements.stabilityRatingLabel.className = 'stability-rating-badge rating-none';
        }
        if (domElements.stabilityStatusChip) {
            domElements.stabilityStatusChip.textContent = currentLang === 'vi' ? 'CHỜ DỮ LIỆU' : 'AWAITING';
            domElements.stabilityStatusChip.className = 'motion-chip';
        }
        if (domElements.pillSignalVal) domElements.pillSignalVal.textContent = '—';
        if (domElements.pillJitterVal) domElements.pillJitterVal.textContent = '—';
        if (domElements.pillEnvVal) domElements.pillEnvVal.textContent = '—';
        if (domElements.pillSignal) domElements.pillSignal.className = 'friendly-pill';
        if (domElements.pillJitter) domElements.pillJitter.className = 'friendly-pill';
        if (domElements.pillEnv) domElements.pillEnv.className = 'friendly-pill';
        if (domElements.stabilityCaption) {
            domElements.stabilityCaption.textContent = currentLang === 'vi' 
                ? 'Đang phân tích chất lượng kết nối...' 
                : 'Analyzing link quality...';
        }
    }
}

function updatePresenceUI(frame) {
    const status = frame.presence_status || 'calibrating';
    const macroActivity = frame.macro_activity || 'none';
    const motionScore = Number(frame.motion_score) || 0;

    if (domElements.optPresenceEmpty) {
        domElements.optPresenceEmpty.className = 'presence-opt-pill' + (status === 'empty_room' ? ' active-empty' : '');
    }
    if (domElements.optPresenceMoving) {
        domElements.optPresenceMoving.className = 'presence-opt-pill' + (status === 'human_moving' ? ' active-moving' : '');
    }

    if (domElements.presenceRegimeChip) {
        if (status === 'calibrating') {
            domElements.presenceRegimeChip.className = 'motion-chip';
            domElements.presenceRegimeChip.textContent = t('regime_calib');
        } else {
            domElements.presenceRegimeChip.className = 'motion-chip regime-macro';
            domElements.presenceRegimeChip.textContent = t('regime_macro');
        }
    }

    if (domElements.presenceValue && domElements.presenceCaption) {
        const presCard = document.getElementById('inspector-presence-card');
        if (status === 'human_moving') {
            const isWave = macroActivity === 'waving' || Boolean(frame.wave_detected);
            const dopHz = Number(frame.doppler_hz) || 0;
            const dopVel = Number(frame.doppler_velocity_mps) || 0;
            const dopScore = Number(frame.doppler_score) || 0;
            domElements.presenceValue.textContent = isWave
                ? (currentLang === 'vi' ? 'Vẫy tay!' : 'Waving!')
                : (currentLang === 'vi' ? 'Có di chuyển' : 'Moving');
            if (domElements.presenceDetailChip) {
                domElements.presenceDetailChip.className = 'motion-chip motion-active';
                domElements.presenceDetailChip.textContent = isWave
                    ? 'WAVE'
                    : (dopVel > 0.05 ? `${dopVel.toFixed(2)} m/s` : `DFS ${dopScore.toFixed(2)}`);
            }
            if (isWave) {
                domElements.presenceCaption.textContent = currentLang === 'vi'
                    ? `Vẫy tay (Doppler ${dopHz >= 0 ? '+' : ''}${dopHz.toFixed(0)} Hz)`
                    : `Hand-wave (Doppler ${dopHz >= 0 ? '+' : ''}${dopHz.toFixed(0)} Hz)`;
            } else if (Math.abs(dopHz) >= 4) {
                domElements.presenceCaption.textContent = currentLang === 'vi'
                    ? `Doppler ${dopHz >= 0 ? '+' : ''}${dopHz.toFixed(0)} Hz · ${dopVel.toFixed(2)} m/s`
                    : `Doppler ${dopHz >= 0 ? '+' : ''}${dopHz.toFixed(0)} Hz · ${dopVel.toFixed(2)} m/s`;
            } else {
                domElements.presenceCaption.textContent = currentLang === 'vi'
                    ? `Xáo động CSI · Motion ${motionScore.toFixed(2)}`
                    : `Disturbed CSI · Motion ${motionScore.toFixed(2)}`;
            }
            if (presCard) presCard.classList.add('is-alert');
        } else if (status === 'empty_room') {
            const dopEnergy = Number(frame.doppler_energy_db) || 0;
            domElements.presenceValue.textContent = t('presence_empty');
            if (domElements.presenceDetailChip) {
                domElements.presenceDetailChip.className = 'motion-chip motion-quiet';
                domElements.presenceDetailChip.textContent = Boolean(frame.doppler_ready)
                    ? `${dopEnergy.toFixed(1)} dB`
                    : 'QUIET';
            }
            domElements.presenceCaption.textContent = t('caption_empty');
            if (presCard) presCard.classList.remove('is-alert');
        } else {
            domElements.presenceValue.textContent = t('presence_calibrating');
            if (domElements.presenceDetailChip) {
                domElements.presenceDetailChip.className = 'motion-chip';
                domElements.presenceDetailChip.textContent = 'WAIT';
            }
            domElements.presenceCaption.textContent = t('caption_calibrating');
            if (presCard) presCard.classList.remove('is-alert');
        }
    }
}

function updateDomMetrics(frame, isNewFrame, now) {
    updateStabilityUI(frame, isNewFrame);
    updatePresenceUI(frame);

    const isDopplerReady = Boolean(frame.doppler_ready);
    const energyDb = Number(frame.doppler_energy_db) || 0;
    const dopHz = Number(frame.doppler_hz) || 0;
    const dopVel = Number(frame.doppler_velocity_mps) || 0;

    if (domElements.motionValue) {
        domElements.motionValue.textContent = isDopplerReady
            ? energyDb.toFixed(1)
            : (Number(frame.motion_score) || 0).toFixed(4);
    }
    if (domElements.motionUnit) {
        domElements.motionUnit.textContent = isDopplerReady ? 'dB' : '';
    }

    const thresHigh = Number(frame.motion_threshold_high) || 0;
    const motionChipEl = document.getElementById('motion-chip');

    if (motionChipEl) {
        if (!frame.motion_calibrated) {
            motionChipEl.className = 'motion-chip';
            motionChipEl.textContent = currentLang === 'vi' ? 'CHỜ NỀN' : 'CALIB';
        } else {
            const score = Number(frame.motion_score) || 0;
            const isMoving = Boolean(frame.presence_detected && frame.presence_status === 'human_moving') || (score >= thresHigh);
            if (isMoving) {
                motionChipEl.className = 'motion-chip motion-active';
                motionChipEl.textContent = currentLang === 'vi' ? 'ĐỘNG' : 'MOTION';
            } else {
                motionChipEl.className = 'motion-chip motion-quiet';
                motionChipEl.textContent = currentLang === 'vi' ? 'TĨNH' : 'QUIET';
            }
        }
    }

    if (domElements.motionCaption) {
        if (isDopplerReady) {
            domElements.motionCaption.textContent = currentLang === 'vi'
                ? `f₉₀: ${dopHz.toFixed(1)} Hz · ${dopVel.toFixed(2)} m/s`
                : `f₉₀: ${dopHz.toFixed(1)} Hz · ${dopVel.toFixed(2)} m/s`;
        } else if (!frame.motion_calibrated) {
            domElements.motionCaption.textContent = currentLang === 'vi'
                ? `Hiệu chuẩn 42 sóng · ${frame.motion_calibration_frames || 0}/40`
                : `Calibrating 42 tones · ${frame.motion_calibration_frames || 0}/40`;
        } else {
            domElements.motionCaption.textContent = currentLang === 'vi'
                ? `Tín hiệu dự phòng · Motion ${(Number(frame.motion_score) || 0).toFixed(3)}`
                : `Fallback mode · Motion ${(Number(frame.motion_score) || 0).toFixed(3)}`;
        }
    }

    if (domElements.distanceVal && domElements.distanceCaption) {
        const dist = Number(frame.estimated_distance_m) || 0;
        const zone = frame.distance_zone || 'unknown';
        const trend = frame.distance_trend || 'stationary';
        const rssi = frame.rssi_comb_db !== undefined ? frame.rssi_comb_db : '—';
        const los = Math.round((Number(frame.csi_los_ratio) || 0) * 100);

        if (domElements.fsplBandBadge) {
            const band = frame.distance_band || ((cfrState && cfrState.band_name) ? cfrState.band_name : '5.2 GHz');
            domElements.fsplBandBadge.textContent = band;
            if (band.includes('2.4')) {
                domElements.fsplBandBadge.className = 'fspl-band-badge band-2g';
            } else if (band.includes('6')) {
                domElements.fsplBandBadge.className = 'fspl-band-badge band-6g';
            } else {
                domElements.fsplBandBadge.className = 'fspl-band-badge band-5g';
            }
        }

        if (domElements.distDiagInfo) {
            const a1m = frame.distance_a_1m !== undefined ? Number(frame.distance_a_1m).toFixed(1) : '—';
            const nVal = frame.distance_n !== undefined ? Number(frame.distance_n).toFixed(2) : '1.75';
            const src = frame.distance_cal_source === 'custom' ? (currentLang === 'vi' ? 'Hiệu chuẩn riêng' : 'Calibrated') : (currentLang === 'vi' ? 'Mặc định' : 'Default');
            domElements.distDiagInfo.textContent = `A1m: ${a1m} dBm · n: ${nVal} (${src})`;
        }

        if (domElements.distErrorVal && frame.distance_error_margin_m !== undefined) {
            const err = Number(frame.distance_error_margin_m) || 0.15;
            domElements.distErrorVal.textContent = err.toFixed(2);
        }

        if (frame.distance_env_mode) {
            syncDistanceEnvUI(frame.distance_env_mode, frame.distance_n);
        }

        if (domElements.distLiveDot && isNewFrame) {
            if (!domElements.distLiveDot.classList.contains('pulse')) {
                domElements.distLiveDot.classList.add('pulse');
                setTimeout(() => {
                    if (domElements.distLiveDot) domElements.distLiveDot.classList.remove('pulse');
                }, 300);
            }
        }

        if (dist > 0) {
            domElements.distanceVal.textContent = dist.toFixed(2);

            let zoneText = '—';
            let zoneClass = 'motion-chip';
            if (zone === 'immediate') {
                zoneText = currentLang === 'vi' ? 'Sát router (<0.6m)' : 'Immediate (<0.6m)';
                zoneClass = 'motion-chip motion-chip-active';
            } else if (zone === 'near') {
                zoneText = currentLang === 'vi' ? 'Gần (0.6-1.8m)' : 'Near (0.6-1.8m)';
                zoneClass = 'motion-chip motion-chip-active';
            } else if (zone === 'mid') {
                zoneText = currentLang === 'vi' ? 'Trung bình (1.8-4m)' : 'Mid (1.8-4m)';
                zoneClass = 'motion-chip';
            } else {
                zoneText = currentLang === 'vi' ? 'Xa (>4m)' : 'Far (>4m)';
                zoneClass = 'motion-chip';
            }
            if (domElements.distanceZoneChip) {
                domElements.distanceZoneChip.textContent = zoneText;
                domElements.distanceZoneChip.className = zoneClass;
            }

            let trendIcon = '•';
            let trendText = currentLang === 'vi' ? 'Đứng yên' : 'Stationary';
            if (trend === 'approaching') {
                trendIcon = '↓';
                trendText = currentLang === 'vi' ? 'Đang lại gần' : 'Approaching';
            } else if (trend === 'departing') {
                trendIcon = '↑';
                trendText = currentLang === 'vi' ? 'Đang đi xa' : 'Departing';
            }

            domElements.distanceCaption.textContent = `${trendIcon} ${trendText} · RSSI: ${rssi} dBm · LoS: ${los}%`;
        } else {
            domElements.distanceVal.textContent = '—';
            if (domElements.distanceZoneChip) domElements.distanceZoneChip.textContent = '—';
            domElements.distanceCaption.textContent = currentLang === 'vi' ? 'Chờ tín hiệu RSSI + CSI' : 'Waiting RSSI + CSI';
        }
    }

    if (frame && frame.rssi_comb_db !== undefined) {
        const liveValEl = document.querySelector('.capturing-row .station-rssi-text');
        if (liveValEl) {
            liveValEl.textContent = `${frame.rssi_comb_db} dBm`;
        }
    }

    updateGestureVUI(frame);

    if (isNewFrame) {
        setStatus('live', (currentLang === 'vi' ? 'Nhận frame ' : 'Frame received ') + new Date().toLocaleTimeString());
    }
}

const M5R_STROKE_LEN = 267; // Approximate length in px for each V stroke arm

function updateGestureVUI(frame) {
    return;
}

const v6Reasons = {
    get draw_timeout() { return ui('Bạn vẽ quá thời gian (tối đa 5,0 giây).', 'Gesture timed out (5.0 s maximum).'); },
    get down_short() { return ui('Nét xuống quá ngắn (< 0,15 giây).', 'Downstroke too short (< 0.15 s).'); },
    get down_long() { return ui('Nét xuống quá dài (> 1,50 giây).', 'Downstroke too long (> 1.50 s).'); },
    get pause_short() { return ui('Khoảng khựng ở đáy quá ngắn (< 0,15 giây).', 'Pause too short (< 0.15 s).'); },
    get pause_long() { return ui('Khoảng khựng ở đáy quá dài (> 2,00 giây).', 'Pause too long (> 2.00 s).'); },
    get up_short() { return ui('Nét lên quá ngắn (< 0,15 giây).', 'Upstroke too short (< 0.15 s).'); },
    get up_long() { return ui('Nét lên quá dài (> 2,00 giây).', 'Upstroke too long (> 2.00 s).'); },
    get finish_moved() { return ui('Điện thoại còn chuyển động trong lúc xác nhận.', 'Phone still moving during confirmation.'); }
};

const v6Instructions = {
    get WAIT_READY() { return ui('Đang ổn định tín hiệu...', 'Stabilizing signal…'); },
    get READY() { return ui('Sẵn sàng', 'Ready'); },
    get DOWN() { return ui('Vẽ nét chéo xuống', 'Draw diagonally down'); },
    get DOWN_HOLD() { return ui('Vẽ nét chéo xuống', 'Draw diagonally down'); },
    get BOTTOM() { return ui('Khựng nhẹ ở đáy', 'Pause briefly at the bottom'); },
    get UP_CUE() { return ui('Khựng nhẹ ở đáy', 'Pause briefly at the bottom'); },
    get UP() { return ui('Vẽ nét chéo lên', 'Draw diagonally up'); },
    get UP_HOLD() { return ui('Vẽ nét chéo lên', 'Draw diagonally up'); },
    get FINISH() { return ui('Giữ yên để xác nhận', 'Hold still to confirm'); },
    get PASS() { return ui('Đã nhận diện thành công!', 'Gesture recognized!'); },
    get FAIL() { return ui('Không nhận diện', 'Gesture not recognized'); }
};

function renderV(s) {
    return;
}

function setStatus(status, description) {
    const pill = document.getElementById('connection-pill');
    const dot = document.getElementById('status-dot');
    const label = document.getElementById('status');
    const lastUpdate = document.getElementById('last-update');

    if (pill) {
        pill.className = `connection-live-pill ${status === 'live' ? '' : status === 'waiting' ? 'pill-waiting' : 'pill-offline'}`;
    }
    if (dot) {
        dot.className = `live-status-dot ${status}`;
    }
    if (label) {
        label.textContent = status === 'live' 
            ? (currentLang === 'vi' ? 'ĐÃ BẬT · LIVE' : 'ENABLED · LIVE') 
            : status === 'waiting' ? t('status_waiting') : t('status_offline');
    }
    if (lastUpdate) {
        lastUpdate.textContent = description;
        lastUpdate.title = description;
    }
}

// ============================================================================
// Model V6 Native Engine Controller (Cổng 5243 - Trực Tiếp Động Cơ M5R Chuẩn 100%)
// ============================================================================
const v6State = {
    running: false,
    mac: '',
    ip: '',
    pollTimer: null,
    devices: [],
    masterActive: false,
    isPolling: false
};

function showV6Notice(message, isError = false) {
    if (!domElements.v6Notice) return;
    if (!message) {
        domElements.v6Notice.hidden = true;
        domElements.v6Notice.textContent = '';
        return;
    }
    domElements.v6Notice.hidden = false;
    domElements.v6Notice.textContent = message;
    domElements.v6Notice.style.color = isError ? '#ef4444' : '#00e5ff';
}

function updateV6UIControls(running) {
    v6State.running = Boolean(running);
    if (domElements.v6StartBtn) domElements.v6StartBtn.disabled = v6State.running;
    if (domElements.v6StopBtn) domElements.v6StopBtn.disabled = !v6State.running;
    if (domElements.v6DeviceSelect) domElements.v6DeviceSelect.disabled = v6State.running;
    if (domElements.v6IpInput) domElements.v6IpInput.disabled = v6State.running;
    if (domElements.v6RefreshBtn) domElements.v6RefreshBtn.disabled = v6State.running;
}

function syncTargetDeviceToV6(mac, ip, hostname = '') {
    if (!mac) return;
    v6State.mac = mac;
    if (ip) v6State.ip = ip;

    // Tự động tìm hostname từ danh sách client nếu chưa có
    if (!hostname && currentProberConfig && Array.isArray(currentProberConfig.clients)) {
        const found = currentProberConfig.clients.find(c => c.mac && c.mac.toLowerCase() === mac.toLowerCase());
        if (found) {
            hostname = found.hostname || '';
            if (!ip && found.ip) ip = found.ip;
        }
    }
    if (!hostname) {
        try {
            hostname = localStorage.getItem('edge_csi_selected_hostname') || '';
        } catch (_) {}
    }
    v6State.hostname = hostname;

    // Lưu vào localStorage để nhớ thiết bị kể cả khi refresh
    try {
        localStorage.setItem('edge_csi_selected_mac', mac);
        if (ip) localStorage.setItem('edge_csi_selected_ip', ip);
        if (hostname) localStorage.setItem('edge_csi_selected_hostname', hostname);
    } catch (_) {}

    // Iframe 8082 chỉ được nạp khi mở tab Cử chỉ chữ V (xem enterGestureView),
    // tránh 8082 tự thu CSI trong lúc người dùng đang xem tab Tổng quan.
    updateGestureToolbar();
    if (activeView === 'gesture_v') enterGestureView();
}

// ===== Tab Cử chỉ chữ V: nhúng cổng 8082, thiết bị lấy từ tab Tổng quan =====
// Driver ath12k chỉ cho một bộ đọc CFR. Khi vào tab chữ V, phiên thu của tab
// Tổng quan được dừng để 8082 thu; khi rời tab, 8082 dừng rồi phiên cũ được thu lại.
const gestureFrame = {
    key: '',             // mac|ip đang nạp trong iframe
    running: false,      // trạng thái phiên 8082 do iframe báo về (WAKE_STATE)
    paused: true,        // ban đầu ở trạng thái chờ/tạm dừng, người dùng bấm mới bắt đầu
    resumeOverview: null, // phiên thu Tổng quan cần khôi phục khi rời tab
    stopWaiters: []
};

function gestureHost() {
    return window.location.hostname || '192.168.5.1';
}

function gestureTarget() {
    let mac = String(cfrState.targetMac || cfrState.target_mac || v6State.mac || '').toLowerCase();
    let ip = String(cfrState.targetIp || cfrState.target_ip || v6State.ip || '');
    if (mac && !/^\d{1,3}(\.\d{1,3}){3}$/.test(ip) && currentProberConfig && Array.isArray(currentProberConfig.clients)) {
        const found = currentProberConfig.clients.find(c => c.mac && c.mac.toLowerCase() === mac);
        if (found && found.ip) ip = found.ip;
    }
    // Tự động tìm thiết bị 5 GHz khả dụng nếu người dùng chưa bấm chọn ở Tổng quan
    if ((!mac || !ip) && currentProberConfig && Array.isArray(currentProberConfig.clients)) {
        const autoClient = currentProberConfig.clients.find(c => c.is_5ghz && c.ip && /^\d{1,3}(\.\d{1,3}){3}$/.test(c.ip)) ||
                           currentProberConfig.clients.find(c => c.ip && /^\d{1,3}(\.\d{1,3}){3}$/.test(c.ip));
        if (autoClient) {
            mac = autoClient.mac.toLowerCase();
            ip = autoClient.ip;
            syncTargetDeviceToV6(mac, ip, autoClient.hostname || '');
        }
    }
    if (!/^([0-9a-f]{2}:){5}[0-9a-f]{2}$/.test(mac)) return null;
    return { mac, ip: /^\d{1,3}(\.\d{1,3}){3}$/.test(ip) ? ip : '' };
}

function populateGestureDeviceSelect(clients, currentTargetIp) {
    const select = document.getElementById('gesture-device-select');
    if (!select) return;

    const list = Array.isArray(clients) ? clients : (currentProberConfig && Array.isArray(currentProberConfig.clients) ? currentProberConfig.clients : []);
    const target = gestureTarget();
    const currentMac = (target && target.mac ? target.mac.toLowerCase() : '');
    const previousVal = select.value || currentMac;

    select.innerHTML = '';

    // Bỏ thiết bị 2.4 GHz, chỉ lấy các thiết bị 5 GHz
    const list5g = list.filter(c => {
        if (!c.mac) return false;
        if (c.is_5ghz) return true;
        if (c.freq && c.freq > 5000) return true;
        if (c.iface && (c.iface.includes('.0-') || c.iface.includes('5g') || c.iface.includes('5G'))) return true;
        return false;
    });
    const candidates = list5g.length > 0 ? list5g : list.filter(c => c.mac && !(c.freq && c.freq < 3000));

    if (!candidates.length) {
        select.innerHTML = ui('<option value="">Chưa có thiết bị 5 GHz</option>', '<option value="">No 5 GHz devices</option>');
        return;
    }

    let matchedOption = false;
    for (const c of candidates) {
        if (!c.mac) continue;
        const macLower = c.mac.toLowerCase();
        // Chỉ cần tên thiết bị
        const deviceName = (c.hostname && c.hostname !== '*' && c.hostname.trim())
            ? c.hostname.trim()
            : (c.ip || c.mac);

        const opt = document.createElement('option');
        opt.value = macLower;
        opt.textContent = deviceName;
        opt.title = `${deviceName} · ${c.ip || ui('chưa có IP', 'No IP address yet')} · ${c.mac}`;
        opt.dataset.ip = c.ip || '';
        opt.dataset.hostname = c.hostname || '';

        if (previousVal && (previousVal === macLower || (target && target.ip && target.ip === c.ip))) {
            opt.selected = true;
            matchedOption = true;
        }
        select.appendChild(opt);
    }

    if (!matchedOption && select.options.length > 0) {
        select.selectedIndex = 0;
    }
}

function updateGestureToolbar() {
    const target = gestureTarget();
    const statusText = document.getElementById('gesture-status-text');
    const statusDot = document.getElementById('gesture-status-dot');

    if (statusText && statusDot) {
        if (gestureFrame.running) {
            statusText.textContent = ui('AI đang phân tích sóng Wi-Fi...', 'AI is analyzing the Wi-Fi signal…');
            statusDot.style.background = '#00d2ff';
            statusDot.style.boxShadow = '0 0 10px #00d2ff';
        } else if (target && target.ip) {
            statusText.textContent = `${ui('Đã kết nối', 'Connected')} (${target.ip}) · ${ui('Sẵn sàng', 'Ready')}`;
            statusDot.style.background = '#5ce3bd';
            statusDot.style.boxShadow = '0 0 8px #5ce3bd';
        } else if (target && target.mac) {
            statusText.textContent = `${ui('Đang chờ cấp IP cho', 'Waiting for an IP address for')} ${target.mac}...`;
            statusDot.style.background = '#f59e0b';
            statusDot.style.boxShadow = '0 0 8px #f59e0b';
        } else {
            statusText.textContent = ui('Đang chờ chọn thiết bị 5 GHz...', 'Select a 5 GHz device…');
            statusDot.style.background = '#95acc0';
            statusDot.style.boxShadow = 'none';
        }
    }

    const openLink = document.getElementById('link-open-8082');
    if (openLink) openLink.href = `http://${gestureHost()}:8082/`;
}

function postToGestureFrame(type) {
    const iframe = document.getElementById('v8082-iframe');
    if (!iframe || !iframe.contentWindow || !gestureFrame.key) return;
    try { iframe.contentWindow.postMessage({ type }, `http://${gestureHost()}:8082`); } catch (_) {}
}

function waitGestureStopped(timeoutMs = 5000) {
    if (!gestureFrame.running) return Promise.resolve();
    return new Promise(resolve => {
        const timer = setTimeout(done, timeoutMs);
        function done() { clearTimeout(timer); resolve(); }
        gestureFrame.stopWaiters.push(done);
    });
}

window.addEventListener('message', async event => {
    let origin;
    try { origin = new URL(event.origin); } catch (_) { return; }
    if (origin.hostname !== gestureHost() || origin.port !== '8082') return;
    const data = event.data || {};

    // Handover thông minh: Chỉ dừng việc thu của tab Tổng quan khi người dùng thực sự bấm bắt đầu thu ở Bước 1
    if (data.type === 'WAKE_USER_START' || (data.type === 'WAKE_STATE' && data.running && !gestureFrame.running)) {
        gestureFrame.running = true;
        if (cfrState.running) {
            gestureFrame.resumeOverview = null;
            await stopCfrCapture(false);
        }
        updateGestureToolbar();
    } else if (data.type === 'WAKE_USER_STOP' || (data.type === 'WAKE_STATE' && !data.running && gestureFrame.running)) {
        gestureFrame.running = false;
        const waiters = gestureFrame.stopWaiters.splice(0);
        waiters.forEach(fn => fn());
        updateGestureToolbar();
    } else if (data.type === 'WAKE_STATE') {
        gestureFrame.running = Boolean(data.running);
        if (!gestureFrame.running) {
            const waiters = gestureFrame.stopWaiters.splice(0);
            waiters.forEach(fn => fn());
        }
        updateGestureToolbar();
    }
});

async function enterGestureView() {
    updateGestureToolbar();
    populateGestureDeviceSelect();
    const iframe = document.getElementById('v8082-iframe');
    const empty = document.getElementById('v8082-empty');
    const target = gestureTarget();
    if (!iframe) return;

    if (!target || !target.ip) {
        if (empty) {
            empty.hidden = false;
            const detail = document.getElementById('v8082-empty-detail');
            if (detail) detail.textContent = target
                ? `${ui('Thiết bị', 'Device')} ${target.mac} ${ui('chưa có địa chỉ IPv4. Chọn một thiết bị 5 GHz khác từ danh sách ở trên.', 'has no IPv4 address. Choose another 5 GHz device above.')}`
                : ui('Chọn một điện thoại 5 GHz trong danh sách thiết bị ở trên để bắt đầu trải nghiệm.', 'Select a 5 GHz phone above to get started.');
        }
        return;
    }
    if (empty) empty.hidden = true;

    // Không dừng tab Tổng quan ngay tại đây! Tab Tổng quan vẫn chạy cho tới khi bấm Bắt đầu trải nghiệm ở Bước 1.
    const key = `${target.mac}|${target.ip}`;
    if (gestureFrame.key && gestureFrame.key !== key) {
        postToGestureFrame('WAKE_STOP');
        await waitGestureStopped();
        if (activeView !== 'gesture_v') return;
    }
    if (gestureFrame.key !== key || !iframe.src || iframe.src === 'about:blank') {
        gestureFrame.key = key;
        gestureFrame.paused = true;
        iframe.src = `http://${gestureHost()}:8082/?embed=1&mac=${encodeURIComponent(target.mac)}&ip=${encodeURIComponent(target.ip)}`;
    }
    updateGestureToolbar();
}

async function leaveGestureView() {
    if (!gestureFrame.key) return;
    // Rời tab Cử chỉ chữ V: dừng thu tín hiệu của model 8082
    postToGestureFrame('WAKE_STOP');
    gestureFrame.resumeOverview = null;
    await waitGestureStopped();

    // Tuyệt đối không tự động bắt đầu thu khi quay lại tab Tổng quan.
    // Nếu có tiến trình thu nào đang chạy dở, dừng hẳn lại để giữ trạng thái nghỉ (idle).
    if (cfrState.running) {
        await stopCfrCapture(false);
    }
}

async function fetchV6Devices(forceRefresh = false) {
    try {
        const res = await fetch('/api/v6/devices');
        if (!res.ok) return;
        const devices = await res.json();
        v6State.devices = Array.isArray(devices) ? devices : [];

        // Hợp nhất với danh sách trạm từ currentProberConfig nếu có
        if (currentProberConfig && Array.isArray(currentProberConfig.clients)) {
            for (const pc of currentProberConfig.clients) {
                if (!pc.mac) continue;
                const exists = v6State.devices.find(d => d.mac && d.mac.toLowerCase() === pc.mac.toLowerCase());
                if (!exists) {
                    v6State.devices.push({ mac: pc.mac, ip: pc.ip || '', is_5ghz: pc.is_5ghz });
                } else if (pc.ip && !exists.ip) {
                    exists.ip = pc.ip;
                }
            }
        }

        if (domElements.v6DeviceSelect) {
            const currentSelected = domElements.v6DeviceSelect.value || v6State.mac || cfrState.target_mac || cfrState.targetMac || '';
            domElements.v6DeviceSelect.innerHTML = '';
            
            if (v6State.devices.length === 0) {
                const emptyOpt = document.createElement('option');
                emptyOpt.value = '';
                emptyOpt.textContent = ui('Chưa phát hiện thiết bị (Bấm Tìm thiết bị)', 'No devices found. Select Find devices.');
                domElements.v6DeviceSelect.appendChild(emptyOpt);
            } else {
                for (const d of v6State.devices) {
                    const opt = document.createElement('option');
                    opt.value = d.mac;
                    opt.dataset.ip = d.ip || '';
                    const label = `${d.ip ? d.ip + ' · ' : ''}${d.mac}${d.is_5ghz ? ' (5 GHz)' : ''}`;
                    opt.textContent = label;
                    domElements.v6DeviceSelect.appendChild(opt);
                }
            }

            // Đồng bộ thiết bị đã chọn trước đó
            if (currentSelected) {
                syncTargetDeviceToV6(currentSelected, v6State.ip || cfrState.target_ip || cfrState.targetIp);
            } else if (v6State.devices.length > 0) {
                const first5g = v6State.devices.find(d => d.is_5ghz) || v6State.devices[0];
                syncTargetDeviceToV6(first5g.mac, first5g.ip);
            }
        }
    } catch (e) {
        console.warn(ui('Lỗi tải danh sách thiết bị V6:', 'Failed to load devices for V6'), e);
    }
}

async function startV6Capture() {
    if (v6State.running || cfrState.running) {
        v6State.running = true;
        updateV6UIControls(true);
        return;
    }

    let mac = (domElements.v6DeviceSelect ? domElements.v6DeviceSelect.value : '') || v6State.mac || cfrState.target_mac || cfrState.targetMac || '';
    let ip = (domElements.v6IpInput ? domElements.v6IpInput.value.trim() : '') || v6State.ip || cfrState.target_ip || cfrState.targetIp || '';

    if (!mac) {
        showV6Notice(ui('Vui lòng chọn thiết bị trước khi bắt đầu', 'Select a device before starting'), true);
        return;
    }

    await startCfrCapture({ mac, ip });
}

async function stopV6Capture(clearMaster = true) {
    if (clearMaster) {
        v6State.masterActive = false;
    }
    stopV6Polling();
    v6State.running = false;
    updateV6UIControls(false);
    if (cfrState.running) {
        await stopCfrCapture(clearMaster);
    }
    renderV({ state: 'READY', stroke_progress: 0, stroke_fraction: 0, score: 0, label: 0 });
}

function startV6Polling() {
    stopV6Polling();
    // Đã dùng luồng SSE /events duy nhất đẩy v6_state thời gian thực,
    // không khởi động polling HTTP 60ms để tránh xung đột lock mutex và nghẽn tài nguyên router.
}

function stopV6Polling() {
    if (v6State.pollTimer) {
        clearInterval(v6State.pollTimer);
        v6State.pollTimer = null;
    }
}

async function pollV6Score() {
    // Không thực hiện request HTTP - toàn bộ dữ liệu V6 được nhận qua luồng SSE thời gian thực
    return;
}

function initV6Controls() {
    const btnResetGesture = document.getElementById('btnResetGesture');
    if (btnResetGesture) {
        btnResetGesture.addEventListener('click', async () => {
            btnResetGesture.classList.add('loading');
            try {
                await fetch('/api/v6/reset', { method: 'POST' });
            } catch (err) {
                console.warn('Reset gesture error:', err);
            }
            const strokeDown = document.getElementById('vStrokeDown');
            const strokeUp = document.getElementById('vStrokeUp');
            const pointSvg = document.getElementById('vPointSvg');
            const stateLabel = document.getElementById('v6StateLabel');
            if (strokeDown) strokeDown.style.strokeDashoffset = '147px';
            if (strokeUp) strokeUp.style.strokeDashoffset = '147px';
            if (pointSvg) pointSvg.classList.remove('active');
            if (stateLabel) {
                stateLabel.textContent = currentLang === 'vi' ? 'Sẵn sàng' : 'Ready';
                stateLabel.className = 'v6-status-text ready';
            }
            if (domElements.m5rScoreDisplay) domElements.m5rScoreDisplay.textContent = '0.0000';
            if (domElements.m5rLabelChip) {
                domElements.m5rLabelChip.className = 'motion-chip chip-still';
                domElements.m5rLabelChip.textContent = currentLang === 'vi' ? '0 · TĨNH' : '0 · STILL';
            }
            if (domElements.m5rStageDisplay) {
                domElements.m5rStageDisplay.textContent = currentLang === 'vi' ? 'SẴN SÀNG' : 'READY';
            }
            setTimeout(() => btnResetGesture.classList.remove('loading'), 300);
        });
    }

    if (domElements.v6StartBtn) {
        domElements.v6StartBtn.addEventListener('click', startV6Capture);
    }
    if (domElements.v6StopBtn) {
        domElements.v6StopBtn.addEventListener('click', () => stopV6Capture(true));
    }
    if (domElements.v6RefreshBtn) {
        domElements.v6RefreshBtn.addEventListener('click', () => {
            fetchV6Devices(true);
        });
    }
    if (domElements.v6DeviceSelect) {
        domElements.v6DeviceSelect.addEventListener('change', () => {
            const sel = domElements.v6DeviceSelect;
            const opt = sel.options[sel.selectedIndex];
            if (opt) {
                const mac = opt.value;
                const ip = opt.dataset.ip || '';
                syncTargetDeviceToV6(mac, ip);
            }
        });
    }
    if (domElements.v6IpInput) {
        domElements.v6IpInput.addEventListener('input', () => {
            v6State.ip = domElements.v6IpInput.value.trim();
        });
    }

    // Thiết lập và khởi tạo bộ nút chuyển chế độ chống nhiễu người ở gần
    const sensButtons = document.querySelectorAll('.v6-sens-btn');
    if (sensButtons.length > 0) {
        sensButtons.forEach(btn => {
            btn.addEventListener('click', async () => {
                sensButtons.forEach(b => b.classList.remove('active'));
                btn.classList.add('active');
                const high = parseFloat(btn.dataset.high) || 0.80;
                const low = parseFloat(btn.dataset.low) || 0.65;
                const mode = btn.dataset.mode || 'anti_noise';
                try {
                    localStorage.setItem('v6_sens_mode', mode);
                    await fetch('/api/v6/sensitivity', {
                        method: 'POST',
                        headers: { 'Content-Type': 'application/json' },
                        body: JSON.stringify({ threshold_high: high, threshold_low: low })
                    });
                } catch (_) {}
                const teleThres = document.getElementById('v6-tele-threshold');
                if (teleThres) {
                    teleThres.textContent = `${high.toFixed(2)} / ${low.toFixed(2)}`;
                }
            });
        });

        // Khôi phục lựa chọn đã lưu hoặc mặc định anti_noise (0.80 / 0.65)
        const savedMode = localStorage.getItem('v6_sens_mode') || 'anti_noise';
        const targetBtn = Array.from(sensButtons).find(b => b.dataset.mode === savedMode) || sensButtons[1];
        if (targetBtn) {
            sensButtons.forEach(b => b.classList.remove('active'));
            targetBtn.classList.add('active');
            const high = parseFloat(targetBtn.dataset.high) || 0.80;
            const low = parseFloat(targetBtn.dataset.low) || 0.65;
            fetch('/api/v6/sensitivity', {
                method: 'POST',
                headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify({ threshold_high: high, threshold_low: low })
            }).catch(() => {});
            const teleThres = document.getElementById('v6-tele-threshold');
            if (teleThres) {
                teleThres.textContent = `${high.toFixed(2)} / ${low.toFixed(2)}`;
            }
        }
    }
    // Bộ nút nạp lại giao diện 8082
    const btnReload8082 = document.getElementById('btn-reload-8082');
    if (btnReload8082) {
        btnReload8082.addEventListener('click', () => {
            gestureFrame.key = '';
            if (activeView === 'gesture_v') enterGestureView();
        });
    }
    const btnPause8082 = document.getElementById('btn-pause-8082');
    if (btnPause8082) {
        btnPause8082.addEventListener('click', () => {
            gestureFrame.paused = !gestureFrame.paused;
            postToGestureFrame(gestureFrame.paused ? 'WAKE_STOP' : 'WAKE_START');
            updateGestureToolbar();
        });
    }

    // Khôi phục thiết bị đã chọn từ localStorage khi khởi động
    try {
        const savedMac = localStorage.getItem('edge_csi_selected_mac');
        const savedIp = localStorage.getItem('edge_csi_selected_ip');
        if (savedMac) {
            v6State.mac = savedMac;
            v6State.ip = savedIp || '';
            cfrState.targetMac = savedMac;
            cfrState.targetIp = savedIp || '';
            syncTargetDeviceToV6(savedMac, savedIp);
        }
    } catch (_) {}
}

async function setView(view) {
    const viewDict = i18n[currentLang]?.views || i18n.vi.views;
    const targetView = viewDict[view] ? view : 'overview';
    activeView = targetView;
    document.querySelectorAll('.tab-btn').forEach(button => {
        button.classList.toggle('active', button.dataset.view === targetView);
    });
    const titleEl = document.getElementById('page-title');
    if (titleEl) titleEl.textContent = viewDict[targetView].title;

    const cfrPanel = document.getElementById('cfr-panel');
    const radarSplit = document.getElementById('radar-doppler-split');
    const multiWorkspace = document.getElementById('multi-tx-workspace');
    if (cfrPanel) { cfrPanel.hidden = false; cfrPanel.style.display = ''; }
    if (radarSplit) { radarSplit.hidden = false; radarSplit.style.display = ''; }
    if (multiWorkspace) { multiWorkspace.hidden = false; multiWorkspace.style.display = ''; }

    syncMultiWorkspaceVisibility();
    updateOverviewChartHeader();
    if (overviewChartMode === 'heatmap' || overviewChartMode === 'motion') {
        pollDopplerHeatmap();
    }

    const chainCtrl = document.getElementById('chain-control');
    if (chainCtrl) chainCtrl.hidden = true;
    scheduleRender();
}

document.querySelectorAll('.tab-btn').forEach(button => {
    button.addEventListener('click', () => setView(button.dataset.view));
});

chainSelect.addEventListener('change', scheduleRender);
calibrateButton.addEventListener('click', requestCalibration);

function getTargetMacForDistance() {
    if (cfrState && cfrState.capture_mode === 'multi' && focusedMultiMac) {
        return focusedMultiMac.toUpperCase();
    }
    let targetMac = cfrState.targetMac || cfrState.target_mac || '';
    if (!targetMac && currentProberConfig && currentProberConfig.clients && currentProberConfig.clients.length > 0) {
        const c5 = currentProberConfig.clients.find(c => c.is_5ghz) || currentProberConfig.clients[0];
        if (c5) targetMac = c5.mac;
    }
    return targetMac || 'auto';
}

function syncDistanceEnvUI(envMode, nVal) {
    if (domElements.envTabLoS && domElements.envTabStandard && domElements.envTabNLoS) {
        domElements.envTabLoS.classList.toggle('active', envMode === 'los');
        domElements.envTabStandard.classList.toggle('active', envMode === 'standard');
        domElements.envTabNLoS.classList.toggle('active', envMode === 'nlos');
    }
    if (domElements.distNInput && document.activeElement !== domElements.distNInput && nVal !== undefined) {
        domElements.distNInput.value = Number(nVal).toFixed(2);
    }
}

function initDistanceControls() {
    const tabs = [
        { el: domElements.envTabLoS, env: 'los', defN: 1.75 },
        { el: domElements.envTabStandard, env: 'standard', defN: 2.15 },
        { el: domElements.envTabNLoS, env: 'nlos', defN: 3.00 }
    ];

    tabs.forEach(item => {
        if (!item.el) return;
        item.el.addEventListener('click', async () => {
            tabs.forEach(t => { if (t.el) t.el.classList.remove('active'); });
            item.el.classList.add('active');
            if (domElements.distNInput) {
                domElements.distNInput.value = item.defN.toFixed(2);
            }
            const targetMac = getTargetMacForDistance();
            try {
                await fetch('/api/distance/set_env', {
                    method: 'POST',
                    headers: { 'Content-Type': 'application/json' },
                    body: JSON.stringify({ env: item.env, n: item.defN, mac: targetMac })
                });
            } catch (err) {
                console.error('Failed to set distance env:', err);
            }
        });
    });

    const sendNUpdate = async (nVal) => {
        const targetMac = getTargetMacForDistance();
        try {
            await fetch('/api/distance/set_n', {
                method: 'POST',
                headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify({ n: nVal, mac: targetMac })
            });
        } catch (err) {
            console.error('Failed to set path loss exponent n:', err);
        }
    };

    if (domElements.distNDec) {
        domElements.distNDec.addEventListener('click', () => {
            let n = parseFloat(domElements.distNInput ? domElements.distNInput.value : '1.75') || 1.75;
            n = Math.max(1.0, Math.round((n - 0.05) * 100) / 100);
            if (domElements.distNInput) domElements.distNInput.value = n.toFixed(2);
            sendNUpdate(n);
        });
    }

    if (domElements.distNInc) {
        domElements.distNInc.addEventListener('click', () => {
            let n = parseFloat(domElements.distNInput ? domElements.distNInput.value : '1.75') || 1.75;
            n = Math.min(5.0, Math.round((n + 0.05) * 100) / 100);
            if (domElements.distNInput) domElements.distNInput.value = n.toFixed(2);
            sendNUpdate(n);
        });
    }

    if (domElements.distNInput) {
        domElements.distNInput.addEventListener('change', () => {
            let n = parseFloat(domElements.distNInput.value);
            if (isNaN(n) || n < 1.0) n = 1.0;
            if (n > 5.0) n = 5.0;
            domElements.distNInput.value = n.toFixed(2);
            sendNUpdate(n);
        });
    }
}
initDistanceControls();

if (domElements.distCalBtn) {
    domElements.distCalBtn.addEventListener('click', async () => {
        const promptMsg = currentLang === 'vi'
            ? 'Nhập khoảng cách thực tế từ router tới thiết bị (mét):\n(Nhập 0 hoặc "reset" để đặt lại về mặc định)'
            : 'Enter actual distance from router to device (meters):\n(Enter 0 or "reset" to reset to defaults)';
        const input = window.prompt(promptMsg, '1.5');
        if (!input) return;

        let targetMac = getTargetMacForDistance();

        const trimmed = input.trim().toLowerCase();
        if (trimmed === '0' || trimmed === 'reset') {
            try {
                const res = await fetch('/api/distance/reset_cal', {
                    method: 'POST',
                    headers: { 'Content-Type': 'application/json' },
                    body: JSON.stringify({ mac: targetMac })
                });
                if (res.ok) {
                    alert(currentLang === 'vi' ? 'Đã đặt lại hiệu chuẩn khoảng cách về mặc định!' : 'Distance calibration reset to default!');
                }
            } catch (e) {
                console.error(e);
            }
            return;
        }

        const distM = parseFloat(trimmed);
        if (isNaN(distM) || distM < 0.2 || distM > 25.0) {
            alert(currentLang === 'vi' ? 'Khoảng cách không hợp lệ! Vui lòng nhập từ 0.2 đến 25 mét.' : 'Invalid distance! Please enter between 0.2 and 25 meters.');
            return;
        }

        const customN = parseFloat(domElements.distNInput ? domElements.distNInput.value : '1.75') || 1.75;
        try {
            const res = await fetch('/api/distance/calibrate', {
                method: 'POST',
                headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify({ distance_m: distM, mac: targetMac, n: customN })
            });
            if (res.ok) {
                const data = await res.json();
                alert(currentLang === 'vi'
                    ? `Hiệu chuẩn thành công tại ${distM} m!\nThiết bị: ${data.mac || targetMac}\nA1m = ${data.applied_a_1m} dBm · n = ${data.applied_n || customN} (${data.band})`
                    : `Calibrated successfully at ${distM} m!\nDevice: ${data.mac || targetMac}\nA1m = ${data.applied_a_1m} dBm · n = ${data.applied_n || customN} (${data.band})`);
            } else {
                const err = await res.json();
                alert(`${ui('Lỗi:', 'Error:')} ${err.error || 'Calibration failed'}`);
            }
        } catch (e) {
            console.error(e);
            alert(`${ui('Lỗi kết nối API:', 'API connection error:')} ${e.message}`);
        }
    });
}

if (domElements.stabilityTechToggleBtn && domElements.stabilityTechDetails) {
    domElements.stabilityTechToggleBtn.addEventListener('click', () => {
        const isHidden = domElements.stabilityTechDetails.hidden;
        domElements.stabilityTechDetails.hidden = !isHidden;
        if (domElements.techToggleText) {
            domElements.techToggleText.textContent = isHidden
                ? (currentLang === 'vi' ? '[-] Thu gọn' : '[-] Collapse')
                : (currentLang === 'vi' ? '[+] Chi tiết kỹ thuật' : '[+] Tech details');
        }
    });
}

if (domElements.gestureModelSelect) {
    domElements.gestureModelSelect.addEventListener('change', async (e) => {
        const chosen = e.target.value;
        try {
            const res = await fetch('/api/model/select', {
                method: 'POST',
                headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify({ model: chosen })
            });
            const data = await res.json();
            if (res.ok && data.status === 'ok') {
                if (domElements.vTeleActiveModel) {
                    domElements.vTeleActiveModel.textContent = chosen;
                }
                const msg = currentLang === 'vi'
                    ? `Đã chuyển sang mô hình: ${chosen}`
                    : `Switched to model: ${chosen}`;
                if (typeof showToast === 'function') {
                    showToast(msg, 'success');
                } else {
                    console.log(msg);
                }
            } else {
                alert(currentLang === 'vi' ? 'Không thể chuyển đổi mô hình!' : 'Failed to switch model!');
            }
        } catch (err) {
            console.error('Model switch request failed:', err);
        }
    });
}

async function requestCalibration() {
    calibrateButton.disabled = true;
    const previousLabel = calibrateButton.textContent;
    calibrateButton.textContent = currentLang === 'vi' ? 'Đang yêu cầu…' : 'Requesting…';
    try {
        const response = await fetch('/api/calibrate', { method: 'POST' });
        if (!response.ok) {
            const details = await response.text();
            throw new Error(`Calibration request failed: ${details}`);
        }
        motionHistory = [];
        latestDopplerSnapshot = null;
        if (domElements.optPresenceEmpty) domElements.optPresenceEmpty.className = 'presence-opt-pill';
        if (domElements.optPresenceMoving) domElements.optPresenceMoving.className = 'presence-opt-pill';
        if (domElements.presenceRegimeChip) {
            domElements.presenceRegimeChip.className = 'motion-chip';
            domElements.presenceRegimeChip.textContent = t('regime_calib');
        }
        const pv = document.getElementById('presence-value');
        if (pv) pv.textContent = t('presence_calibrating');
        const pc = document.getElementById('presence-caption');
        if (pc) pc.textContent = t('caption_calibrating');
        const mv = document.getElementById('motion-value');
        if (mv) mv.textContent = '—';
        const mc = document.getElementById('motion-caption');
        if (mc) mc.textContent = currentLang === 'vi' ? 'Đang khởi tạo cửa sổ 20 frame' : 'Initializing 20-frame window';
        setStatus('waiting', t('status_calibrating'));
        scheduleRender();
    } catch (error) {
        console.error('Unable to restart motion calibration', error);
        setStatus('offline', 'Error requesting calibration');
    } finally {
        calibrateButton.textContent = previousLabel;
        calibrateButton.disabled = false;
    }
}

function updateChainOptions(frame) {
    if (!chainSelect || !frame || !Array.isArray(frame.chains) || frame.chains.length === 0) return;
    const selected = Number(chainSelect.value) || 0;
    if (chainSelect.options.length === frame.chains.length) return;
    if (typeof chainSelect.replaceChildren === 'function') {
        chainSelect.replaceChildren();
    } else {
        chainSelect.innerHTML = '';
    }
    frame.chains.forEach((_, index) => {
        const option = document.createElement('option');
        option.value = String(index);
        option.textContent = `Chain ${index}`;
        chainSelect.append(option);
    });
    chainSelect.value = String(Math.min(selected, Math.max(frame.chains.length - 1, 0)));
}

function acceptFrame(frame) {
    if (!frame || !Array.isArray(frame.chains) || frame.chains.length === 0) {
        if (!latestFrame) {
            setStatus('waiting', t('caption_waiting_csi'));
        }
        return;
    }
    const isNewFrame = !latestFrame ||
        frame.timestamp_ns !== latestFrame.timestamp_ns ||
        frame.phy_ppdu_id !== latestFrame.phy_ppdu_id;
    latestFrame = frame;
    captureStartedAt = 0;
    autoWakeAttempts = 0;
    updateChainOptions(frame);

    const now = performance.now();
    if (isNewFrame) {
        lastFrameAt = now;
        receiveTimes.push(now);
        if (receiveTimes.length > 20) receiveTimes.shift();
        if (receiveTimes.length > 1) {
            const intervals = receiveTimes.slice(1).map((time, index) => time - receiveTimes[index]);
            const average = intervals.reduce((sum, value) => sum + value, 0) / intervals.length;
            frameRate = average > 0 ? 1000 / average : 0;
        }

        const val = frame.doppler_ready
            ? (Number(frame.doppler_energy_db) || 0)
            : (Number(frame.motion_score) || 0);
        motionHistory.push({
            time: now,
            score: val,
            isDb: Boolean(frame.doppler_ready),
            f90: Number(frame.doppler_hz) || 0
        });
        if (motionHistory.length > 180) motionHistory.shift();
    }

    if (now - lastDomUpdateAt >= 100 || isNewFrame && !lastDomUpdateAt) {
        lastDomUpdateAt = now;
        renderRadarTopology();
        if (!(cfrState.running && inspectedPreviewMac)) {
            updateDomMetrics(frame, isNewFrame, now);
            updateInspectorHeaderUI();
        }
    }

    const isMultiView = (cfrState && cfrState.capture_mode === 'multi') && activeView === 'overview';
    const dopplerPolledView = activeView === 'overview' &&
        (isMultiView || overviewChartMode === 'heatmap' || (overviewChartMode === 'motion' && Boolean(latestDopplerSnapshot?.ready)));
    if (!dopplerPolledView) {
        scheduleRender();
    }
}

let csiEventSource = null;
let csiEventSourceMac = '';

function cleanupStream() {
    if (csiEventSource) {
        try {
            csiEventSource.close();
        } catch (_) {}
        csiEventSource = null;
        csiEventSourceMac = '';
    }
}
window.addEventListener('beforeunload', cleanupStream);
window.addEventListener('pagehide', cleanupStream);

function connectStream(forceReconnect = false) {
    if (!('EventSource' in window)) {
        setStatus('offline', 'Browser does not support EventSource');
        return;
    }
    const desiredMac = (cfrState.capture_mode === 'multi' && focusedMultiMac) ? focusedMultiMac.toLowerCase() : '';
    if (!forceReconnect && csiEventSource && csiEventSourceMac === desiredMac && csiEventSource.readyState !== 2) {
        return;
    }
    cleanupStream();
    const url = desiredMac ? `/events?mac=${encodeURIComponent(desiredMac)}` : '/events';
    const source = new EventSource(url);
    csiEventSource = source;
    csiEventSourceMac = desiredMac;
    let consecutiveJsonErrors = 0;
    source.addEventListener('csi', event => {
        let frame = null;
        try {
            frame = JSON.parse(event.data);
            consecutiveJsonErrors = 0;
        } catch (error) {
            consecutiveJsonErrors++;
            console.warn(`[CSI] Frame JSON parse error (#${consecutiveJsonErrors}):`, error, event.data ? event.data.slice(0, 150) : '');
            if (consecutiveJsonErrors > 10) {
                setStatus('offline', 'Invalid payload format');
            }
            return;
        }
        try {
            acceptFrame(frame);
        } catch (err) {
            console.error('Error rendering CSI frame in UI:', err);
        }
    });
    source.addEventListener('multi_summary', event => {
        try {
            const ms = JSON.parse(event.data);
            if (!ms || !Array.isArray(ms.devices)) return;
            const justSwitchedSingle = (cfrState.capture_mode === 'single') &&
                ((performance.now() - userModeSwitchAt) < 4000 || !cfrState.running && ms.capture_mode !== 'multi');
            if (justSwitchedSingle) {
                return;
            }
            multiSummaryData = ms;
            pruneDisconnectedMultiTargets(
                getDisconnectedMultiTargetMacs(cfrState.targets, cfrState.capture_mode)
            );
            const hasLiveMulti = ms.capture_mode === 'multi' && (cfrState.running || ms.devices.some(d => d.live));
            if (hasLiveMulti && cfrState.capture_mode !== 'multi') {
                cfrState.capture_mode = 'multi';
                syncMultiWorkspaceVisibility();
                renderCfrUI();
            }
            const nowMs = performance.now();
            ms.devices.forEach(d => {
                const mk = (d.mac_key || d.mac || '').toLowerCase();
                if (!mk) return;
                if (!multiMotionHistory[mk]) multiMotionHistory[mk] = [];
                if (d.has_data) {
                    multiMotionHistory[mk].push({
                        time: nowMs,
                        db: Number(d.doppler_energy_db) || 0,
                        score: Number(d.motion_score) || 0
                    });
                    if (multiMotionHistory[mk].length > 160) multiMotionHistory[mk].shift();
                }
            });
            if (!focusedMultiMac && ms.devices.length > 0) {
                focusedMultiMac = ms.devices[0].mac || '';
            }
            maybeAutoFocusMovingTx(ms);
            updateMultiTxWorkspaceDOM(ms);
            renderRadarTopology();
            updateInspectorHeaderUI();
            if (overviewChartMode !== 'heatmap') {
                scheduleRender();
            }
        } catch (err) {
            console.warn('Error parsing multi_summary SSE:', err);
        }
    });
    source.onopen = () => {
        if (!latestFrame) setStatus('waiting', t('status_connected'));
    };
    source.onerror = () => {
        if (!latestFrame) setStatus('offline', 'Connection error');
        else setStatus('waiting', t('status_disrupted'));
    };
}

function resizeCanvas() {
    const ratio = Math.max(1, window.devicePixelRatio || 1);
    const bounds = canvas.getBoundingClientRect();
    const width = Math.max(300, Math.floor((bounds.width || 560) * ratio));
    const height = Math.max(160, Math.floor((bounds.height || 210) * ratio));
    if (canvas.width !== width || canvas.height !== height) {
        canvas.width = width;
        canvas.height = height;
    }
    if (energyCanvas) {
        const eb = energyCanvas.getBoundingClientRect();
        const ew = Math.max(300, Math.floor((eb.width || 560) * ratio));
        const eh = Math.max(120, Math.floor((eb.height || 148) * ratio));
        if (energyCanvas.width !== ew || energyCanvas.height !== eh) {
            energyCanvas.width = ew;
            energyCanvas.height = eh;
        }
    }
    scheduleRender();
}

const DOPPLER_RGB_LUT = (() => {
    const stops = [
        [0.00, [13, 22, 34]],
        [0.22, [20, 48, 88]],
        [0.45, [14, 116, 144]],
        [0.68, [234, 179, 8]],
        [0.86, [249, 115, 22]],
        [1.00, [239, 68, 68]]
    ];
    const rArr = new Uint8Array(256);
    const gArr = new Uint8Array(256);
    const bArr = new Uint8Array(256);
    const cssArr = new Array(256);
    for (let k = 0; k < 256; k++) {
        const t = k / 255;
        let rr = 239, gg = 68, bb = 68;
        for (let i = 0; i < stops.length - 1; i++) {
            const [t0, c0] = stops[i];
            const [t1, c1] = stops[i + 1];
            if (t <= t1) {
                const f = (t - t0) / Math.max(1e-6, t1 - t0);
                rr = Math.round(c0[0] + f * (c1[0] - c0[0]));
                gg = Math.round(c0[1] + f * (c1[1] - c0[1]));
                bb = Math.round(c0[2] + f * (c1[2] - c0[2]));
                break;
            }
        }
        rArr[k] = rr;
        gArr[k] = gg;
        bArr[k] = bb;
        cssArr[k] = `rgb(${rr},${gg},${bb})`;
    }
    return { r: rArr, g: gArr, b: bArr, css: cssArr };
})();

function dopplerColor(dbVal) {
    const idx = Math.max(0, Math.min(255, Math.round((Number(dbVal) || 0) * (255 / 30))));
    return DOPPLER_RGB_LUT.css[idx];
}

let heatmapOffscreenCanvas = null;
let heatmapOffscreenCtx = null;
let heatmapOffscreenImg = null;

function updateDopplerKpiUI(mon) {
    const m = mon?.metrics;
    const pkLbl = currentLang === 'vi' ? 'Đỉnh 10s' : '10s peak';
    if (!m) {
        if (domElements.dkpiF90) domElements.dkpiF90.textContent = '0.0 Hz';
        if (domElements.dkpiF90Pk) domElements.dkpiF90Pk.textContent = `${pkLbl}: 0.0 Hz`;
        if (domElements.dkpiEnergy) domElements.dkpiEnergy.textContent = '0.0 dB';
        if (domElements.dkpiEnergyPk) domElements.dkpiEnergyPk.textContent = `${pkLbl}: 0.0 dB`;
        if (domElements.dkpiVel) domElements.dkpiVel.textContent = '0.00 m/s';
        if (domElements.dkpiVelPk) domElements.dkpiVelPk.textContent = `${currentLang === 'vi' ? 'Đỉnh' : 'Peak'}: 0.00`;
        return;
    }
    if (domElements.dkpiF90) domElements.dkpiF90.textContent = `${Number(m.doppler_f90_hz || 0).toFixed(1)} Hz`;
    if (domElements.dkpiF90Pk) {
        const hasRaw = Number.isFinite(Number(m.doppler_f90_raw_hz));
        const rawSuffix = hasRaw ? ` · ${ui('Thô:', 'Raw:')} ${Number(m.doppler_f90_raw_hz).toFixed(1)} Hz` : '';
        domElements.dkpiF90Pk.textContent = `${pkLbl}: ${Number(m.doppler_f90_peak_hz || 0).toFixed(1)} Hz${rawSuffix}`;
    }
    if (domElements.dkpiEnergy) domElements.dkpiEnergy.textContent = `${Number(m.energy_db || 0).toFixed(1)} dB`;
    if (domElements.dkpiEnergyPk) domElements.dkpiEnergyPk.textContent = `${pkLbl}: ${Number(m.energy_peak_db || 0).toFixed(1)} dB`;
    if (domElements.dkpiVel) domElements.dkpiVel.textContent = `${Number(m.velocity_mps || 0).toFixed(2)} m/s`;
    if (domElements.dkpiVelPk) domElements.dkpiVelPk.textContent = `${currentLang === 'vi' ? 'Đỉnh' : 'Peak'}: ${Number(m.velocity_peak_mps || 0).toFixed(2)}`;
    if (domElements.dkpiAcc) domElements.dkpiAcc.textContent = `${Number(m.accel_mps2 || 0).toFixed(1)} m/s²`;
    if (domElements.dkpiAccPk) domElements.dkpiAccPk.textContent = `${pkLbl}: ${Number(m.accel_peak_mps2 || 0).toFixed(1)} m/s²`;
    if (domElements.dkpiRms) domElements.dkpiRms.textContent = `${Number(m.rms_db || 0).toFixed(2)} dB`;
    if (domElements.dkpiRmsPk) domElements.dkpiRmsPk.textContent = `${pkLbl}: ${Number(m.rms_peak_db || 0).toFixed(2)} dB`;
}

function drawDopplerHeatmapOn(targetCtx, mon, width, height, calFramesOverride = null) {
    if (!targetCtx) return;
    const ratio = Math.max(1, window.devicePixelRatio || 1);
    const padL = 54 * ratio, padR = 54 * ratio, padT = 14 * ratio, padB = 28 * ratio;
    const plotW = Math.max(40, width - padL - padR), plotH = Math.max(40, height - padT - padB);
    const end = Math.max(10, mon?.end_t ?? 0), start = end - 10;
    const times = mon?.doppler_t ?? [], cols = mon?.doppler_db ?? [], freqs = mon?.freqs_hz ?? [];
    const fMin = freqs.length ? Number(freqs[0]) : 2.5;
    const rawTopFreq = freqs.length ? Number(freqs[freqs.length - 1]) : 45.0;
    const backendCap = Number(mon?.max_frequency_hz);
    const fMax = (Number.isFinite(backendCap) && backendCap > 0)
        ? Math.max(8.0, Math.min(rawTopFreq, backendCap))
        : (freqs.length ? Math.max(45.0, rawTopFreq) : 45.0);
    const x = tv => padL + plotW * (tv - start) / 10;
    const y = f => padT + plotH * (fMax - Math.max(fMin, Math.min(fMax, f))) / Math.max(1.0, (fMax - fMin));

    // Vùng nền thiếu dữ liệu (no_data): tối đậm tách biệt hẳn màu LUT[0] của cột CSI dưới nền
    targetCtx.fillStyle = '#06090f';
    targetCtx.fillRect(padL, padT, plotW, plotH);

    if (mon?.ready && times.length && cols.length && freqs.length) {
        targetCtx.save();
        targetCtx.beginPath();
        targetCtx.rect(padL, padT, plotW, plotH);
        targetCtx.clip();

        // Vẽ toàn bộ ma trận heatmap lên offscreen buffer 200xN rồi blit 1 lần bằng drawImage
        const texW = 200;
        const texH = Math.max(1, freqs.filter(f => Number(f) <= fMax + 0.05).length);
        if (!heatmapOffscreenCanvas || heatmapOffscreenCanvas.width !== texW || heatmapOffscreenCanvas.height !== texH) {
            heatmapOffscreenCanvas = document.createElement('canvas');
            heatmapOffscreenCanvas.width = texW;
            heatmapOffscreenCanvas.height = texH;
            heatmapOffscreenCtx = heatmapOffscreenCanvas.getContext('2d');
            heatmapOffscreenImg = heatmapOffscreenCtx.createImageData(texW, texH);
        }
        const px = heatmapOffscreenImg.data;
        const bgR = 6, bgG = 9, bgB = 15;
        for (let i = 0; i < px.length; i += 4) {
            px[i] = bgR; px[i + 1] = bgG; px[i + 2] = bgB; px[i + 3] = 255;
        }
        const rLut = DOPPLER_RGB_LUT.r;
        const gLut = DOPPLER_RGB_LUT.g;
        const bLut = DOPPLER_RGB_LUT.b;
        const scale = 255 / 30;
        const energyPts = mon?.energy_db ?? [];
        const visibleTimes = [];
        const belowFloorRanges = [];
        for (let j = 0; j < times.length; j++) {
            const tj = times[j];
            if (tj < start - 0.15 || tj > end + 0.1) continue;
            const col = cols[j];
            if (!col) continue;
            visibleTimes.push(tj);
            const eVal = Array.isArray(energyPts[j]) ? Number(energyPts[j][1]) : Number(energyPts[j]);
            if (Number.isFinite(eVal) && eVal <= 2.0) {
                belowFloorRanges.push(tj);
            }
            const xStart = Math.max(0, Math.floor(((tj - 0.0425 - start) / 10) * texW));
            const xEnd = Math.min(texW, Math.max(xStart + 1, Math.ceil(((tj + 0.0425 - start) / 10) * texW)));
            for (let fi = 0; fi < texH; fi++) {
                const rawVal = Number(col[fi]) || 0;
                const lutIdx = rawVal <= 0 ? 0 : (rawVal >= 30 ? 255 : Math.round(rawVal * scale));
                const r = rLut[lutIdx], g = gLut[lutIdx], b = bLut[lutIdx];
                const rowOffset = (texH - 1 - fi) * texW;
                for (let xp = xStart; xp < xEnd; xp++) {
                    const p = (rowOffset + xp) * 4;
                    px[p] = r; px[p + 1] = g; px[p + 2] = b;
                }
            }
        }
        heatmapOffscreenCtx.putImageData(heatmapOffscreenImg, 0, 0);
        const prevSmooth = targetCtx.imageSmoothingEnabled;
        targetCtx.imageSmoothingEnabled = false;
        targetCtx.drawImage(heatmapOffscreenCanvas, padL, padT, plotW, plotH);
        targetCtx.imageSmoothingEnabled = prevSmooth;

        // Phân biệt rõ: vạch cyan mảnh = CSI sống nhưng dưới gate/nền; vạch cam mảnh = khoảng trống thiếu cột thật (>0.16s)
        const stripH = Math.max(2, Math.round(2.5 * ratio));
        if (belowFloorRanges.length > 0) {
            targetCtx.fillStyle = 'rgba(56, 189, 248, 0.42)';
            for (const tj of belowFloorRanges) {
                const x0 = Math.max(padL, x(tj - 0.0425));
                const x1 = Math.min(padL + plotW, x(tj + 0.0425));
                if (x1 > x0) targetCtx.fillRect(x0, padT + plotH - stripH, x1 - x0, stripH);
            }
        }
        targetCtx.fillStyle = 'rgba(245, 158, 11, 0.85)';
        for (let k = 1; k < visibleTimes.length; ++k) {
            if (visibleTimes[k] - visibleTimes[k - 1] > 0.16) {
                const gx0 = Math.max(padL, x(visibleTimes[k - 1] + 0.0425));
                const gx1 = Math.min(padL + plotW, x(visibleTimes[k] - 0.0425));
                if (gx1 > gx0) {
                    targetCtx.fillRect(gx0, padT, gx1 - gx0, stripH);
                    targetCtx.fillRect(gx0, padT + plotH - stripH, gx1 - gx0, stripH);
                }
            }
        }

        // Đường f90 thuần trước gate (mảnh xám-bạc, để thấy phổ vẫn có dao động kể cả khi gate=0)
        const f90RawPts = (mon.doppler_f90_raw ?? []).filter(([, v]) => Number.isFinite(v));
        if (f90RawPts.length >= 2) {
            targetCtx.beginPath();
            let prevRawT = null;
            f90RawPts.forEach(([pt, pv], idx) => {
                const px = x(pt);
                const py = y(Math.max(fMin, pv));
                if (idx === 0 || (prevRawT !== null && (pt - prevRawT) > 0.25)) targetCtx.moveTo(px, py);
                else targetCtx.lineTo(px, py);
                prevRawT = pt;
            });
            targetCtx.strokeStyle = 'rgba(148, 163, 184, 0.55)';
            targetCtx.lineWidth = 1.25 * ratio;
            targetCtx.setLineDash([2 * ratio, 3 * ratio]);
            targetCtx.stroke();
            targetCtx.setLineDash([]);
        }

        // Đường trắng f90 đã nhân Energy Gate (ngắt nét tại gap > 0.25s)
        const f90Pts = (mon.doppler_f90 ?? []).filter(([, v]) => Number.isFinite(v));
        if (f90Pts.length >= 2) {
            targetCtx.beginPath();
            let prevT = null;
            f90Pts.forEach(([pt, pv], idx) => {
                const px = x(pt);
                const py = y(Math.max(fMin, pv));
                if (idx === 0 || (prevT !== null && (pt - prevT) > 0.25)) targetCtx.moveTo(px, py);
                else targetCtx.lineTo(px, py);
                prevT = pt;
            });
            targetCtx.strokeStyle = 'rgba(255,255,255,0.92)';
            targetCtx.lineWidth = 2 * ratio;
            targetCtx.setLineDash([5 * ratio, 4 * ratio]);
            targetCtx.stroke();
            targetCtx.setLineDash([]);
        }

        // Dòng chẩn đoán nhỏ ở góc trên: phân biệt ngay floor, số gói/cửa sổ, số cửa sổ từ chối & trạng thái gate
        const winPkts = Number(mon.window_packets ?? mon.metrics?.window_packets ?? 0);
        const rejWin = Number(mon.rejected_windows ?? mon.metrics?.rejected_windows ?? 0);
        const floorDb = Number(mon.quiet_floor_db ?? -38);
        const curGate = Number(mon.metrics?.doppler_gate ?? (Number(mon.metrics?.energy_db || 0) > 2 ? 1 : 0));
        const diagTxt = `Floor ${floorDb.toFixed(1)} dB · Win ${winPkts} pkt · Rej ${rejWin} · Gate ${curGate > 0.01 ? ui('MỞ', 'OPEN') : ui('ĐÓNG', 'CLOSED')}`;
        targetCtx.font = `${10 * ratio}px "DM Mono", monospace`;
        targetCtx.textAlign = 'left';
        targetCtx.textBaseline = 'top';
        const tw = targetCtx.measureText(diagTxt).width;
        targetCtx.fillStyle = 'rgba(6, 9, 15, 0.72)';
        targetCtx.fillRect(padL + 6 * ratio, padT + 5 * ratio, tw + 10 * ratio, 16 * ratio);
        targetCtx.fillStyle = 'rgba(203, 213, 225, 0.9)';
        targetCtx.fillText(diagTxt, padL + 11 * ratio, padT + 8 * ratio);
        targetCtx.restore();
    } else {
        const calFrames = calFramesOverride !== null
            ? Number(calFramesOverride || 0)
            : Number(latestFrame?.motion_calibration_frames || 0);
        targetCtx.save();
        targetCtx.fillStyle = 'rgba(159, 179, 197, 0.85)';
        targetCtx.font = `${12.5 * ratio}px "DM Mono", monospace`;
        targetCtx.textAlign = 'center';
        targetCtx.textBaseline = 'middle';
        targetCtx.fillText(
            currentLang === 'vi'
                ? `Đang hiệu chuẩn 42 sóng Doppler (${Math.min(100, Math.round((calFrames / 40) * 100))}% nền)...`
                : `Calibrating 42-tone Doppler (${Math.min(100, Math.round((calFrames / 40) * 100))}% baseline)...`,
            padL + plotW / 2,
            padT + plotH / 2
        );
        targetCtx.restore();
    }

    // Lưới tần số tự co giãn theo cadence / Nyquist thực (20 Hz, 45 Hz hoặc 109 Hz)
    targetCtx.font = `${11 * ratio}px "DM Mono", monospace`;
    targetCtx.textBaseline = 'middle';
    const fTicks = (fMax > 60.0)
        ? [10, 30, 50, 70, 90, 105].filter(f => f <= fMax + 0.5)
        : [5, 10, 15, 20, 25, 35, 45].filter(f => f <= fMax + 0.5);
    for (const fTick of fTicks) {
        const gy = y(fTick);
        targetCtx.strokeStyle = 'rgba(255,255,255,0.12)';
        targetCtx.lineWidth = 1 * ratio;
        targetCtx.setLineDash([3 * ratio, 4 * ratio]);
        targetCtx.beginPath();
        targetCtx.moveTo(padL, gy);
        targetCtx.lineTo(padL + plotW, gy);
        targetCtx.stroke();
        targetCtx.setLineDash([]);
        targetCtx.fillStyle = '#9fb3c5';
        targetCtx.textAlign = 'right';
        targetCtx.fillText(`${fTick} Hz`, padL - 6 * ratio, gy);
    }

    // Thanh thang màu dB bên phải (0 -> +30 dB theo chuẩn STFT Heatmap)
    const barX = padL + plotW + 10 * ratio;
    const barW = 10 * ratio;
    const barGrad = targetCtx.createLinearGradient(0, padT + plotH, 0, padT);
    barGrad.addColorStop(0.00, '#0d1622');
    barGrad.addColorStop(0.22, '#143058');
    barGrad.addColorStop(0.45, '#0e7490');
    barGrad.addColorStop(0.68, '#eab308');
    barGrad.addColorStop(0.86, '#f97316');
    barGrad.addColorStop(1.00, '#ef4444');
    targetCtx.fillStyle = barGrad;
    targetCtx.fillRect(barX, padT, barW, plotH);
    targetCtx.strokeStyle = 'rgba(255,255,255,0.18)';
    targetCtx.lineWidth = 1 * ratio;
    targetCtx.strokeRect(barX, padT, barW, plotH);

    targetCtx.fillStyle = '#9fb3c5';
    targetCtx.font = `${10 * ratio}px "DM Mono", monospace`;
    targetCtx.textAlign = 'left';
    targetCtx.textBaseline = 'top';
    targetCtx.fillText('+30', barX + barW + 4 * ratio, padT);
    targetCtx.textBaseline = 'middle';
    targetCtx.fillText('+15', barX + barW + 4 * ratio, padT + plotH / 2);
    targetCtx.textBaseline = 'bottom';
    targetCtx.fillText('0 dB', barX + barW + 4 * ratio, padT + plotH);

    // Mốc thời gian 10s
    targetCtx.fillStyle = '#a9b8c7';
    targetCtx.font = `${12 * ratio}px "DM Mono", monospace`;
    targetCtx.textBaseline = 'alphabetic';
    targetCtx.textAlign = 'left';
    targetCtx.fillText(`${start.toFixed(1)} s`, padL, height - 7 * ratio);
    targetCtx.textAlign = 'right';
    targetCtx.fillText(`${end.toFixed(1)} s`, padL + plotW, height - 7 * ratio);
}

function drawDopplerHeatmap(mon, width, height) {
    drawDopplerHeatmapOn(context, mon, width, height, latestFrame?.motion_calibration_frames || 0);
}

function drawEnergyThresholdChartOn(targetCtx, values, width, height, thresholdDb = 6.0) {
    if (!targetCtx) return;
    targetCtx.clearRect(0, 0, width, height);
    if (!values || values.length === 0) return;

    const ratio = Math.max(1, window.devicePixelRatio || 1);
    const left = 52 * ratio;
    const right = 14 * ratio;
    const top = 16 * ratio;
    const bottom = 26 * ratio;
    const plotW = Math.max(40, width - left - right);
    const plotH = Math.max(40, height - top - bottom);

    const dataMax = Math.max(30.0, ...values.map(v => Number(v) || 0));
    const maxDb = Math.ceil(dataMax / 5) * 5;
    const minDb = 0.0;
    const xAt = idx => left + (values.length === 1 ? plotW / 2 : (idx / (values.length - 1)) * plotW);
    const yAt = val => top + ((maxDb - Math.max(minDb, Math.min(maxDb, val))) / (maxDb - minDb)) * plotH;

    // Horizontal grid
    targetCtx.strokeStyle = 'rgba(129, 150, 181, 0.14)';
    targetCtx.lineWidth = 1 * ratio;
    for (let i = 0; i <= 4; ++i) {
        const gy = top + (plotH * i) / 4;
        targetCtx.beginPath();
        targetCtx.moveTo(left, gy);
        targetCtx.lineTo(left + plotW, gy);
        targetCtx.stroke();
    }

    // Threshold line (6.0 dB)
    const thy = yAt(thresholdDb);
    targetCtx.save();
    targetCtx.strokeStyle = 'rgba(239, 68, 68, 0.78)';
    targetCtx.lineWidth = 1.4 * ratio;
    targetCtx.setLineDash([6 * ratio, 4 * ratio]);
    targetCtx.beginPath();
    targetCtx.moveTo(left, thy);
    targetCtx.lineTo(left + plotW, thy);
    targetCtx.stroke();
    targetCtx.setLineDash([]);
    targetCtx.fillStyle = '#fca5a5';
    targetCtx.font = `bold ${9.5 * ratio}px "DM Mono", monospace`;
    targetCtx.textAlign = 'right';
    targetCtx.textBaseline = 'bottom';
    targetCtx.fillText(`${ui('Ngưỡng:', 'Threshold:')} ${thresholdDb.toFixed(1)} dB`, left + plotW, thy - 3 * ratio);
    targetCtx.restore();

    // Draw curve colored cyan below threshold and red above threshold
    targetCtx.save();
    targetCtx.lineWidth = 2.4 * ratio;
    targetCtx.lineJoin = 'round';
    targetCtx.lineCap = 'round';
    for (let i = 1; i < values.length; ++i) {
        const v0 = Number(values[i - 1]) || 0;
        const v1 = Number(values[i]) || 0;
        const x0 = xAt(i - 1), y0 = yAt(v0);
        const x1 = xAt(i), y1 = yAt(v1);
        const isAlert = v0 >= thresholdDb || v1 >= thresholdDb;
        targetCtx.strokeStyle = isAlert ? '#ef4444' : '#00e5ff';
        targetCtx.beginPath();
        targetCtx.moveTo(x0, y0);
        targetCtx.lineTo(x1, y1);
        targetCtx.stroke();
    }
    targetCtx.restore();

    // Current value point + pill
    const lastVal = Number(values[values.length - 1]) || 0;
    const lx = xAt(values.length - 1);
    const ly = yAt(lastVal);
    const isLastAlert = lastVal >= thresholdDb;
    targetCtx.save();
    targetCtx.fillStyle = isLastAlert ? '#ef4444' : '#00e5ff';
    targetCtx.strokeStyle = '#ffffff';
    targetCtx.lineWidth = 1.5 * ratio;
    targetCtx.beginPath();
    targetCtx.arc(lx, ly, 4 * ratio, 0, Math.PI * 2);
    targetCtx.fill();
    targetCtx.stroke();

    const badgeTxt = `${lastVal.toFixed(1)} dB`;
    targetCtx.font = `bold ${10 * ratio}px "DM Mono", monospace`;
    const bw = targetCtx.measureText(badgeTxt).width + 12 * ratio;
    const bh = 18 * ratio;
    const bx = Math.max(left, Math.min(left + plotW - bw, lx - bw - 8 * ratio));
    const by = Math.max(top, Math.min(top + plotH - bh, ly - bh / 2));
    targetCtx.fillStyle = isLastAlert ? '#450a0a' : '#082032';
    targetCtx.strokeStyle = isLastAlert ? '#ef4444' : '#00e5ff';
    targetCtx.lineWidth = 1 * ratio;
    targetCtx.fillRect(bx, by, bw, bh);
    targetCtx.strokeRect(bx, by, bw, bh);
    targetCtx.fillStyle = '#ffffff';
    targetCtx.textAlign = 'center';
    targetCtx.textBaseline = 'middle';
    targetCtx.fillText(badgeTxt, bx + bw / 2, by + bh / 2);
    targetCtx.restore();

    // Axis labels
    targetCtx.fillStyle = '#8a96a8';
    targetCtx.font = `${10 * ratio}px "DM Mono", monospace`;
    targetCtx.textAlign = 'right';
    targetCtx.textBaseline = 'middle';
    targetCtx.fillText(`${maxDb} dB`, left - 6 * ratio, top + 4 * ratio);
    targetCtx.fillText(`${Math.round(maxDb / 2)} dB`, left - 6 * ratio, top + plotH / 2);
    targetCtx.fillText('0 dB', left - 6 * ratio, top + plotH);

    targetCtx.textBaseline = 'alphabetic';
    targetCtx.textAlign = 'left';
    targetCtx.fillText('-10 s', left, height - 6 * ratio);
    targetCtx.textAlign = 'right';
    targetCtx.fillStyle = '#67e8f9';
    targetCtx.fillText('Live', left + plotW, height - 6 * ratio);
}

function getInspectedDopplerBundle() {
    if (cfrState && cfrState.running && inspectedPreviewMac) {
        return { isMulti: false, mon: null, dev: null, energyVals: [], isPreviewOnly: true };
    }
    const isMulti = cfrState && cfrState.capture_mode === 'multi';
    if (isMulti) {
        const txList = getMultiTxListSnapshot(multiSummaryData);
        const focusKey = (focusedMultiMac || txList[0]?.mac || '').toLowerCase();
        const mon = focusKey ? (multiDopplerMap[focusKey] || null) : latestDopplerSnapshot;
        const dev = txList.find(d => (d.mac_key || d.mac || '').toLowerCase() === focusKey) || txList[0] || null;
        let energyVals = [];
        if (mon && mon.ready && Array.isArray(mon.energy_db) && mon.energy_db.length >= 2) {
            energyVals = mon.energy_db.map(pt => Number(pt[1]) || 0);
        } else if (focusKey && Array.isArray(multiMotionHistory[focusKey]) && multiMotionHistory[focusKey].length > 0) {
            energyVals = multiMotionHistory[focusKey].map(pt => (Number(pt.db) > 0 ? Number(pt.db) : (Number(pt.score) || 0) * 25.0));
        }
        return { isMulti: true, mon, dev, energyVals };
    }
    const mon = latestDopplerSnapshot;
    const stftVals = (mon && mon.ready && Array.isArray(mon.energy_db) && mon.energy_db.length >= 2)
        ? mon.energy_db.map(pt => Number(pt[1]) || 0)
        : [];
    const energyVals = stftVals.length > 0
        ? stftVals
        : motionHistory.map(entry => (entry.isDb ? entry.score : entry.score * 25.0));
    return { isMulti: false, mon, dev: latestFrame, energyVals };
}

function drawCurrent() {
    if (activeView !== 'overview') return;
    const width = canvas.width;
    const height = canvas.height;
    context.clearRect(0, 0, width, height);

    const { isMulti, mon, dev, energyVals, isPreviewOnly } = getInspectedDopplerBundle();
    const hasSignal = !isPreviewOnly && Boolean((mon && (mon.ready || (Array.isArray(mon.doppler_t) && mon.doppler_t.length > 0))) ||
        (dev && (dev.has_data || (Array.isArray(dev.chains) && dev.chains.length > 0))) ||
        energyVals.length > 0);

    // 1. Render secondary Energy dB Threshold Chart (#energy-line-chart)
    if (energyCanvas && energyContext) {
        if (energyVals.length > 0) {
            if (energyEmptyOverlay) energyEmptyOverlay.hidden = true;
            drawEnergyThresholdChartOn(energyContext, energyVals, energyCanvas.width, energyCanvas.height, 6.0);
        } else {
            energyContext.clearRect(0, 0, energyCanvas.width, energyCanvas.height);
            if (energyEmptyOverlay) energyEmptyOverlay.hidden = false;
        }
    }

    // 2. Render primary chart (#signal-chart): STFT Heatmap or Doppler Energy Line
    if (!hasSignal) {
        const emptyTitle = emptyOverlay.querySelector('strong');
        const emptyDesc = emptyOverlay.querySelector('small');
        if (isPreviewOnly) {
            if (emptyTitle) emptyTitle.textContent = ui('Thiết bị này chưa bật luồng thu CSI', 'CSI capture is off for this device');
            if (emptyDesc) emptyDesc.textContent = ui('Các thiết bị đang thu vẫn chạy bình thường. Bấm vào thiết bị đang thu trên Radar để xem lại tín hiệu.', 'Other devices are still capturing. Select an active device on the radar to view its signal.');
        } else {
            if (emptyTitle) emptyTitle.textContent = t('chart_empty_title');
            if (emptyDesc) emptyDesc.textContent = t('chart_empty_desc');
        }
        emptyOverlay.hidden = false;
        setLegend([]);
        return;
    }
    emptyOverlay.hidden = true;

    if (overviewChartMode === 'heatmap') {
        const calFrames = isMulti
            ? Number(dev?.motion_calibration_frames || 0)
            : Number(latestFrame?.motion_calibration_frames || 0);
        const snap = mon || { ready: false, end_t: 10, metrics: {} };
        drawDopplerHeatmapOn(context, snap, width, height, calFrames);
        const m = snap.metrics || {};
        const fsHz = Number(snap.doppler_fs_hz || 100);
        const rawTop = (Array.isArray(snap.freqs_hz) && snap.freqs_hz.length)
            ? Number(snap.freqs_hz[snap.freqs_hz.length - 1])
            : (fsHz >= 200 ? 109 : 45);
        const effCap = (Number(snap.max_frequency_hz) > 0) ? Math.min(rawTop, Number(snap.max_frequency_hz)) : rawTop;
        const fHi = effCap.toFixed(0);
        const fftSz = Number(snap.doppler_fft_size || (fsHz >= 200 ? 256 : 128));
        const energyShown = Number(m.energy_db ?? dev?.doppler_energy_db ?? 0);
        const f90Shown = Number(m.doppler_f90_hz ?? dev?.doppler_hz ?? 0);
        const velShown = Number(m.velocity_mps ?? dev?.doppler_velocity_mps ?? 0);
        setLegend([
            { name: `STFT ${fftSz}-pt @ ${fsHz}Hz (2.5–${fHi} Hz · f₉₀: ${f90Shown.toFixed(1)} Hz)`, color: '#f97316' },
            { name: `v(t): ${velShown.toFixed(2)} m/s · ${ui('Năng lượng:', 'Energy:')} ${energyShown.toFixed(1)} dB`, color: '#ffffff' }
        ]);
        return;
    }

    if (energyVals.length === 0) {
        drawLineChart([0, 0], '#00e5ff', width, height, 'Doppler (dB)', false, []);
    } else {
        drawLineChart(energyVals, '#00e5ff', width, height, 'Doppler (dB)', false, [{ value: 6.0, color: 'rgba(239,68,68,0.75)', label: ui('Ngưỡng', 'Threshold') }]);
    }
    const lastDb = energyVals.length ? Number(energyVals[energyVals.length - 1]) : 0;
    setLegend([
        { name: `${ui('Năng lượng Doppler:', 'Doppler energy:')} ${lastDb.toFixed(1)} dB`, color: lastDb >= 6.0 ? '#ef4444' : '#00e5ff' }
    ]);
}

function drawLineChartOn(targetCtx, values, color, width, height, label, overlay = false, references = [], fixedBounds = null, dashed = false) {
    if (!targetCtx || !values || values.length === 0) return;
    const ratio = Math.max(1, window.devicePixelRatio || 1);
    const left = 62 * ratio;
    const right = 16 * ratio;
    const top = 20 * ratio;
    const bottom = 34 * ratio;
    const plotWidth = width - left - right;
    const plotHeight = height - top - bottom;

    let min = fixedBounds ? fixedBounds.min : Math.min(...values);
    let max = fixedBounds ? fixedBounds.max : Math.max(...values);
    if (!fixedBounds) {
        if (!overlay && references.length) {
            references.forEach(ref => {
                if (Number.isFinite(ref.value)) {
                    min = Math.min(min, ref.value);
                    max = Math.max(max, ref.value);
                }
            });
        }
        if (min === max) {
            min -= 1;
            max += 1;
        }
        const range = (max - min) * 0.1 || 0.1;
        min -= range;
        max += range;
    }

    if (!overlay) {
        targetCtx.strokeStyle = 'rgba(129, 150, 181, 0.16)';
        targetCtx.lineWidth = 1 * ratio;
        for (let i = 0; i <= 4; ++i) {
            const y = top + (plotHeight * i) / 4;
            targetCtx.beginPath();
            targetCtx.moveTo(left, y);
            targetCtx.lineTo(width - right, y);
            targetCtx.stroke();
        }

        if (references && references.length) {
            references.forEach(ref => {
                if (Number.isFinite(ref.value) && ref.value >= min && ref.value <= max) {
                    const y = top + ((max - ref.value) / (max - min)) * plotHeight;
                    targetCtx.save();
                    targetCtx.strokeStyle = ref.color || 'rgba(255, 255, 255, 0.4)';
                    targetCtx.lineWidth = (ref.lineWidth || 1.8) * ratio;
                    if (ref.dashed !== false) {
                        targetCtx.setLineDash([8 * ratio, 6 * ratio]);
                    }
                    targetCtx.beginPath();
                    targetCtx.moveTo(left, y);
                    targetCtx.lineTo(width - right, y);
                    targetCtx.stroke();

                    if (ref.label) {
                        targetCtx.fillStyle = ref.color || '#fff';
                        targetCtx.font = `bold ${12 * ratio}px "DM Mono", monospace`;
                        targetCtx.textAlign = 'right';
                        targetCtx.textBaseline = 'bottom';
                        targetCtx.fillText(`${ref.label}: ${ref.value.toFixed(4)}`, width - right, y - 3 * ratio);
                    }
                    targetCtx.restore();
                }
            });
        }
    }

    targetCtx.save();
    targetCtx.strokeStyle = color;
    targetCtx.lineWidth = (dashed ? 2.0 : 2.4) * ratio;
    if (dashed) {
        targetCtx.setLineDash([6 * ratio, 4 * ratio]);
    }
    targetCtx.shadowColor = color;
    targetCtx.shadowBlur = dashed ? 0 : 6 * ratio;
    targetCtx.beginPath();
    values.forEach((value, index) => {
        const clamped = Math.max(min, Math.min(max, Number(value) || 0));
        const x = left + (values.length === 1 ? plotWidth / 2 : (index / (values.length - 1)) * plotWidth);
        const y = top + ((max - clamped) / (max - min)) * plotHeight;
        if (index === 0) targetCtx.moveTo(x, y);
        else targetCtx.lineTo(x, y);
    });
    targetCtx.stroke();
    targetCtx.restore();

    if (!overlay) {
        targetCtx.fillStyle = '#9cb0c9';
        targetCtx.font = `${12 * ratio}px "DM Mono", monospace`;
        targetCtx.textAlign = 'right';
        targetCtx.textBaseline = 'bottom';
        targetCtx.fillText(max.toPrecision(4), left - 8 * ratio, top + 10 * ratio);
        targetCtx.fillText(min.toPrecision(4), left - 8 * ratio, height - bottom);
    }
}

function drawLineChart(values, color, width, height, label, overlay = false, references = []) {
    drawLineChartOn(context, values, color, width, height, label, overlay, references, null, false);
}

function setLegend(items) {
    const legend = document.getElementById('chart-legend');
    legend.replaceChildren();
    items.forEach(item => {
        const entry = document.createElement('span');
        entry.className = 'legend-item';
        const swatch = document.createElement('span');
        swatch.className = 'legend-swatch';
        swatch.style.background = item.color;
        const text = document.createElement('span');
        text.textContent = item.name;
        entry.append(swatch, text);
        legend.append(entry);
    });
}

// ============================================================================
// CFR Capture Controller (ATH12K Hardware Capture & Background Daemon)
// ============================================================================
let cfrState = {
    running: false,
    capture_mode: 'multi', // 'single' | 'multi'
    max_multi_targets: MAX_MULTI_TARGETS_DEFAULT,
    targets: [],
    profile: 'demo',
    probe_interval_ms: 20,
    probe_protocol: 'mixed',
    record_raw: false,
    strict_80mhz: false,
    filter_mac: false,
    raw_bytes: 0,
    sha256: '',
    stimulus: { sent: 0, replies: 0, timeouts: 0, missed: 0, actual_hz: 0 },
    stimulus_available: false,
    target_mac: '',
    target_ip: '',
    iface: '',
    phy: 'phy00',
    hw: '',
    mac_dev: '',
    pid: -1,
    uptime_sec: 0,
    last_error: '',
    bandwidth: 0,
    requested_bandwidth: 0,
    bandwidth_fallback: false,
    latest_file: '',
    latest_file_size: 0,
    available_bandwidths: [0, 1, 2]
};

const cfrElements = {
    panel: document.getElementById('cfr-panel'),
    badge: document.getElementById('cfr-status-badge'),
    statusText: document.getElementById('cfr-status-text'),
    startBtn: document.getElementById('cfr-start-btn'),
    stopBtn: document.getElementById('cfr-stop-btn'),
    bandwidthSelect: document.getElementById('cfr-bandwidth-select'),
    bandwidthDisplay: document.getElementById('cfr-bandwidth-display'),
    bwHint: document.getElementById('cfr-bw-hint'),
    targetDisplay: document.getElementById('cfr-target-display'),
    ifaceDisplay: document.getElementById('cfr-iface-display'),
    chipsetDisplay: document.getElementById('cfr-chipset-display'),
    pidDisplay: document.getElementById('cfr-pid-display'),
    uptimeDisplay: document.getElementById('cfr-uptime-display'),
    stimulusDisplay: document.getElementById('cfr-stimulus-display'),
    errorBanner: document.getElementById('cfr-error-banner')
};

function formatUptime(seconds) {
    const s = Number(seconds) || 0;
    const mins = Math.floor(s / 60);
    const secs = s % 60;
    if (mins >= 60) {
        const hrs = Math.floor(mins / 60);
        const remMins = mins % 60;
        return `${String(hrs).padStart(2, '0')}:${String(remMins).padStart(2, '0')}:${String(secs).padStart(2, '0')}`;
    }
    return `${String(mins).padStart(2, '0')}:${String(secs).padStart(2, '0')}`;
}

const bwMap = { 0: '20 MHz', 1: '40 MHz', 2: '80 MHz', 3: '160 MHz', 4: '320 MHz' };

function updateAvailableBandwidths(targetClient, targetCard) {
    if (!cfrElements.bandwidthSelect) return;

    if (!targetClient && !targetCard && currentProberConfig) {
        if (Array.isArray(currentProberConfig.clients) && currentProberConfig.clients.length > 0) {
            if (currentProberConfig.target_ip && currentProberConfig.target_ip !== 'auto') {
                targetClient = currentProberConfig.clients.find(c => c.ip === currentProberConfig.target_ip || c.mac === currentProberConfig.target_ip);
            }
            if (!targetClient) targetClient = currentProberConfig.clients[0];
        }
        if (targetClient && Array.isArray(currentProberConfig.cards)) {
            targetCard = currentProberConfig.cards.find(c => c.iface === targetClient.iface);
        }
        if (!targetCard && Array.isArray(currentProberConfig.cards) && currentProberConfig.cards.length > 0) {
            targetCard = currentProberConfig.cards[0];
        }
    }

    let supported = [0];
    if (targetClient && Array.isArray(targetClient.supported_bandwidths) && targetClient.supported_bandwidths.length > 0) {
        supported = targetClient.supported_bandwidths;
    } else if (targetCard && Array.isArray(targetCard.supported_bandwidths) && targetCard.supported_bandwidths.length > 0) {
        supported = targetCard.supported_bandwidths;
    } else if (Array.isArray(cfrState.available_bandwidths) && cfrState.available_bandwidths.length > 0) {
        supported = cfrState.available_bandwidths;
    } else {
        const band = targetClient?.band || targetCard?.band || '';
        supported = (band === '2.4GHz') ? [0] : [0, 1, 2];
    }

    let currentVal = parseInt(cfrElements.bandwidthSelect.value, 10);
    if (isNaN(currentVal) || !supported.includes(currentVal)) {
        currentVal = supported[supported.length - 1] ?? 0;
        cfrElements.bandwidthSelect.value = String(currentVal);
        cfrState.bandwidth = currentVal;
    }

    // 1. Native select options: strictly clean text (e.g. "20 MHz", "40 MHz") without clutter
    Array.from(cfrElements.bandwidthSelect.options).forEach(opt => {
        const val = parseInt(opt.value, 10);
        const isSupported = supported.includes(val);
        opt.disabled = !isSupported;
        opt.textContent = bwMap[val] || (val + ' code');
    });

    // 2. Interactive Bandwidth Chips (CHỈ tác động nhóm #cfr-bw-chips, không chạm nút chuyển chế độ/tốc độ!)
    const chips = document.querySelectorAll('#cfr-bw-chips .cfr-bw-chip');
    chips.forEach(chip => {
        const val = parseInt(chip.dataset.bw, 10);
        const isSupported = supported.includes(val);
        const isSelected = (val === currentVal);

        chip.classList.toggle('unsupported', !isSupported);
        chip.classList.toggle('active', isSelected);
        chip.classList.toggle('capturing', isSelected && cfrState.running);
        chip.disabled = !isSupported || (cfrState.running && !isSelected);

        if (!isSupported) {
            chip.title = (currentLang === 'vi') ? 'Băng thông không được hỗ trợ bởi card hoặc thiết bị này' : 'Bandwidth not supported by card or client device';
        } else {
            chip.title = bwMap[val] || '';
        }
    });

    // 3. Available Bandwidths Hint Badge
    if (cfrElements.bwHint) {
        const availNames = supported.map(b => bwMap[b]).join(' · ');
        const textSpan = cfrElements.bwHint.querySelector('.bw-hint-text');
        if (textSpan) {
            textSpan.textContent = `${t('bw_available_prefix')}: ${availNames}`;
        } else {
            cfrElements.bwHint.textContent = `${t('bw_available_prefix')}: ${availNames}`;
        }
        cfrElements.bwHint.className = 'cfr-bw-hint' + (supported.length === 1 ? ' warning' : '');
    }

    if (cfrElements.bandwidthDisplay) {
        cfrElements.bandwidthDisplay.textContent = bwMap[currentVal] || '20 MHz';
    }
}

let uiLockNotice = { text: '', expiresAt: 0, timer: null };

function clearCfrLockNotice() {
    uiLockNotice.text = '';
    uiLockNotice.expiresAt = 0;
    if (uiLockNotice.timer) {
        clearTimeout(uiLockNotice.timer);
        uiLockNotice.timer = null;
    }
    const toast = document.getElementById('radar-lock-toast');
    if (toast) toast.hidden = true;
}

function showCfrLockNotice(msg, durationMs = 6000) {
    uiLockNotice.text = msg;
    uiLockNotice.expiresAt = performance.now() + durationMs;
    if (uiLockNotice.timer) clearTimeout(uiLockNotice.timer);

    if (cfrElements.errorBanner) {
        cfrElements.errorBanner.textContent = msg;
        cfrElements.errorBanner.hidden = false;
        cfrElements.errorBanner.classList.remove('is-notice-flash');
        void cfrElements.errorBanner.offsetWidth;
        cfrElements.errorBanner.classList.add('is-notice-flash');
    }
    const toast = document.getElementById('radar-lock-toast');
    if (toast) {
        toast.textContent = msg;
        toast.hidden = false;
    }

    uiLockNotice.timer = setTimeout(() => {
        if (performance.now() >= uiLockNotice.expiresAt) {
            clearCfrLockNotice();
            renderCfrUI();
        }
    }, durationMs + 30);
}

function renderCfrUI() {
    if (!cfrElements.badge) return;

    if (cfrState.running) {
        cfrElements.badge.className = 'badge-active';
        cfrElements.statusText.textContent = t('cfr_status_running');
        if (cfrElements.startBtn) cfrElements.startBtn.disabled = true;
        if (cfrElements.stopBtn) cfrElements.stopBtn.disabled = false;
    } else if (cfrState.last_error) {
        cfrElements.badge.className = 'badge-error';
        cfrElements.statusText.textContent = t('cfr_status_error');
        if (cfrElements.startBtn) cfrElements.startBtn.disabled = false;
        if (cfrElements.stopBtn) cfrElements.stopBtn.disabled = true;
        updateGestureVUI({ gesture_stage: 'IDLE', gesture_reason: 'not_capturing' });
    } else {
        cfrElements.badge.className = 'badge-idle';
        cfrElements.statusText.textContent = t('cfr_status_idle');
        if (cfrElements.startBtn) cfrElements.startBtn.disabled = false;
        if (cfrElements.stopBtn) cfrElements.stopBtn.disabled = true;
        updateGestureVUI({ gesture_stage: 'IDLE', gesture_reason: 'not_capturing' });
    }

    // Bandwidth display & select state
    const bwMap = { 0: '20 MHz', 1: '40 MHz', 2: '80 MHz', 3: '160 MHz', 4: '320 MHz' };
    if (cfrElements.bandwidthDisplay) {
        cfrElements.bandwidthDisplay.textContent = bwMap[cfrState.bandwidth] || (cfrState.bandwidth + ' code');
    }
    if (cfrElements.bandwidthSelect) {
        cfrElements.bandwidthSelect.disabled = cfrState.running;
        if (cfrState.running) {
            cfrElements.bandwidthSelect.value = String(cfrState.bandwidth);
        }
    }
    document.querySelectorAll('#cfr-bw-chips .cfr-bw-chip').forEach(chip => {
        const chipVal = parseInt(chip.dataset.bw, 10);
        const isSelected = (chipVal === cfrState.bandwidth);
        chip.classList.toggle('active', isSelected);
        chip.classList.toggle('capturing', isSelected && cfrState.running);
        if (cfrState.running) {
            chip.disabled = !isSelected;
        } else {
            chip.disabled = chip.classList.contains('unsupported');
        }
    });

    // Target display
    if (cfrElements.targetDisplay) {
        if (cfrState.running && cfrState.capture_mode === 'multi' && Array.isArray(cfrState.targets)) {
            const connectedTargets = cfrState.targets.filter(t => t.connected !== false);
            cfrElements.targetDisplay.textContent = connectedTargets.length > 0
                ? connectedTargets.map((t, i) => getDeviceDisplayName(t.mac, `TX${i + 1}`)).join(' · ')
                : t('unselected_device');
        } else if (cfrState.running && cfrState.target_mac) {
            const namePart = getDeviceDisplayName(cfrState.target_mac, cfrState.target_mac);
            const ipPart = cfrState.target_ip ? ` (${cfrState.target_ip})` : '';
            cfrElements.targetDisplay.textContent = `${namePart}${ipPart}`;
        } else if (cfrState.capture_mode === 'multi') {
            cfrElements.targetDisplay.textContent = selectedMultiTargets.length > 0
                ? selectedMultiTargets.map((t, i) => getDeviceDisplayName(t.mac, t.hostname || `TX${i + 1}`)).join(' · ')
                : `${ui('Chưa chọn thiết bị (bấm + trên Radar · max', 'No device selected (click + on the radar · max')} ${cfrState.max_multi_targets || MAX_MULTI_TARGETS_DEFAULT})`;
        } else {
            if (currentProberConfig.target_ip && currentProberConfig.target_ip !== 'auto') {
                const matched = Array.isArray(currentProberConfig.clients) ? currentProberConfig.clients.find(c => c.ip === currentProberConfig.target_ip) : null;
                if (matched) {
                    cfrElements.targetDisplay.textContent = `${getDeviceDisplayName(matched.mac, matched.hostname || matched.ip)} [${matched.mac}]`;
                } else {
                    cfrElements.targetDisplay.textContent = currentProberConfig.target_ip;
                }
            } else {
                cfrElements.targetDisplay.textContent = t('unselected_device');
            }
        }
    }

    if (cfrElements.ifaceDisplay) {
        if (Array.isArray(cfrState.radios) && cfrState.radios.length > 0) {
            cfrElements.ifaceDisplay.textContent = cfrState.radios.map(r => r.iface).filter(Boolean).join(' + ');
        } else {
            cfrElements.ifaceDisplay.textContent = cfrState.iface || (cfrState.running ? 'phy00.1-0' : '—');
        }
    }

    if (cfrElements.chipsetDisplay) {
        if (Array.isArray(cfrState.radios) && cfrState.radios.length > 1) {
            cfrElements.chipsetDisplay.textContent = cfrState.radios.map(r => `${r.hw} (${r.band})`).join(' + ');
        } else {
            cfrElements.chipsetDisplay.textContent = cfrState.hw ? `${cfrState.hw} (${cfrState.mac_dev || 'mac'})` : 'VNPT Gateway (Wi-Fi 7)';
        }
    }

    if (cfrElements.pidDisplay) {
        cfrElements.pidDisplay.textContent = cfrState.pid > 0 ? String(cfrState.pid) : '—';
    }

    if (cfrElements.uptimeDisplay) {
        cfrElements.uptimeDisplay.textContent = formatUptime(cfrState.uptime_sec);
    }

    document.querySelectorAll('#cfr-capture-mode-chips .cfr-bw-chip').forEach(btn => {
        btn.classList.remove('unsupported');
        btn.classList.toggle('active', btn.dataset.captureMode === cfrState.capture_mode);
        btn.disabled = cfrState.running;
        btn.title = cfrState.running
            ? (currentLang === 'vi' ? 'Dừng phiên thu hiện tại trước khi đổi sang Thu 1 / Đa thiết bị' : 'Stop capture before switching Single / Multi mode')
            : (btn.dataset.captureMode === 'multi' ? ui('Thu & XLTH đồng thời tối đa 10 thiết bị (2.4 GHz + 5 GHz)', 'Capture and process up to 10 devices (2.4 GHz and 5 GHz)') : ui('Thu & xử lý 1 thiết bị', 'Capture and process one device'));
    });
    document.querySelectorAll('#cfr-rate-chips .cfr-bw-chip').forEach(btn => {
        btn.classList.remove('unsupported');
        btn.disabled = false;
        const ms = parseInt(btn.dataset.ms, 10);
        btn.classList.toggle('active', ms === Number(cfrState.probe_interval_ms));
    });
    if (cfrElements.stimulusDisplay) {
        const st = cfrState.stimulus || {};
        const hz = Number(st.actual_hz || 0);
        const hzTxt = hz > 0 ? hz.toFixed(0) : (cfrState.running ? Math.round(1000 / Math.max(1, cfrState.probe_interval_ms)) : 0);
        cfrElements.stimulusDisplay.textContent = `${st.sent || 0} / ${st.replies || 0} / ${st.missed || 0} · ${hzTxt} Hz`;
    }

    if (cfrElements.errorBanner) {
        const bwMap = { 0: '20 MHz', 1: '40 MHz', 2: '80 MHz', 3: '160 MHz', 4: '320 MHz' };
        if (cfrState.last_error && !cfrState.running) {
            cfrElements.errorBanner.textContent = `${ui('[Lỗi]', '[Error]')} ${cfrState.last_error}`;
            cfrElements.errorBanner.hidden = false;
        } else if (uiLockNotice.text && performance.now() < uiLockNotice.expiresAt) {
            cfrElements.errorBanner.textContent = uiLockNotice.text;
            cfrElements.errorBanner.hidden = false;
        } else if (cfrState.running && cfrState.bandwidth_fallback) {
            const fbTargets = (cfrState.targets || []).filter(t => t.bandwidth_fallback);
            if (fbTargets.length > 0) {
                const details = fbTargets.map(t => {
                    const reqS = bwMap[t.requested_bandwidth] || `${t.requested_bandwidth}`;
                    const curS = bwMap[t.bandwidth] || `${t.bandwidth}`;
                    return `${t.mac} (${reqS} → ${curS})`;
                }).join(', ');
                const okTargets = (cfrState.targets || []).filter(t => !t.bandwidth_fallback && t.cfr_enabled);
                const okNote = okTargets.length > 0
                    ? `; ${ui('giữ nguyên:', 'unchanged:')} ${okTargets.map(t => `${t.mac} (${bwMap[t.bandwidth] || t.bandwidth})`).join(', ')}`
                    : '';
                cfrElements.errorBanner.textContent = `${ui('[Cảnh báo] Driver từ chối', '[Warning] Driver rejected the request')} (EINVAL): ${details}${okNote}. ${ui('Doppler & biểu đồ đã tự cắt subband 20 MHz.', 'Doppler and charts now use a 20 MHz subband.')}`;
            } else {
                const reqStr = bwMap[cfrState.requested_bandwidth] || `${cfrState.requested_bandwidth}`;
                const curStr = bwMap[cfrState.bandwidth] || `${cfrState.bandwidth}`;
                cfrElements.errorBanner.textContent = `${ui('[Cảnh báo] Driver từ chối', '[Warning] Driver rejected')} ${reqStr} (EINVAL) ${ui('và tự hạ xuống', 'and switched to')} ${curStr}; ${ui('Doppler & biểu đồ đã tự cắt subband.', 'Doppler and charts now use a subband.')}`;
            }
            cfrElements.errorBanner.hidden = false;
        } else {
            cfrElements.errorBanner.hidden = true;
        }
    }

    // Đồng bộ khối Cấu hình thu CSI của Model V6
    updateV6UIControls(v6State.running);
    if (domElements.v6SyncedTarget) {
        const displayMac = cfrState.target_mac || cfrState.targetMac;
        const displayIp = cfrState.target_ip || cfrState.targetIp;
        if (displayMac) {
            domElements.v6SyncedTarget.textContent = `${displayIp ? displayIp + ' · ' : ''}${displayMac}`;
        }
    }
}

function getDisconnectedMultiTargetMacs(targets, captureMode) {
    if (!cfrState.running || captureMode !== 'multi' || !Array.isArray(targets)) return new Set();
    return new Set(
        targets
            .filter(target => target.connected === false && target.mac)
            .map(target => target.mac.toLowerCase())
    );
}

function getVisibleProberClients(clients) {
    return Array.isArray(clients) ? clients : [];
}

function pruneDisconnectedMultiTargets(disconnectedMacs) {
    if (disconnectedMacs.size === 0) return false;

    const previousSelectedCount = selectedMultiTargets.length;
    selectedMultiTargets = selectedMultiTargets.filter(
        target => !disconnectedMacs.has((target.mac || '').toLowerCase())
    );

    let previousSummaryCount = 0;
    if (multiSummaryData && Array.isArray(multiSummaryData.devices)) {
        previousSummaryCount = multiSummaryData.devices.length;
        multiSummaryData.devices = multiSummaryData.devices.filter(
            device => !disconnectedMacs.has((device.mac_key || device.mac || '').toLowerCase())
        );
    }

    const removed = previousSelectedCount !== selectedMultiTargets.length ||
        previousSummaryCount !== (multiSummaryData?.devices?.length || 0);
    if (removed && disconnectedMacs.has((focusedMultiMac || '').toLowerCase())) {
        focusedMultiMac = selectedMultiTargets[0]?.mac || multiSummaryData?.devices?.[0]?.mac || '';
    }
    return removed;
}

async function fetchCfrStatus() {
    try {
        const res = await fetch('/api/cfr');
        if (!res.ok) return;
        const data = await res.json();
        const prevRunning = cfrState.running;
        cfrState.running = Boolean(data.running);
        if (data.max_multi_targets) cfrState.max_multi_targets = Number(data.max_multi_targets);
        if (cfrState.running && data.capture_mode) {
            cfrState.capture_mode = data.capture_mode;
        }
        if (Array.isArray(data.targets)) {
            cfrState.targets = data.targets;
            const targetMode = data.capture_mode || cfrState.capture_mode;
            const disconnectedMacs = getDisconnectedMultiTargetMacs(data.targets, targetMode);
            const removedDisconnectedTarget = pruneDisconnectedMultiTargets(disconnectedMacs);
            if (removedDisconnectedTarget) {
                updateMultiTxWorkspaceDOM(multiSummaryData);
                if (currentProberConfig) renderProberUI(currentProberConfig, true);
            }
            if (cfrState.running && cfrState.capture_mode === 'multi' && data.targets.length > 0) {
                selectedMultiTargets = data.targets.filter(t => t.connected !== false).map(t => {
                    const matchedCli = (currentProberConfig.clients || []).find(c => c.mac && c.mac.toUpperCase() === t.mac.toUpperCase());
                    const resolvedIface = t.iface || matchedCli?.iface || data.iface || '';
                    return {
                        mac: t.mac,
                        ip: t.ip || '',
                        iface: resolvedIface,
                        band: inferBandFromClientOrIface(t.band || matchedCli?.band || '', resolvedIface),
                        bandwidth: Number(t.bandwidth) || 0,
                        hostname: matchedCli?.hostname || ''
                    };
                });
                if (!focusedMultiMac || !selectedMultiTargets.some(s => s.mac.toUpperCase() === focusedMultiMac.toUpperCase())) {
                    focusedMultiMac = selectedMultiTargets[0]?.mac || '';
                }
            }
        }
        cfrState.profile = 'demo';
        if (cfrState.running && data.probe_interval_ms) cfrState.probe_interval_ms = Number(data.probe_interval_ms);
        cfrState.record_raw = false;
        cfrState.raw_bytes = Number(data.raw_bytes) || 0;
        cfrState.sha256 = data.sha256 || '';
        cfrState.stimulus = data.stimulus || cfrState.stimulus;
        cfrState.stimulus_available = Boolean(data.stimulus_available);
        cfrState.target_mac = data.target_mac || '';
        cfrState.target_ip = data.target_ip || '';
        cfrState.iface = data.iface || '';
        cfrState.radios = Array.isArray(data.radios) ? data.radios : [];
        cfrState.phy = data.phy || 'phy00';
        cfrState.hw = data.hw || '';
        cfrState.mac_dev = data.mac_dev || '';
        cfrState.pid = Number(data.pid) || -1;
        cfrState.uptime_sec = Number(data.uptime_sec) || 0;
        cfrState.last_error = data.last_error || '';
        cfrState.requested_bandwidth = Number(data.requested_bandwidth ?? data.bandwidth) || 0;
        cfrState.bandwidth_fallback = Boolean(data.bandwidth_fallback);
        if (cfrState.running) {
            cfrState.bandwidth = Number(data.bandwidth) || 0;
        } else if (cfrElements.bandwidthSelect) {
            const userBw = parseInt(cfrElements.bandwidthSelect.value, 10);
            if (!isNaN(userBw)) {
                cfrState.bandwidth = userBw;
            }
        }
        cfrState.latest_file = data.latest_file || '';
        cfrState.latest_file_size = Number(data.latest_file_size) || 0;
        if (Array.isArray(data.available_bandwidths)) {
            cfrState.available_bandwidths = data.available_bandwidths;
            updateAvailableBandwidths();
        }

        syncMultiWorkspaceVisibility();
        renderCfrUI();
        renderRadarTopology();
        updateInspectorHeaderUI();

        if (prevRunning !== cfrState.running) {
            if (!cfrState.running) {
                latestFrame = null;
                frameRate = 0;
                receiveTimes = [];
                motionHistory = [];
                multiSummaryData = null;
                multiDopplerMap = {};
                multiMotionHistory = {};
                setStatus('waiting', cfrState.last_error || t('caption_waiting_csi'));
                updateMultiTxWorkspaceDOM(null);
                scheduleRender();
            } else {
                connectStream(true);
            }
            if (currentProberConfig.cards) {
                renderCardsTables(currentProberConfig.cards, currentProberConfig.clients, currentProberConfig.target_ip);
            }
        }
    } catch (e) {
        console.warn('Failed to fetch CFR status:', e);
    }
}

let captureStartedAt = 0;
let autoWakeAttempts = 0;

async function startCfrCapture(target = null) {
    if (cfrElements.startBtn) cfrElements.startBtn.disabled = true;

    // Đảm bảo thông tin mạng & danh sách trạm đã được nạp ít nhất 1 lần
    if (!currentProberConfig || !Array.isArray(currentProberConfig.clients) || currentProberConfig.clients.length === 0) {
        try {
            await loadProberStatus(false);
        } catch (_) {}
    }

    const isMultiMode = (cfrState.capture_mode === 'multi' && !target);
    let mac = '';
    let ip = '';
    let iface = '';
    let targetsPayload = [];

    if (isMultiMode) {
        const maxT = cfrState.max_multi_targets || MAX_MULTI_TARGETS_DEFAULT;
        if (!selectedMultiTargets || selectedMultiTargets.length === 0) {
            if (cfrElements.errorBanner) {
                cfrElements.errorBanner.textContent = `${ui('Vui lòng chọn', 'Select')} 1–${maxT} ${ui('thiết bị trên 2.4 GHz và/hoặc 5 GHz ở danh sách bên dưới.', 'devices on 2.4 GHz or 5 GHz from the list below.')}`;
                cfrElements.errorBanner.hidden = false;
            }
            if (proberElements.selectionBadge) {
                proberElements.selectionBadge.classList.add('pulse-warning');
                setTimeout(() => proberElements.selectionBadge && proberElements.selectionBadge.classList.remove('pulse-warning'), 2500);
            }
            const panel = document.getElementById('prober-panel');
            if (panel) panel.scrollIntoView({ behavior: 'smooth', block: 'center' });
            if (cfrElements.startBtn) cfrElements.startBtn.disabled = false;
            return;
        }
        const defaultBw = cfrElements.bandwidthSelect ? (parseInt(cfrElements.bandwidthSelect.value, 10) || 0) : 0;
        targetsPayload = selectedMultiTargets.slice(0, maxT).map(t => ({
            mac: t.mac,
            ip: t.ip || '',
            iface: t.iface || '',
            bandwidth: (t.bandwidth !== undefined && t.bandwidth >= 0) ? t.bandwidth : defaultBw
        }));
        mac = targetsPayload[0].mac;
        ip = targetsPayload[0].ip;
        iface = selectedMultiTargets[0].iface || '';
        focusedMultiMac = mac;
    } else {
        if (target && target.mac) {
            mac = target.mac;
            ip = target.ip || '';
            iface = target.iface || '';
        } else if (currentProberConfig.target_ip && currentProberConfig.target_ip !== 'auto') {
            const matched = Array.isArray(currentProberConfig.clients) ? currentProberConfig.clients.find(c => c.ip === currentProberConfig.target_ip || (c.mac && c.mac.toUpperCase() === currentProberConfig.target_ip.toUpperCase())) : null;
            if (matched) {
                mac = matched.mac;
                ip = matched.ip;
                iface = matched.iface;
            } else {
                ip = currentProberConfig.target_ip;
            }
        } else if (v6State.mac) {
            mac = v6State.mac;
            ip = v6State.ip;
        }

        if (!mac) {
            if (cfrElements.errorBanner) {
                cfrElements.errorBanner.textContent = t('prompt_select_device');
                cfrElements.errorBanner.hidden = false;
            }
            if (proberElements.selectionBadge) {
                proberElements.selectionBadge.classList.add('pulse-warning');
                setTimeout(() => proberElements.selectionBadge && proberElements.selectionBadge.classList.remove('pulse-warning'), 2500);
            }
            const panel = document.getElementById('prober-panel');
            if (panel) {
                panel.scrollIntoView({ behavior: 'smooth', block: 'center' });
            }
            if (cfrElements.startBtn) cfrElements.startBtn.disabled = false;
            return;
        }
    }

    // Kích hoạt chế độ master capture và đồng bộ sang Model V6
    v6State.masterActive = true;
    v6State.mac = mac;
    v6State.ip = ip;
    syncTargetDeviceToV6(mac, ip);

    let bandwidth = 0;
    if (target && target.bandwidth !== undefined) {
        bandwidth = target.bandwidth;
    } else if (cfrElements.bandwidthSelect) {
        bandwidth = parseInt(cfrElements.bandwidthSelect.value, 10) || 0;
    }
    const profile = 'demo';
    const probeIntervalMs = Number(cfrState.probe_interval_ms) || (isMultiMode ? 20 : 3);
    const cfrPeriod = (probeIntervalMs < 10) ? 0 : (isMultiMode ? (Number(cfrState.probe_interval_ms) || 20) : 10);
    const probeProtocol = (probeIntervalMs < 10) ? 'icmp' : 'mixed';
    const recordRaw = false;
    const autoProbe = true;

    try {
        const reqBody = {
            action: 'start',
            capture_mode: isMultiMode ? 'multi' : 'single',
            profile: profile,
            mac: mac,
            ip: ip,
            iface: iface,
            bandwidth: bandwidth,
            period: cfrPeriod,
            probe_interval_ms: probeIntervalMs,
            probe_protocol: probeProtocol,
            record_raw: recordRaw,
            strict_80mhz: false,
            filter_mac: isMultiMode || (probeIntervalMs < 10),
            auto_probe: autoProbe
        };
        if (isMultiMode && targetsPayload.length > 0) {
            reqBody.targets = targetsPayload;
        }
        const res = await fetch('/api/cfr', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify(reqBody)
        });
        const data = await res.json();
        if (res.ok && data.status === 'ok') {
            cfrState.running = true;
            cfrState.capture_mode = data.capture_mode || (isMultiMode ? 'multi' : 'single');
            if (Array.isArray(data.targets)) cfrState.targets = data.targets;
            multiSummaryData = null;
            multiDopplerMap = {};
            multiMotionHistory = {};
            v6State.running = true;
            updateV6UIControls(true);
            captureStartedAt = performance.now();
            autoWakeAttempts = 0;
            cfrState.target_mac = data.target_mac || mac;
            cfrState.target_ip = data.target_ip || ip;
            cfrState.targetMac = cfrState.target_mac;
            cfrState.targetIp = cfrState.target_ip;
            if (!isMultiMode && currentProberConfig) {
                currentProberConfig.target_ip = cfrState.target_ip || cfrState.target_mac || ip || mac;
            }
            clearCfrLockNotice();
            cfrState.iface = data.iface || iface;
            cfrState.radios = Array.isArray(data.radios) ? data.radios : [];
            cfrState.hw = data.hw || '';
            cfrState.pid = data.pid || -1;
            cfrState.uptime_sec = 0;
            cfrState.raw_bytes = Number(data.raw_bytes) || 0;
            cfrState.sha256 = data.sha256 || '';
            cfrState.stimulus = data.stimulus || { sent: 0, replies: 0, timeouts: 0, missed: 0, actual_hz: 0 };
            cfrState.stimulus_available = Boolean(data.stimulus_available);
            cfrState.last_error = '';
            cfrState.bandwidth = Number(data.bandwidth) || bandwidth;
            cfrState.latest_file = data.latest_file || '';
            cfrState.latest_file_size = Number(data.latest_file_size) || 0;
            syncMultiWorkspaceVisibility();
            renderCfrUI();
            connectStream(true);
            if (autoProbe) loadProberStatus();
        } else {
            cfrState.last_error = data.error || data.message || ui('Lỗi khởi chạy capture', 'Could not start capture');
            renderCfrUI();
        }
    } catch (err) {
        cfrState.last_error = String(err.message || err);
        renderCfrUI();
    } finally {
        if (cfrElements.startBtn) cfrElements.startBtn.disabled = cfrState.running;
        if (currentProberConfig.cards) {
            renderCardsTables(currentProberConfig.cards, currentProberConfig.clients, currentProberConfig.target_ip);
        }
    }
}

async function stopCfrCapture(clearMaster = true) {
    if (clearMaster) {
        v6State.masterActive = false;
    }
    const prevSingleMac = cfrState.target_mac || cfrState.targetMac || '';
    const prevSingleIp = cfrState.target_ip || cfrState.targetIp || '';
    const wasMulti = (cfrState.capture_mode === 'multi');
    inspectedPreviewMac = '';
    clearCfrLockNotice();
    if (cfrElements.stopBtn) cfrElements.stopBtn.disabled = true;
    try {
        const res = await fetch('/api/cfr', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ action: 'stop' })
        });
        const data = await res.json();
        if (res.ok) {
            cfrState.running = false;
            cfrState.targets = [];
            multiSummaryData = null;
            multiDopplerMap = {};
            multiMotionHistory = {};
            v6State.running = false;
            updateV6UIControls(false);
            renderV({ state: 'READY', stroke_progress: 0, stroke_fraction: 0, score: 0, label: 0 });
            cfrState.uptime_sec = 0;
            latestFrame = null;
            frameRate = 0;
            receiveTimes = [];
            motionHistory = [];
            setStatus('waiting', t('caption_waiting_csi'));
            updateMultiTxWorkspaceDOM(null);
            scheduleRender();
            await fetchCfrStatus();
            await loadProberStatus(true);
            // Giữ nguyên thiết bị vừa thu thay vì bị /api/prober ghi đè hoặc mất lựa chọn sau khi Dừng thu
            if (!wasMulti && prevSingleMac) {
                const clients = Array.isArray(currentProberConfig?.clients) ? currentProberConfig.clients : [];
                const stillOnline = clients.find(c => c.mac && c.mac.toLowerCase() === prevSingleMac.toLowerCase());
                if (stillOnline) {
                    cfrState.targetMac = stillOnline.mac;
                    cfrState.targetIp = stillOnline.ip || prevSingleIp;
                    if (currentProberConfig) {
                        currentProberConfig.target_ip = stillOnline.ip || stillOnline.mac;
                    }
                    saveProberConfig();
                }
            }
            renderCfrUI();
            currentProberConfig.enabled = false;
            renderProberUI(currentProberConfig, true);
            renderRadarTopology();
            updateInspectorHeaderUI();
        }
    } catch (err) {
        console.warn('Failed to stop CFR capture:', err);
    } finally {
        if (cfrElements.stopBtn) cfrElements.stopBtn.disabled = !cfrState.running;
        if (cfrElements.startBtn) cfrElements.startBtn.disabled = cfrState.running;
        if (currentProberConfig.cards) {
            renderCardsTables(currentProberConfig.cards, currentProberConfig.clients, currentProberConfig.target_ip);
        }
    }
}

// ============================================================================
// Active Prober Controller (Grouped by Wi-Fi Card)
// ============================================================================
const proberElements = {
    selectionBadge: document.getElementById('prober-selection-badge'),
    quickAutoBtn: document.getElementById('quick-auto-btn'),
    refreshBtn: document.getElementById('prober-refresh-btn'),
    cardsContainer: document.getElementById('prober-cards-container')
};

// currentProberConfig is initialized at the top of file

function getSignalClass(snrStr, signalStr) {
    let snr = -1;
    if (snrStr && snrStr !== '—') {
        snr = parseInt(snrStr, 10);
    }
    if (snr >= 30) return '';
    if (snr >= 15) return 'fair';
    if (snr >= 0) return 'poor';
    if (signalStr && signalStr.includes('dBm')) {
        const dbm = parseInt(signalStr, 10);
        if (dbm >= -65) return '';
        if (dbm >= -80) return 'fair';
        return 'poor';
    }
    return '';
}

function renderProberUI(data, isFullRender = true) {
    if (!data) return;
    const visibleClients = getVisibleProberClients(data.clients);

    // Update selection summary badge (với nút × gỡ nhanh từng TX ở multi mode)
    if (cfrState.capture_mode === 'multi') {
        const maxT = cfrState.max_multi_targets || MAX_MULTI_TARGETS_DEFAULT;
        if (proberElements.selectionBadge) {
            if (selectedMultiTargets.length === 0) {
                proberElements.selectionBadge.textContent = `${ui('Đa thiết bị (2.4 GHz + 5 GHz): Chưa chọn', 'Multi-device (2.4 GHz + 5 GHz) · None selected')} (0/${maxT})`;
                proberElements.selectionBadge.classList.remove('selected');
            } else {
                const bandCounts = {};
                selectedMultiTargets.forEach(t => {
                    const b = inferBandFromClientOrIface(t.band, t.iface) || 'Wi-Fi';
                    bandCounts[b] = (bandCounts[b] || 0) + 1;
                });
                const bandSummary = Object.entries(bandCounts).map(([b, cnt]) => `${b}: ${cnt}`).join(' · ');
                proberElements.selectionBadge.classList.add('selected');
                proberElements.selectionBadge.replaceChildren();
                const prefix = document.createElement('span');
                prefix.textContent = `${ui('Đã chọn', 'Selected')} ${selectedMultiTargets.length}/${maxT} TX (${bandSummary}):`;
                proberElements.selectionBadge.appendChild(prefix);
                selectedMultiTargets.forEach((t, idx) => {
                    const pill = document.createElement('span');
                    pill.className = 'sel-tx-pill';
                    const bTag = inferBandFromClientOrIface(t.band, t.iface);
                    const lbl = document.createElement('span');
                    lbl.textContent = `${getDeviceShortTag(t.mac, `TX${idx + 1}`)}${bTag ? ` [${bTag}]` : ''}: ${getDeviceDisplayName(t.mac, t.hostname || t.mac)}`;
                    pill.appendChild(lbl);
                    if (!cfrState.running) {
                        const rmBtn = document.createElement('button');
                        rmBtn.type = 'button';
                        rmBtn.className = 'sel-tx-remove';
                        rmBtn.title = `${ui('Bỏ chọn', 'Deselect')} ${t.hostname || t.mac}`;
                        rmBtn.textContent = '×';
                        rmBtn.addEventListener('click', ev => {
                            ev.stopPropagation();
                            if (cfrState.running) return;
                            const removeIdx = selectedMultiTargets.findIndex(x => x.mac.toUpperCase() === t.mac.toUpperCase());
                            if (removeIdx >= 0) {
                                selectedMultiTargets.splice(removeIdx, 1);
                                focusedMultiMac = selectedMultiTargets.length > 0 ? selectedMultiTargets[0].mac : '';
                                currentProberConfig.target_ip = selectedMultiTargets.length > 0
                                    ? (selectedMultiTargets[0].ip || selectedMultiTargets[0].mac)
                                    : '';
                                updateMultiTxWorkspaceDOM(multiSummaryData);
                                renderProberUI(currentProberConfig, true);
                                renderCfrUI();
                                saveProberConfig();
                            }
                        });
                        pill.appendChild(rmBtn);
                    }
                    proberElements.selectionBadge.appendChild(pill);
                });
            }
        }
    } else {
        const targetIp = (data.target_ip && data.target_ip !== 'auto') ? data.target_ip : '';
        if (!targetIp) {
            if (proberElements.selectionBadge) {
                proberElements.selectionBadge.textContent = t('unselected_device');
                proberElements.selectionBadge.classList.remove('selected');
            }
        } else {
            const matchedClient = visibleClients.find(c => c.ip === targetIp || (c.mac && c.mac.toUpperCase() === targetIp.toUpperCase()));
            if (proberElements.selectionBadge) {
                proberElements.selectionBadge.classList.add('selected');
                if (matchedClient) {
                    const rssiPart = (matchedClient.signal_dbm && matchedClient.signal_dbm !== '—') ? ` · RSSI: ${matchedClient.signal_dbm}` : '';
                    proberElements.selectionBadge.textContent = `${t('selecting_device')}${matchedClient.hostname || matchedClient.ip} (${matchedClient.ip || matchedClient.mac})${rssiPart}`;
                } else {
                    proberElements.selectionBadge.textContent = `${t('selecting_device')}${targetIp}`;
                }
            }
        }
    }

    const activeSingleIp = (data.target_ip && data.target_ip !== 'auto') ? data.target_ip : '';
    populateGestureDeviceSelect(visibleClients, activeSingleIp);

    if (isFullRender) {
        renderCardsTables(data.cards, visibleClients, activeSingleIp);
    }
    renderRadarTopology();
    updateInspectorHeaderUI();

    let activeClient = null;
    let activeCard = null;
    if (visibleClients.length > 0) {
        if (cfrState.capture_mode === 'multi' && selectedMultiTargets.length > 0) {
            const fmac = focusedMultiMac || selectedMultiTargets[0].mac;
            activeClient = visibleClients.find(c => c.mac && c.mac.toUpperCase() === fmac.toUpperCase()) || visibleClients[0];
        } else if (activeSingleIp) {
            activeClient = visibleClients.find(c => c.ip === activeSingleIp || (c.mac && c.mac.toUpperCase() === activeSingleIp.toUpperCase()));
        }
    }
    if (activeClient && Array.isArray(data.cards)) {
        activeCard = data.cards.find(c => c.iface === activeClient.iface);
    }
    if (!activeCard && Array.isArray(data.cards) && data.cards.length > 0) {
        activeCard = data.cards[0];
    }
    updateAvailableBandwidths(activeClient, activeCard);
}

function renderCardsTables(cards, clients, currentTargetIp) {
    if (!proberElements.cardsContainer) return;
    if (!currentTargetIp && currentProberConfig) {
        currentTargetIp = currentProberConfig.target_ip;
    }
    clients = getVisibleProberClients(clients);

    // Group clients by interface name
    const clientsByCard = new Map();
    if (Array.isArray(clients)) {
        clients.forEach(c => {
            const iface = c.iface || 'br-lan';
            if (!clientsByCard.has(iface)) clientsByCard.set(iface, []);
            clientsByCard.get(iface).push(c);
        });
    }

    // Determine list of cards to render
    let cardList = Array.isArray(cards) ? [...cards] : [];
    if (cardList.length === 0) {
        // Fallback: build card list from clients
        clientsByCard.forEach((clientList, iface) => {
            cardList.push({
                iface,
                ssid: clientList[0]?.ssid || 'Wi-Fi Network',
                band: clientList[0]?.band || (iface.includes('.0-') ? '5GHz' : (iface.includes('.1-') ? '2.4GHz' : 'Wi-Fi')),
                station_count: clientList.length
            });
        });
    }

    // Also include any client interfaces not explicitly in cards
    clientsByCard.forEach((clientList, iface) => {
        if (!cardList.some(c => c.iface === iface)) {
            cardList.push({
                iface,
                ssid: clientList[0]?.ssid || 'Other Network',
                band: clientList[0]?.band || 'LAN',
                station_count: clientList.length
            });
        }
    });

    if (cardList.length === 0) {
        proberElements.cardsContainer.innerHTML = `<div class="empty-client-notice">${t('no_wifi_clients')}</div>`;
        return;
    }

    proberElements.cardsContainer.replaceChildren();

    cardList.forEach(card => {
        const cardStations = clientsByCard.get(card.iface) || [];
        const panel = document.createElement('div');
        panel.className = 'wifi-card-panel';

        // Card Header
        const header = document.createElement('div');
        header.className = 'wifi-card-header';

        const left = document.createElement('div');
        left.className = 'wifi-card-info-left';

        const radioSvg = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
        radioSvg.setAttribute('class', 'card-radio-svg');
        radioSvg.setAttribute('viewBox', '0 0 24 24');
        radioSvg.setAttribute('width', '13');
        radioSvg.setAttribute('height', '13');
        radioSvg.setAttribute('fill', 'none');
        radioSvg.setAttribute('stroke', 'currentColor');
        radioSvg.setAttribute('stroke-width', '2');
        radioSvg.setAttribute('stroke-linecap', 'round');
        radioSvg.setAttribute('stroke-linejoin', 'round');
        radioSvg.innerHTML = '<path d="M5 12.55a11 11 0 0 1 14.08 0"></path><path d="M1.42 9a16 16 0 0 1 21.16 0"></path><path d="M8.53 16.11a6 6 0 0 1 6.95 0"></path><line x1="12" y1="20" x2="12.01" y2="20"></line>';

        const devBadge = document.createElement('span');
        devBadge.className = 'card-dev-badge';
        devBadge.textContent = card.iface;

        const bandTag = document.createElement('span');
        if (card.band === '6GHz') {
            bandTag.className = 'band-tag-6g';
            bandTag.textContent = '6 GHz';
        } else if (card.band === '5GHz') {
            bandTag.className = 'band-tag-5g';
            bandTag.textContent = '5 GHz';
        } else if (card.band === '2.4GHz') {
            bandTag.className = 'band-tag-2g';
            bandTag.textContent = '2.4 GHz';
        } else {
            bandTag.className = 'band-tag-generic';
            bandTag.textContent = card.band || 'Wi-Fi';
        }

        const ssidBadge = document.createElement('span');
        ssidBadge.className = 'card-ssid-badge';
        ssidBadge.textContent = card.ssid ? `SSID: ${card.ssid}` : 'SSID: —';

        const widthBadge = document.createElement('span');
        widthBadge.className = 'card-bw-badge';
        widthBadge.textContent = card.width_str || (card.band === '2.4GHz' ? '20 MHz' : '80 MHz');

        left.append(radioSvg, devBadge, bandTag, ssidBadge, widthBadge);

        const right = document.createElement('div');
        right.className = 'wifi-card-info-right';

        const countBadge = document.createElement('span');
        countBadge.className = cardStations.length > 0 ? 'card-count-badge has-stations' : 'card-count-badge';
        countBadge.textContent = `${cardStations.length} ${t('devices_count')}`;
        right.appendChild(countBadge);

        let bestCardRssi = -999;
        cardStations.forEach(c => {
            if (c.signal_dbm && c.signal_dbm !== '—') {
                const m = c.signal_dbm.match(/-?\d+/);
                if (m) {
                    const v = parseInt(m[0], 10);
                    if (v > bestCardRssi) bestCardRssi = v;
                }
            }
        });
        if (bestCardRssi > -900) {
            const cardRssiBadge = document.createElement('span');
            cardRssiBadge.className = 'card-rssi-summary-badge';
            cardRssiBadge.title = currentLang === 'vi' ? 'Cường độ RSSI mạnh nhất trên card này' : 'Strongest RSSI on this card';
            cardRssiBadge.innerHTML = `<span class="card-rssi-dot"></span>RSSI max: <strong>${bestCardRssi} dBm</strong>`;
            right.appendChild(cardRssiBadge);
        }

        const isMultiMode = (cfrState.capture_mode === 'multi');
        const isLockedInMulti = false;

        header.append(left, right);
        panel.appendChild(header);

        // Card Table
        const tableWrap = document.createElement('div');
        tableWrap.className = 'wifi-station-table-wrap';

        const table = document.createElement('table');
        table.className = 'wifi-station-table';

        const thead = document.createElement('thead');
        thead.innerHTML = `
            <tr>
                <th style="width: 44px; text-align: center;">${t('col_select')}</th>
                <th>${t('col_device')}</th>
                <th>${t('col_ip')}</th>
                <th>${t('col_mac')}</th>
                <th>${t('col_signal')}</th>
                <th>${t('col_bitrate')}</th>
                <th style="text-align: center;">${t('col_activity')}</th>
            </tr>
        `;
        table.appendChild(thead);

        const tbody = document.createElement('tbody');

        if (cardStations.length === 0) {
            const emptyTr = document.createElement('tr');
            emptyTr.className = 'card-empty-row';
            emptyTr.innerHTML = `<td colspan="7" class="card-empty-cell">${t('no_card_stations')}</td>`;
            tbody.appendChild(emptyTr);
        } else {
            cardStations.forEach(c => {
                const tr = document.createElement('tr');
                tr.className = 'wifi-station-row';
                const clientTarget = c.ip || c.mac;

                const isCapturingThis = cfrState.running && (
                    (cfrState.target_mac && c.mac && cfrState.target_mac.toUpperCase() === c.mac.toUpperCase()) ||
                    (cfrState.target_ip && c.ip && cfrState.target_ip === c.ip) ||
                    (Array.isArray(cfrState.targets) && cfrState.targets.some(t => t.mac && c.mac && t.mac.toUpperCase() === c.mac.toUpperCase() && t.cfr_enabled !== false))
                );

                const multiIdx = isMultiMode
                    ? selectedMultiTargets.findIndex(t => t.mac && c.mac && t.mac.toUpperCase() === c.mac.toUpperCase())
                    : -1;
                const isSelected = isMultiMode
                    ? (multiIdx >= 0)
                    : Boolean(currentTargetIp && currentTargetIp !== 'auto' && (currentTargetIp === c.ip || currentTargetIp === c.mac));

                if (isSelected) tr.classList.add('selected-row');

                // 1. Selector input cell (radio ở single mode; checkbox đa chọn tối đa MAX_MULTI_TARGETS trên 2.4 GHz + 5 GHz ở multi mode)
                const tdSelect = document.createElement('td');
                tdSelect.style.textAlign = 'center';
                const input = document.createElement('input');
                input.type = isMultiMode ? 'checkbox' : 'radio';
                if (!isMultiMode) input.name = 'target-device-radio';
                input.checked = isSelected;
                input.disabled = isLockedInMulti || cfrState.running;

                const toggleSelection = () => {
                    if (isLockedInMulti) return;
                    if (cfrState.running) {
                        showCfrLockNotice(ui('Đang thu CSI cho thiết bị hiện tại. Hãy nhấn [Dừng thu] trước khi chuyển hoặc bỏ chọn thiết bị.', 'Stop CSI capture before switching or deselecting a device.'));
                        input.checked = isSelected;
                        return;
                    }
                    if (isMultiMode) {
                        if (!c.mac) return;
                        const maxT = cfrState.max_multi_targets || MAX_MULTI_TARGETS_DEFAULT;
                        const existIdx = selectedMultiTargets.findIndex(t => t.mac.toUpperCase() === c.mac.toUpperCase());
                        if (existIdx >= 0) {
                            selectedMultiTargets.splice(existIdx, 1);
                            input.checked = false;
                            tr.classList.remove('selected-row');
                        } else {
                            if (selectedMultiTargets.length >= maxT) {
                                if (cfrElements.errorBanner) {
                                    cfrElements.errorBanner.textContent = `${ui('Chế độ đa thiết bị hỗ trợ chọn tối đa', 'Select up to')} ${maxT} ${ui('thiết bị (tổng 2.4 GHz + 5 GHz). Bỏ chọn 1 thiết bị trước khi thêm.', 'devices across both bands. Deselect one before adding another.')}`;
                                    cfrElements.errorBanner.hidden = false;
                                }
                                input.checked = false;
                                return;
                            }
                            const cliBand = inferBandFromClientOrIface(c.band, c.iface);
                            let maxBw = (cliBand === '2.4GHz') ? 0 : 2;
                            if (c.supported_bandwidths && c.supported_bandwidths.length > 0) {
                                maxBw = c.supported_bandwidths[c.supported_bandwidths.length - 1];
                            }
                            selectedMultiTargets.push({
                                mac: c.mac,
                                ip: c.ip || '',
                                iface: c.iface || '',
                                band: cliBand,
                                hostname: c.hostname || '',
                                bandwidth: maxBw
                            });
                            input.checked = true;
                            tr.classList.add('selected-row');
                            if (cfrElements.errorBanner) cfrElements.errorBanner.hidden = true;
    clearCfrLockNotice();
                        }
                        if (selectedMultiTargets.length > 0) {
                            focusedMultiMac = selectedMultiTargets[0].mac;
                            cfrState.targetMac = selectedMultiTargets[0].mac;
                            cfrState.targetIp = selectedMultiTargets[0].ip;
                            currentProberConfig.target_ip = selectedMultiTargets[0].ip || selectedMultiTargets[0].mac;
                            cfrState.bandwidth = selectedMultiTargets[0].bandwidth;
                            if (cfrElements.bandwidthSelect) cfrElements.bandwidthSelect.value = String(cfrState.bandwidth);
                            updateAvailableBandwidths(c, card);
                        } else {
                            focusedMultiMac = '';
                            currentProberConfig.target_ip = '';
                        }
                        updateMultiTxWorkspaceDOM(multiSummaryData);
                        renderProberUI(currentProberConfig, true);
                        renderCfrUI();
                        saveProberConfig();
                        return;
                    }

                    if (!clientTarget) return;
                    if (currentProberConfig.target_ip === clientTarget) {
                        // Đang chọn -> BỎ CHỌN (về trạng thái chưa chọn thiết bị nào)
                        currentProberConfig.target_ip = '';
                        input.checked = false;
                        document.querySelectorAll('.wifi-station-row').forEach(r => r.classList.remove('selected-row'));
                        updateAvailableBandwidths(null, card);
                    } else {
                        // Chưa chọn -> CHỌN thiết bị này và thiết lập OPTION DEFAULTS
                        currentProberConfig.target_ip = clientTarget;
                        cfrState.targetMac = c.mac;
                        cfrState.targetIp = c.ip;
                        v6State.mac = c.mac;
                        v6State.ip = c.ip;
                        v6State.hostname = c.hostname || '';
                        syncTargetDeviceToV6(c.mac, c.ip, c.hostname || '');
                        input.checked = true;
                        document.querySelectorAll('.wifi-station-row').forEach(r => r.classList.remove('selected-row'));
                        tr.classList.add('selected-row');

                        // 1. OPTION DEFAULT: Tự động gán Băng thông cao nhất thiết bị hỗ trợ
                        let maxBw = 0;
                        if (c.supported_bandwidths && c.supported_bandwidths.length > 0) {
                            maxBw = c.supported_bandwidths[c.supported_bandwidths.length - 1];
                        } else if (card && card.supported_bandwidths && card.supported_bandwidths.length > 0) {
                            maxBw = card.supported_bandwidths[card.supported_bandwidths.length - 1];
                        }
                        cfrState.bandwidth = maxBw;
                        if (cfrElements.bandwidthSelect) {
                            cfrElements.bandwidthSelect.value = String(maxBw);
                        }

                        updateAvailableBandwidths(c, card);

                        // Tắt banner lỗi nếu trước đó đang cảnh báo nhắc chọn thiết bị
                        if (cfrElements.errorBanner && cfrElements.errorBanner.textContent.includes(t('prompt_select_device'))) {
                            cfrElements.errorBanner.hidden = true;
                        }
                    }
                    renderCfrUI();
                    saveProberConfig();
                };

                input.addEventListener('click', e => {
                    e.stopPropagation();
                    toggleSelection();
                });

                tr.addEventListener('click', e => {
                    if (e.target.tagName.toLowerCase() === 'input' || e.target.tagName.toLowerCase() === 'button') return;
                    toggleSelection();
                });

                tdSelect.appendChild(input);

                // 2. Device Name cell (hiển thị tag TX# và CSI Live nếu đang thu)
                const tdDevice = document.createElement('td');
                let capturingBadge = '';
                if (isMultiMode && multiIdx >= 0) {
                    const col = TX_PALETTE[multiIdx % TX_PALETTE.length];
                    capturingBadge += `<span class="multi-tx-index" style="background:${col};margin-left:6px;">${escapeHtml(getDeviceShortTag(c.mac, `TX${multiIdx + 1}`))}</span>`;
                }
                if (isCapturingThis) {
                    tr.classList.add('capturing-row');
                    capturingBadge += `<span class="capturing-badge-inline"><span class="pulse-dot"></span>${t('badge_capturing')}</span>`;
                }
                const dispName = getDeviceDisplayName(c.mac, c.hostname || 'Device');
                const origHost = (getDeviceAlias(c.mac) && c.hostname && c.hostname !== dispName) ? ` <small style="color:#7e91aa">(${escapeHtml(c.hostname)})</small>` : '';
                tdDevice.innerHTML = `<span class="device-name-cell"><span class="device-name-text">${escapeHtml(dispName)}${origHost}</span>${capturingBadge}</span>`;

                // 3. IP Address cell
                const tdIp = document.createElement('td');
                if (c.ip && c.ip.length > 0) {
                    tdIp.innerHTML = `<span class="ip-badge">${c.ip}</span>`;
                } else {
                    tdIp.innerHTML = `<span class="ip-badge unassigned">${t('no_ip_assigned')}</span>`;
                }

                // 4. MAC Address cell
                const tdMac = document.createElement('td');
                tdMac.innerHTML = `<span class="mac-badge">${c.mac}</span>`;

                // 5. RSSI cell (trích xuất mức công suất thu thực tế dBm cho mọi thiết bị)
                const tdSignal = document.createElement('td');
                let rssiText = '—';
                let rssiVal = null;
                if (isCapturingThis && latestFrame && latestFrame.rssi_comb_db !== undefined && latestFrame.rssi_comb_db !== 0) {
                    rssiVal = latestFrame.rssi_comb_db;
                    rssiText = `${rssiVal} dBm`;
                } else if (c.signal_dbm && c.signal_dbm !== '—' && c.signal_dbm !== 'Online') {
                    const m = c.signal_dbm.match(/-?\d+/);
                    if (m) {
                        const parsed = parseInt(m[0], 10);
                        if (parsed < 0) {
                            rssiVal = parsed;
                            rssiText = `${parsed} dBm`;
                        } else if (parsed > 0) {
                            rssiVal = parsed - 95;
                            rssiText = `${rssiVal} dBm`;
                        }
                    }
                }

                if (rssiVal === null && c.snr && c.snr !== '—' && c.snr !== 'Online') {
                    const m = c.snr.match(/\d+/);
                    if (m) {
                        const snr = parseInt(m[0], 10);
                        if (snr > 0) {
                            rssiVal = snr - 95;
                            rssiText = `${rssiVal} dBm`;
                        }
                    }
                }

                const sigClass = getSignalClass(null, rssiText);
                tdSignal.innerHTML = `<span class="signal-cell"><span class="signal-indicator-dot ${sigClass}"></span><span class="station-rssi-text">${rssiText}</span></span>`;

                // 6. Bitrate cell
                const tdRate = document.createElement('td');
                const bwBadge = c.width_str ? `<span class="station-bw-badge">${c.width_str}</span>` : '';
                const rateText = (c.bitrate && c.bitrate !== '—') ? c.bitrate : '—';
                tdRate.innerHTML = `<span>${rateText}</span>${bwBadge}`;

                // 7. Activity / Last Seen cell
                const tdActive = document.createElement('td');
                tdActive.style.textAlign = 'center';
                const rawAct = (c.inactive_ms && c.inactive_ms !== '—') ? c.inactive_ms : 'Active';
                if (rawAct === '0 ms' || rawAct === '0ms' || rawAct === 'Active') {
                    tdActive.innerHTML = `<span style="color:#60a5fa" title="Vừa truyền nhận dữ liệu (${rawAct})">${currentLang === 'vi' ? 'Vừa xong' : 'Just now'}</span>`;
                } else {
                    tdActive.textContent = rawAct;
                }

                tr.append(tdSelect, tdDevice, tdIp, tdMac, tdSignal, tdRate, tdActive);
                tbody.appendChild(tr);
            });
        }

        table.appendChild(tbody);
        tableWrap.appendChild(table);
        panel.appendChild(tableWrap);
        proberElements.cardsContainer.appendChild(panel);
    });
}

function escapeHtml(str) {
    if (!str) return '';
    return str.replaceAll('&', '&amp;').replaceAll('<', '&lt;').replaceAll('>', '&gt;').replaceAll('"', '&quot;');
}

let isScanningNetwork = false;
let radarSweepAngleDeg = 0;
let radarSweepRafId = 0;
const RADAR_SWEEP_SPEED_DEG_PER_SEC = 225;
let proberTableRenderedOnce = false;
let lastRenderedClientsSig = '';

function computeClientsSignature(cards, clients) {
    if (!Array.isArray(clients) && !Array.isArray(cards)) return '';
    const cSig = (clients || []).map(c => `${c.mac}|${c.ip}|${c.hostname || ''}|${c.iface}|${c.signal_dbm}|${c.inactive_ms}`).join(';');
    const cardSig = (cards || []).map(card => `${card.iface}|${card.station_count}|${card.max_bandwidth}`).join(';');
    return `${cardSig}##${cSig}`;
}

function pruneDisconnectedTargets(data) {
    if (cfrState.running || !data || !Array.isArray(data.cards) || data.cards.length === 0) {
        return false;
    }
    const clients = Array.isArray(data.clients) ? data.clients : [];
    let changed = false;

    if (selectedMultiTargets.length > 0) {
        const kept = [];
        selectedMultiTargets.forEach(t => {
            const live = clients.find(c => c.mac && t.mac && c.mac.toUpperCase() === t.mac.toUpperCase());
            if (live) {
                const resolvedIface = live.iface || t.iface || '';
                kept.push({
                    mac: live.mac,
                    ip: live.ip || t.ip || '',
                    iface: resolvedIface,
                    band: inferBandFromClientOrIface(live.band || t.band, resolvedIface),
                    hostname: live.hostname || t.hostname || '',
                    bandwidth: t.bandwidth
                });
            } else {
                changed = true;
            }
        });
        if (changed) {
            selectedMultiTargets = kept;
            focusedMultiMac = selectedMultiTargets.length > 0 ? selectedMultiTargets[0].mac : '';
        }
    }

    const curSingle = data.target_ip || currentProberConfig?.target_ip || '';
    if (curSingle && curSingle !== 'auto') {
        const stillOnline = clients.some(c =>
            c.ip === curSingle || (c.mac && c.mac.toUpperCase() === curSingle.toUpperCase())
        );
        if (!stillOnline) {
            if (cfrState.capture_mode === 'multi' && selectedMultiTargets.length > 0) {
                data.target_ip = selectedMultiTargets[0].ip || selectedMultiTargets[0].mac;
            } else {
                data.target_ip = '';
                if (cfrState.target_mac) cfrState.target_mac = '';
                if (cfrState.targetMac) cfrState.targetMac = '';
                if (cfrState.target_ip) cfrState.target_ip = '';
                if (cfrState.targetIp) cfrState.targetIp = '';
            }
            changed = true;
        }
    }
    return changed;
}

async function loadProberStatus(forceScan = false) {
    if (forceScan && isScanningNetwork) return;
    const radarStageEl = document.getElementById('radar-stage');
    const sweepRotorEl = document.getElementById('radar-sweep-rotor');
    const scanStartMs = forceScan ? performance.now() : 0;
    const minScanMs = forceScan ? Math.round(1100 + Math.random() * 1100) : 0;
    const reducedMotion = forceScan && !!(window.matchMedia && window.matchMedia('(prefers-reduced-motion: reduce)').matches);

    if (forceScan) {
        isScanningNetwork = true;
        if (proberElements.refreshBtn) {
            proberElements.refreshBtn.classList.add('loading');
            proberElements.refreshBtn.disabled = true;
            const lbl = proberElements.refreshBtn.querySelector('.scan-refresh-label');
            if (lbl) lbl.textContent = currentLang === 'vi' ? 'Đang quét...' : 'Scanning...';
        }
        if (radarStageEl) {
            radarStageEl.classList.remove('scan-complete');
            radarStageEl.classList.add('is-scanning');
        }
        if (radarSweepRafId) {
            cancelAnimationFrame(radarSweepRafId);
            radarSweepRafId = 0;
        }
        if (sweepRotorEl && !reducedMotion) {
            sweepRotorEl.style.transform = `rotate(${radarSweepAngleDeg.toFixed(2)}deg)`;
            let lastTickMs = performance.now();
            const stepSweep = (nowMs) => {
                const dtMs = Math.min(80, Math.max(0, nowMs - lastTickMs));
                lastTickMs = nowMs;
                radarSweepAngleDeg = (radarSweepAngleDeg + (dtMs / 1000) * RADAR_SWEEP_SPEED_DEG_PER_SEC) % 360;
                sweepRotorEl.style.transform = `rotate(${radarSweepAngleDeg.toFixed(2)}deg)`;
                radarSweepRafId = requestAnimationFrame(stepSweep);
            };
            radarSweepRafId = requestAnimationFrame(stepSweep);
        }
    }
    try {
        const url = forceScan ? '/api/prober?scan=1' : '/api/prober';
        const res = await fetch(url);
        if (!res.ok) return;
        const data = await res.json();
        const pruned = pruneDisconnectedTargets(data);
        currentProberConfig = data;
        // Đồng bộ lại hostname mới nhất cho multiSummaryData nếu danh sách clients đã cập nhật
        if (multiSummaryData && Array.isArray(multiSummaryData.devices) && Array.isArray(data.clients)) {
            multiSummaryData.devices.forEach(d => {
                const live = data.clients.find(c => c.mac && d.mac && c.mac.toUpperCase() === d.mac.toUpperCase());
                if (live && live.hostname) d.hostname = live.hostname;
            });
            updateMultiTxWorkspaceDOM(multiSummaryData);
        }
        const newSig = computeClientsSignature(data.cards, data.clients);
        const shouldFullRender = forceScan || pruned || !proberTableRenderedOnce || (newSig !== lastRenderedClientsSig);
        if (shouldFullRender) {
            lastRenderedClientsSig = newSig;
            proberTableRenderedOnce = true;
        }
        renderProberUI(data, shouldFullRender);
        if (pruned) {
            updateMultiTxWorkspaceDOM(multiSummaryData);
            renderCfrUI();
            saveProberConfig();
        }
    } catch (e) {
        console.warn('Cannot load prober status', e);
    } finally {
        if (forceScan) {
            const elapsed = performance.now() - scanStartMs;
            const remaining = Math.max(0, minScanMs - elapsed);
            if (remaining > 0) {
                await new Promise(resolve => setTimeout(resolve, remaining));
            }
            if (radarSweepRafId) {
                cancelAnimationFrame(radarSweepRafId);
                radarSweepRafId = 0;
            }
            if (sweepRotorEl && !reducedMotion) {
                sweepRotorEl.style.transform = `rotate(${radarSweepAngleDeg.toFixed(2)}deg)`;
            }
            isScanningNetwork = false;
            if (proberElements.refreshBtn) {
                proberElements.refreshBtn.classList.remove('loading');
                proberElements.refreshBtn.disabled = false;
                const lbl = proberElements.refreshBtn.querySelector('.scan-refresh-label');
                if (lbl) lbl.textContent = t('refresh_btn');
            }
            if (radarStageEl) {
                radarStageEl.classList.remove('is-scanning');
                radarStageEl.classList.add('scan-complete');
                setTimeout(() => radarStageEl.classList.remove('scan-complete'), 500);
            }
        }
    }
}

async function saveProberConfig() {
    try {
        const isMultiMode = (cfrState.capture_mode === 'multi');
        const target_ips = isMultiMode
            ? selectedMultiTargets.map(t => t.ip || t.mac).filter(Boolean)
            : ((currentProberConfig.target_ip && currentProberConfig.target_ip !== 'auto') ? [currentProberConfig.target_ip] : []);
        const target_ip = target_ips[0] || 'auto';
        const interval_ms = Number(cfrState.probe_interval_ms) || (isMultiMode ? 20 : 10);
        const enabled = cfrState.running;

        const res = await fetch('/api/prober', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({
                enabled,
                mode: isMultiMode ? 'multi' : 'single',
                target_ip,
                target_ips,
                interval_ms
            })
        });
        if (res.ok) {
            const data = await res.json();
            currentProberConfig = data;
            renderProberUI(data, false);
        }
    } catch (e) {
        console.error('Cannot save prober config', e);
    }
}

// Quick Auto Strongest button listener
if (proberElements.quickAutoBtn) {
    proberElements.quickAutoBtn.addEventListener('click', () => {
        currentProberConfig.target_ip = 'auto';
        document.querySelectorAll('.wifi-station-row').forEach(r => r.classList.remove('selected-row'));
        document.querySelectorAll('input[name="target-device-radio"]').forEach(r => r.checked = false);
        updateAvailableBandwidths();
        renderCfrUI();
        saveProberConfig();
    });
}

// Language switch listeners
document.querySelectorAll('.lang-btn').forEach(btn => {
    btn.addEventListener('click', () => {
        applyLanguage(btn.dataset.lang);
    });
});

window.addEventListener('resize', resizeCanvas);
if ('ResizeObserver' in window) {
    const ro = new ResizeObserver(resizeCanvas);
    ro.observe(canvas);
    if (energyCanvas) ro.observe(energyCanvas);
}

if (cfrElements.startBtn) {
    cfrElements.startBtn.addEventListener('click', () => startCfrCapture());
}
if (cfrElements.stopBtn) {
    cfrElements.stopBtn.addEventListener('click', () => stopCfrCapture());
}
document.querySelectorAll('#cfr-capture-mode-chips .cfr-bw-chip').forEach(btn => {
    btn.addEventListener('click', () => {
        if (cfrState.running) return;
        const nextMode = (btn.dataset.captureMode === 'multi') ? 'multi' : 'single';
        if (cfrState.capture_mode === nextMode) return;
        cfrState.capture_mode = nextMode;
        userModeSwitchAt = performance.now();

        if (currentProberConfig && Array.isArray(currentProberConfig.clients)) {
            pruneDisconnectedTargets(currentProberConfig);
        }

        if (nextMode === 'multi') {
            if (cfrState.profile === 'demo' && Number(cfrState.probe_interval_ms) <= 10) {
                cfrState.probe_interval_ms = 20;
            }
            // Giữ lại thiết bị đang chọn trước đó (2.4 GHz hoặc 5 GHz, nếu còn online) làm TX1
            if (selectedMultiTargets.length === 0 && currentProberConfig && Array.isArray(currentProberConfig.clients) && currentProberConfig.target_ip) {
                const matched = currentProberConfig.clients.find(c =>
                    (c.ip === currentProberConfig.target_ip || (c.mac && c.mac.toUpperCase() === currentProberConfig.target_ip.toUpperCase()))
                );
                if (matched) {
                    const matchedBand = inferBandFromClientOrIface(matched.band, matched.iface);
                    const maxBw = (matched.supported_bandwidths && matched.supported_bandwidths.length)
                        ? matched.supported_bandwidths[matched.supported_bandwidths.length - 1]
                        : (matchedBand === '2.4GHz' ? 0 : 2);
                    selectedMultiTargets = [{
                        mac: matched.mac,
                        ip: matched.ip || '',
                        iface: matched.iface || '',
                        band: matchedBand,
                        hostname: matched.hostname || '',
                        bandwidth: maxBw
                    }];
                    focusedMultiMac = matched.mac;
                }
            }
        } else {
            if (cfrState.profile === 'demo' && Number(cfrState.probe_interval_ms) === 20) {
                cfrState.probe_interval_ms = 3;
            }
            multiSummaryData = null;
            multiDopplerMap = {};
            multiMotionHistory = {};
            multiLastRenderKey = '';
            focusedMultiMac = '';
            if (selectedMultiTargets.length > 0 && currentProberConfig) {
                currentProberConfig.target_ip = selectedMultiTargets[0].ip || selectedMultiTargets[0].mac;
                cfrState.targetMac = selectedMultiTargets[0].mac;
                cfrState.targetIp = selectedMultiTargets[0].ip || '';
            }
        }

        syncMultiWorkspaceVisibility();
        updateMultiTxWorkspaceDOM(multiSummaryData);
        renderCfrUI();
        if (currentProberConfig.cards) {
            renderProberUI(currentProberConfig, true);
        }
        connectStream(true);
        pollDopplerHeatmap();
        saveProberConfig();
    });
});
document.querySelectorAll('#cfr-rate-chips .cfr-bw-chip').forEach(btn => {
    btn.addEventListener('click', () => {
        const ms = parseInt(btn.dataset.ms, 10) || 3;
        cfrState.probe_interval_ms = ms;
        cfrState.probe_protocol = (ms < 10) ? 'icmp' : 'mixed';
        renderCfrUI();
        if (cfrState.running) {
            const effPeriod = (ms < 10) ? 0 : (cfrState.capture_mode === 'multi' ? ms : 10);
            fetch('/api/cfr', {
                method: 'POST',
                headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify({ action: 'update_period', period: effPeriod, probe_interval_ms: ms })
            }).catch(() => {});
        }
    });
});
if (cfrElements.bandwidthSelect) {
    cfrElements.bandwidthSelect.addEventListener('change', () => {
        const val = parseInt(cfrElements.bandwidthSelect.value, 10) || 0;
        cfrState.bandwidth = val;
        const bwMap = { 0: '20 MHz', 1: '40 MHz', 2: '80 MHz', 3: '160 MHz', 4: '320 MHz' };
        if (cfrElements.bandwidthDisplay) {
            cfrElements.bandwidthDisplay.textContent = bwMap[val] || '20 MHz';
        }
        document.querySelectorAll('#cfr-bw-chips .cfr-bw-chip').forEach(chip => {
            const chipVal = parseInt(chip.dataset.bw, 10);
            chip.classList.toggle('active', chipVal === val);
        });
    });
}

document.querySelectorAll('#cfr-bw-chips .cfr-bw-chip').forEach(chip => {
    chip.addEventListener('click', () => {
        if (cfrState.running || chip.disabled || chip.classList.contains('unsupported')) return;
        const val = parseInt(chip.dataset.bw, 10);
        if (cfrElements.bandwidthSelect) {
            cfrElements.bandwidthSelect.value = String(val);
            cfrElements.bandwidthSelect.dispatchEvent(new Event('change'));
        }
    });
});

if (proberElements.refreshBtn) {
    proberElements.refreshBtn.addEventListener('click', () => {
        loadProberStatus(true);
    });
}

applyLanguage(currentLang);
resizeCanvas();
connectStream();
loadProberStatus(false);
fetchCfrStatus();
initV6Controls();

// Định kỳ tự động cập nhật danh sách thiết bị kết nối & trạng thái an toàn (chu kỳ 6s nhẹ CPU, an toàn tuyệt đối với hostapd IPC)
window.setInterval(() => {
    loadProberStatus(false);
}, 6000);

window.setInterval(() => {
    if (cfrState.running) {
        fetchCfrStatus();
    }
}, 1500);

window.setInterval(() => {
    if (lastFrameAt && performance.now() - lastFrameAt > 6000) {
        setStatus('waiting', t('status_packet_wait'));
    }
    // Auto-wake watchdog: Nếu đã ấn thu nhưng sau 2s chưa có frame đầu tiên (do trạm ngủ sâu),
    // tự động kích hoạt thêm 1 đợt probe burst để đánh thức trạm, người dùng không cần bấm huỷ rồi thu lại
    if (cfrState.running && !latestFrame && captureStartedAt && (performance.now() - captureStartedAt > 2000) && autoWakeAttempts < 2) {
        autoWakeAttempts++;
        console.log('[CSI] Auto-wake triggering extra probe burst for sleeping station...');
        const isMulti = (cfrState.capture_mode === 'multi' && selectedMultiTargets.length > 0);
        const bodyPayload = isMulti
            ? {
                enabled: true,
                mode: 'multi',
                target_ips: selectedMultiTargets.map(t => t.ip || t.mac).filter(Boolean),
                interval_ms: Number(cfrState.probe_interval_ms) || 20
              }
            : {
                enabled: true,
                mode: 'single',
                target_ip: cfrState.target_ip || cfrState.target_mac || 'auto',
                interval_ms: Number(cfrState.probe_interval_ms) || 10
              };
        fetch('/api/prober', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify(bodyPayload)
        }).catch(() => {});
    }
}, 1000);

// Khởi tạo mã QR ở Sidebar bên trái
function initSidebarQr() {
    const container = document.getElementById('sidebarQrBox');
    if (!container || typeof QRCode === 'undefined') return;
    container.innerHTML = '';
    const host = location.hostname || '192.168.5.1';
    const port = location.port ? (':' + location.port) : '';
    const url = `${location.protocol}//${host}${port}/gioithieu?lang=${currentLang}`;
    try {
        new QRCode(container, {
            text: url,
            width: 104,
            height: 104,
            colorDark: '#07121e',
            colorLight: '#ffffff',
            correctLevel: QRCode.CorrectLevel.M
        });
    } catch (e) {
        console.error('[QR] Sidebar render error:', e);
    }
}

// Bộ chuyển tab mã QR ở chân Sidebar (Phương án B: QR Wi-Fi & Tài liệu mô tả)
function initSidebarQrTabs() {
    const tabWifi = document.getElementById('tab-qr-wifi');
    const tabDoc = document.getElementById('tab-qr-doc');
    const panelWifi = document.getElementById('panel-qr-wifi');
    const panelDoc = document.getElementById('panel-qr-doc');
    if (!tabWifi || !tabDoc || !panelWifi || !panelDoc) return;

    function switchTab(toWifi) {
        if (toWifi) {
            tabWifi.classList.add('active');
            tabWifi.setAttribute('aria-selected', 'true');
            tabDoc.classList.remove('active');
            tabDoc.setAttribute('aria-selected', 'false');
            panelWifi.hidden = false;
            panelWifi.classList.add('active');
            panelDoc.hidden = true;
            panelDoc.classList.remove('active');
        } else {
            tabDoc.classList.add('active');
            tabDoc.setAttribute('aria-selected', 'true');
            tabWifi.classList.remove('active');
            tabWifi.setAttribute('aria-selected', 'false');
            panelDoc.hidden = false;
            panelDoc.classList.add('active');
            panelWifi.hidden = true;
            panelWifi.classList.remove('active');
            initSidebarQr();
        }
    }

    tabWifi.onclick = () => switchTab(true);
    tabDoc.onclick = () => switchTab(false);
}

function updateOverviewChartHeader() {
    if (activeView !== 'overview') return;
    const titleEl = document.getElementById('chart-title');
    if (!titleEl) return;
    titleEl.textContent = currentLang === 'vi'
        ? 'Phổ Doppler thời gian thực (STFT · 2,5 – 45 Hz)'
        : 'Real-Time Doppler Spectrum (STFT · 2.5 – 45 Hz)';
}

// ============================================================================
// Multi-TX Workspace + Radar Topology + Radiating Waves + Doppler Inspector
// ============================================================================
function syncMultiWorkspaceVisibility() {
    const ws = document.getElementById('multi-tx-workspace');
    const chartPanel = document.getElementById('chart-panel');
    if (ws) {
        ws.hidden = true;
        ws.style.display = 'none';
    }
    if (chartPanel && activeView === 'overview') {
        chartPanel.hidden = false;
        chartPanel.style.display = '';
    }
}

function resolveTxHostname(d, fallbackIdx) {
    const alias = getDeviceAlias(d?.mac);
    if (alias) return alias;
    if (d && d.hostname) return d.hostname;
    const macU = (d?.mac || '').toUpperCase();
    const matched = (macU && currentProberConfig && Array.isArray(currentProberConfig.clients))
        ? currentProberConfig.clients.find(c => c.mac && c.mac.toUpperCase() === macU)
        : null;
    if (matched && matched.hostname) return matched.hostname;
    return d?.mac || `${ui('Thiết bị', 'Device')} ${fallbackIdx + 1}`;
}

function getMultiTxListSnapshot(msData) {
    if (msData && Array.isArray(msData.devices) && msData.devices.length > 0) {
        return msData.devices;
    }
    return selectedMultiTargets.map((t, idx) => ({
        tx_index: idx + 1,
        mac: t.mac,
        mac_key: (t.mac || '').toLowerCase(),
        ip: t.ip || '',
        iface: t.iface || '',
        band: inferBandFromClientOrIface(t.band, t.iface),
        hostname: t.hostname || '',
        live: false,
        has_data: false,
        fps: 0,
        probe_sent: 0,
        probe_replies: 0,
        probe_rtt_ms: 0,
        motion_calibrated: false,
        motion_calibration_frames: 0,
        presence_status: 'calibrating',
        macro_activity: 'none',
        motion_score: 0,
        doppler_energy_db: 0,
        doppler_hz: 0,
        doppler_velocity_mps: 0,
        wave_detected: false,
        wave_confidence: 0,
        estimated_distance_m: 0,
        distance_zone: 'unknown',
        link_stability_score: 0,
        link_status_text: 'calibrating',
        rssi_comb_db: 0
    }));
}

function formatMultiPresenceBadge(d) {
    if (d.wave_detected || d.macro_activity === 'waving') {
        return { text: currentLang === 'vi' ? 'VẪY TAY' : 'WAVING', cls: 'motion-chip chip-waving' };
    }
    if (d.presence_status === 'human_moving') {
        return { text: currentLang === 'vi' ? 'CÓ DI CHUYỂN' : 'MOVING', cls: 'motion-chip chip-moving' };
    }
    if (d.motion_calibrated) {
        return { text: currentLang === 'vi' ? 'TĨNH LẶNG' : 'EMPTY', cls: 'motion-chip chip-idle' };
    }
    return {
        text: currentLang === 'vi'
            ? `HIỆU CHUẨN (${Math.min(40, d.motion_calibration_frames || 0)}/40)`
            : `CAL (${Math.min(40, d.motion_calibration_frames || 0)}/40)`,
        cls: 'motion-chip'
    };
}

function parseClientRssiNum(c) {
    if (!c) return -65;
    if (c.signal_dbm && c.signal_dbm !== '—') {
        const m = String(c.signal_dbm).match(/-?\d+/);
        if (m) {
            const v = parseInt(m[0], 10);
            return v < 0 ? v : (v - 95);
        }
    }
    if (c.snr && c.snr !== '—') {
        const m = String(c.snr).match(/\d+/);
        if (m) return parseInt(m[0], 10) - 95;
    }
    return -65;
}

function getSignalQualityMeta(rssiDbm) {
    const r = Number.isFinite(Number(rssiDbm)) ? Number(rssiDbm) : -65;
    if (r >= -50) {
        return {
            label: ui('Rất tốt', 'Very good'),
            tier: 'excellent',
            normR: 0.08 + Math.max(0, Math.min(1, (-35 - r) / 15)) * 0.14
        };
    }
    if (r >= -65) {
        return {
            label: ui('Tốt', 'Good'),
            tier: 'good',
            normR: 0.28 + ((-50 - r) / 15) * 0.22
        };
    }
    if (r >= -75) {
        return {
            label: ui('Khá', 'Fair'),
            tier: 'fair',
            normR: 0.54 + ((-65 - r) / 10) * 0.22
        };
    }
    return {
        label: ui('Yếu', 'Weak'),
        tier: 'weak',
        normR: 0.80 + Math.max(0, Math.min(1, (-75 - r) / 15)) * 0.20
    };
}

function removeTargetDeviceByMac(mac) {
    if (!mac) return false;
    if (cfrState.running) {
        showCfrLockNotice(ui('Đang thu CSI. Hãy nhấn [Dừng thu] trước khi xóa thiết bị khỏi hàng.', 'Stop CSI capture before removing a device from the queue.'));
        return false;
    }

    const macLower = mac.toLowerCase();
    if (cfrState.capture_mode === 'multi') {
        selectedMultiTargets = selectedMultiTargets.filter(
            t => !(t.mac && t.mac.toLowerCase() === macLower)
        );
        if (multiSummaryData && Array.isArray(multiSummaryData.devices)) {
            multiSummaryData.devices = multiSummaryData.devices.filter(
                d => !((d.mac_key || d.mac || '').toLowerCase() === macLower)
            );
            if (multiSummaryData.devices.length === 0 && selectedMultiTargets.length === 0) {
                multiSummaryData = null;
            }
        }
        const nextMac = selectedMultiTargets.length > 0
            ? selectedMultiTargets[0].mac
            : (multiSummaryData?.devices?.[0]?.mac || '');
        const nextIp = selectedMultiTargets.length > 0
            ? (selectedMultiTargets[0].ip || selectedMultiTargets[0].mac)
            : (multiSummaryData?.devices?.[0]?.ip || '');
        focusedMultiMac = nextMac;
        cfrState.targetMac = nextMac;
        cfrState.targetIp = nextIp;
        if (currentProberConfig) {
            currentProberConfig.target_ip = nextIp;
        }
    } else {
        if ((cfrState.targetMac || cfrState.target_mac || '').toLowerCase() === macLower) {
            cfrState.targetMac = '';
            cfrState.target_mac = '';
            cfrState.targetIp = '';
            cfrState.target_ip = '';
        }
        if (currentProberConfig) {
            const curT = String(currentProberConfig.target_ip || '').toLowerCase();
            const cliMatch = (currentProberConfig.clients || []).find(c => c.mac && c.mac.toLowerCase() === macLower);
            if (curT === macLower || (cliMatch && cliMatch.ip && curT === String(cliMatch.ip).toLowerCase())) {
                currentProberConfig.target_ip = '';
            }
        }
        selectedMultiTargets = selectedMultiTargets.filter(
            t => !(t.mac && t.mac.toLowerCase() === macLower)
        );
        focusedMultiMac = '';
    }

    if (cfrElements.errorBanner) cfrElements.errorBanner.hidden = true;
    clearCfrLockNotice();
    updateMultiTxWorkspaceDOM(multiSummaryData);
    renderProberUI(currentProberConfig, true);
    renderCfrUI();
    renderRadarTopology();
    updateInspectorHeaderUI();
    saveProberConfig();
    return true;
}

function getInspectedDeviceInfo() {
    const clients = Array.isArray(currentProberConfig?.clients) ? currentProberConfig.clients : [];
    const txList = getMultiTxListSnapshot(multiSummaryData);
    const isMulti = cfrState.capture_mode === 'multi';

    if (cfrState.running && inspectedPreviewMac) {
        const pLower = inspectedPreviewMac.toLowerCase();
        const pCli = clients.find(c => c.mac && c.mac.toLowerCase() === pLower) || null;
        const mac = pCli?.mac || inspectedPreviewMac;
        const rawName = pCli?.hostname || mac;
        const alias = getDeviceAlias(mac);
        const displayName = alias || rawName;
        const band = inferBandFromClientOrIface(pCli?.band, pCli?.iface) || 'Wi-Fi';
        const ip = pCli?.ip || '';
        return { mac, ip, band, rawName, alias, displayName, fallbackTag: 'XEM', txIdx: -1, dev: null, cli: pCli, txList, isPreviewOnly: true };
    }

    let mac = '';
    let dev = null;
    if (isMulti) {
        const focusLower = (focusedMultiMac || '').toLowerCase();
        dev = txList.find(d => (d.mac_key || d.mac || '').toLowerCase() === focusLower) || txList[0] || null;
        mac = dev?.mac || '';
    } else {
        mac = cfrState.target_mac || cfrState.targetMac || '';
        if (!mac && currentProberConfig?.target_ip && currentProberConfig.target_ip !== 'auto') {
            const hit = clients.find(c => c.ip === currentProberConfig.target_ip || (c.mac && c.mac.toUpperCase() === currentProberConfig.target_ip.toUpperCase()));
            if (hit) mac = hit.mac;
        }
        dev = latestFrame ? {
            mac,
            ip: cfrState.target_ip || cfrState.targetIp || '',
            band: latestFrame.distance_band || '',
            presence_status: latestFrame.presence_status,
            wave_detected: latestFrame.wave_detected,
            doppler_energy_db: latestFrame.doppler_energy_db,
            doppler_hz: latestFrame.doppler_hz,
            doppler_velocity_mps: latestFrame.doppler_velocity_mps,
            estimated_distance_m: latestFrame.estimated_distance_m,
            link_stability_score: latestFrame.link_stability_score,
            link_status_text: latestFrame.link_status_text,
            rssi_comb_db: latestFrame.rssi_comb_db
        } : null;
    }

    const cli = mac ? clients.find(c => c.mac && c.mac.toLowerCase() === mac.toLowerCase()) : null;
    const txIdx = mac ? txList.findIndex(t => t.mac && t.mac.toLowerCase() === mac.toLowerCase()) : -1;
    const fallbackTag = txIdx >= 0 ? `TX${txIdx + 1}` : 'TX1';
    const rawName = cli?.hostname || dev?.hostname || mac || ui('Chưa chọn thiết bị', 'No device selected');
    const alias = getDeviceAlias(mac);
    const displayName = alias || rawName;
    const band = inferBandFromClientOrIface(dev?.band || cli?.band, dev?.iface || cli?.iface) || 'Wi-Fi';
    const ip = dev?.ip || cli?.ip || '';
    return { mac, ip, band, rawName, alias, displayName, fallbackTag, txIdx, dev, cli, txList, isPreviewOnly: false };
}

function previewNonCapturingDeviceByMac(mac) {
    if (!mac) return;
    inspectedPreviewMac = mac;
    updateDopplerKpiUI(null);
    updateStabilityUI({ link_stability_score: 0 }, false);
    if (domElements.presenceValue) domElements.presenceValue.textContent = ui('Chưa thu CSI', 'CSI capture off');
    if (domElements.presenceCaption) domElements.presenceCaption.textContent = ui('Các thiết bị đang thu vẫn chạy bình thường', 'Other devices are still capturing');
    const presCard = document.getElementById('inspector-presence-card');
    if (presCard) presCard.classList.remove('is-alert');
    updateInspectorHeaderUI();
    renderRadarTopology();
    drawCurrent();
    scheduleRender();
}

function focusDeviceByMac(mac, isUserManual = false) {
    if (!mac) return;
    inspectedPreviewMac = '';
    const isMulti = (cfrState.capture_mode === 'multi');
    if (isUserManual && radarAutoFocusEnabled) {
        const txList = getMultiTxListSnapshot(multiSummaryData);
        const curLower = (focusedMultiMac || '').toLowerCase();
        if (txList.length > 1 && mac.toLowerCase() !== curLower) {
            setRadarAutoFocus(false);
        }
    }
    if (isMulti || !cfrState.running) {
        focusedMultiMac = mac;
        cfrState.targetMac = mac;
        const cli = (currentProberConfig?.clients || []).find(c => c.mac && c.mac.toLowerCase() === mac.toLowerCase());
        if (cli?.ip) cfrState.targetIp = cli.ip;
    } else {
        focusedMultiMac = mac;
    }
    const focusKey = mac.toLowerCase();
    lastDopplerSig = '';
    lastRenderedMultiSig = '';
    const mon = isMulti ? (multiDopplerMap[focusKey] || null) : latestDopplerSnapshot;
    latestDopplerSnapshot = mon;
    updateDopplerKpiUI(mon);

    const txItem = isMulti
        ? getMultiTxListSnapshot(multiSummaryData).find(d => (d.mac_key || d.mac || '').toLowerCase() === focusKey)
        : latestFrame;
    if (txItem && (txItem.has_data || !isMulti)) {
        updateDomMetrics({
            ...txItem,
            doppler_ready: Boolean(mon?.ready || Number(txItem.doppler_energy_db) > 0),
            presence_detected: txItem.presence_status === 'human_moving'
        }, false, performance.now());
    } else {
        updateStabilityUI({ link_stability_score: 0 }, false);
        if (domElements.presenceValue) domElements.presenceValue.textContent = '—';
        if (domElements.presenceCaption) domElements.presenceCaption.textContent = ui('Đang nạp tín hiệu Doppler...', 'Loading Doppler signal…');
    }
    connectStream(true);
    pollDopplerHeatmap();
    updateInspectorHeaderUI();
    updateMultiTxWorkspaceDOM(multiSummaryData);
    renderRadarTopology();
    drawCurrent();
    scheduleRender();
}

function setRadarAutoFocus(enabled) {
    radarAutoFocusEnabled = Boolean(enabled);
    const btn = document.getElementById('radar-autofocus-btn');
    if (btn) {
        btn.classList.toggle('active', radarAutoFocusEnabled);
        btn.setAttribute('aria-pressed', radarAutoFocusEnabled ? 'true' : 'false');
        btn.textContent = radarAutoFocusEnabled
            ? ui('✓ Tự động lấy nét', '✓ Auto focus')
            : ui('○ Tự động lấy nét', '○ Auto focus');
    }
}

function maybeAutoFocusMovingTx(msData) {
    if (!radarAutoFocusEnabled || cfrState.capture_mode !== 'multi') return;
    const devices = Array.isArray(msData?.devices) ? msData.devices : [];
    if (devices.length === 0) return;

    const movingList = devices.filter(d => d.presence_status === 'human_moving' || d.wave_detected);
    if (movingList.length === 0) return;

    movingList.sort((a, b) => (Number(b.doppler_energy_db) || 0) - (Number(a.doppler_energy_db) || 0));
    const topMoving = movingList[0];
    if (!topMoving?.mac) return;

    const curLower = (focusedMultiMac || '').toLowerCase();
    const curDev = devices.find(d => (d.mac_key || d.mac || '').toLowerCase() === curLower);
    const curMoving = Boolean(curDev && (curDev.presence_status === 'human_moving' || curDev.wave_detected));
    const now = performance.now();

    if (curLower !== topMoving.mac.toLowerCase()) {
        if (!curMoving || (now - lastAutoFocusSwitchAt > 1600 && (Number(topMoving.doppler_energy_db) || 0) > (Number(curDev?.doppler_energy_db) || 0) + 2.5)) {
            lastAutoFocusSwitchAt = now;
            focusedMultiMac = topMoving.mac;
            cfrState.targetMac = topMoving.mac;
            cfrState.targetIp = topMoving.ip || '';
            connectStream(true);
            pollDopplerHeatmap();
        }
    }
}

function handleNewDeviceRadarAdd(cli) {
    if (!cli || !cli.mac) return;
    if (cfrState.running) {
        showCfrLockNotice(cfrState.capture_mode === 'multi'
            ? ui('Đang thu CSI đa thiết bị. Hãy nhấn [Dừng thu] trước khi chuyển hoặc thêm thiết bị khác.', 'Stop multi-device capture before switching or adding devices.')
            : ui('Đang thu CSI cho thiết bị hiện tại. Hãy nhấn [Dừng thu] trước khi chuyển sang thiết bị khác.', 'Stop CSI capture before switching devices.'));
        return;
    }
    clearCfrLockNotice();

    const cliBand = inferBandFromClientOrIface(cli.band, cli.iface);
    let maxBw = (cliBand === '2.4GHz') ? 0 : 2;
    if (cli.supported_bandwidths && cli.supported_bandwidths.length > 0) {
        maxBw = cli.supported_bandwidths[cli.supported_bandwidths.length - 1];
    }

    if (cfrState.capture_mode === 'multi') {
        const maxT = cfrState.max_multi_targets || MAX_MULTI_TARGETS_DEFAULT;
        const exist = selectedMultiTargets.some(t => t.mac && t.mac.toUpperCase() === cli.mac.toUpperCase());
        if (!exist) {
            if (selectedMultiTargets.length >= maxT) {
                if (cfrElements.errorBanner) {
                    cfrElements.errorBanner.textContent = `${ui('Tối đa', 'Limit of')} ${maxT} ${ui('thiết bị đồng thời. Hãy bỏ bớt 1 thiết bị trước khi thêm.', 'simultaneous devices. Remove one before adding another.')}`;
                    cfrElements.errorBanner.hidden = false;
                }
                return;
            }
            selectedMultiTargets.push({
                mac: cli.mac,
                ip: cli.ip || '',
                iface: cli.iface || '',
                band: cliBand,
                hostname: cli.hostname || '',
                bandwidth: maxBw
            });
        }
        focusedMultiMac = cli.mac;
        cfrState.targetMac = cli.mac;
        cfrState.targetIp = cli.ip || '';
        currentProberConfig.target_ip = cli.ip || cli.mac;
        cfrState.bandwidth = maxBw;
        if (cfrElements.bandwidthSelect) cfrElements.bandwidthSelect.value = String(maxBw);
        if (cfrElements.errorBanner) cfrElements.errorBanner.hidden = true;
    clearCfrLockNotice();
        updateAvailableBandwidths(cli, null);
        updateMultiTxWorkspaceDOM(multiSummaryData);
        renderProberUI(currentProberConfig, true);
        renderCfrUI();
        saveProberConfig();
    } else {
        currentProberConfig.target_ip = cli.ip || cli.mac;
        cfrState.targetMac = cli.mac;
        cfrState.targetIp = cli.ip || '';
        cfrState.bandwidth = maxBw;
        if (cfrElements.bandwidthSelect) cfrElements.bandwidthSelect.value = String(maxBw);
        if (cfrElements.errorBanner) cfrElements.errorBanner.hidden = true;
    clearCfrLockNotice();
        updateAvailableBandwidths(cli, null);
        renderProberUI(currentProberConfig, true);
        renderCfrUI();
        saveProberConfig();
    }
    renderRadarTopology();
    updateInspectorHeaderUI();
}

function openDeviceRenameForm(mac) {
    if (!mac) return;
    activeRenameMac = mac;
    const form = document.getElementById('inspector-rename-form');
    const input = document.getElementById('inspector-rename-input');
    if (!form || !input) return;
    const currentAlias = getDeviceAlias(mac);
    const cli = (currentProberConfig?.clients || []).find(c => c.mac && c.mac.toLowerCase() === mac.toLowerCase());
    input.value = currentAlias || '';
    input.placeholder = `${ui('Tên mới cho', 'New name for')} ${cli?.hostname || mac} ${ui('(vd: Phòng ngủ)', '(e.g. Bedroom)')}...`;
    form.hidden = false;
    input.focus();
    input.select();
}

function updateInspectorHeaderUI() {
    const info = getInspectedDeviceInfo();
    const panelEl = document.getElementById('inspector-panel');
    const titleEl = document.getElementById('inspector-device-title');
    const bandEl = document.getElementById('dp-tx-band');
    const subEl = document.getElementById('inspector-device-sub');
    const renameBtn = document.getElementById('inspector-rename-btn');
    const queueBtn = document.getElementById('inspector-queue-btn');
    const statusPill = document.getElementById('inspector-status-pill');
    const rateTag = document.getElementById('dp-rate-tag');
    const pillsWrap = document.getElementById('inspector-device-pills');
    const energyCard = document.getElementById('dkpi-energy-card');

    const bandMeta = getBandDisplayMeta(info.band);
    if (titleEl) {
        if (info.mac) {
            const prefix = info.alias ? '' : `${info.fallbackTag} · `;
            titleEl.textContent = `${prefix}${info.displayName}`;
        } else {
            titleEl.textContent = ui('Chưa chọn thiết bị', 'No device selected');
        }
    }
    if (bandEl) {
        bandEl.textContent = info.mac ? bandMeta.label : '—';
    }
    if (subEl) {
        if (info.mac) {
            const rssiVal = info.cli ? parseClientRssiNum(info.cli) : Number(info.dev?.rssi_comb_db);
            const rssiTxt = Number.isFinite(rssiVal) && rssiVal < 0 ? ` · RSSI: ${rssiVal} dBm` : '';
            const origTag = info.alias && info.rawName && info.rawName !== info.alias ? `${ui('Gốc:', 'Original:')} ${info.rawName} · ` : '';
            subEl.textContent = `${origTag}MAC: ${info.mac}${info.ip ? ` · IP: ${info.ip}` : ''}${rssiTxt}`;
        } else {
            subEl.textContent = ui('Chọn một thiết bị trên Radar', 'Select a device on the radar');
        }
    }
    if (renameBtn) {
        renameBtn.hidden = !info.mac;
        renameBtn.onclick = () => openDeviceRenameForm(info.mac);
    }

    const isMulti = cfrState.capture_mode === 'multi';
    const focusLower = (info.mac || '').toLowerCase();
    const isInQueue = Boolean(info.mac && !info.isPreviewOnly && (
        isMulti
            ? (selectedMultiTargets.some(t => t.mac && t.mac.toLowerCase() === focusLower) ||
               (info.txList || []).some(d => (d.mac_key || d.mac || '').toLowerCase() === focusLower))
            : Boolean((cfrState.targetMac || cfrState.target_mac || '').toLowerCase() === focusLower)
    ));
    if (queueBtn) {
        if (info.mac && !cfrState.running) {
            queueBtn.hidden = false;
            queueBtn.textContent = isInQueue ? ui('× Xóa khỏi hàng', '× Remove from queue') : ui('+ Thêm vào luồng', '+ Add to capture');
            queueBtn.classList.toggle('is-queued', isInQueue);
            queueBtn.onclick = () => {
                if (isInQueue) {
                    removeTargetDeviceByMac(info.mac);
                } else {
                    handleNewDeviceRadarAdd(info.cli || { mac: info.mac, ip: info.ip, band: info.band, hostname: info.rawName });
                }
            };
        } else {
            queueBtn.hidden = true;
            queueBtn.onclick = null;
        }
    }

    const macLower = (info.mac || '').toLowerCase();
    const isFall = Boolean((info.dev && info.dev.wave_detected) || window.__fallModelAlarms?.has(macLower));
    const isMoving = Boolean(info.dev && (info.dev.presence_status === 'human_moving' || isFall));
    const accentHex = info.isPreviewOnly
        ? '#64748B'
        : (isFall ? '#EF4444' : (isMoving ? '#F59E0B' : '#22D3EE'));
    if (panelEl) {
        panelEl.style.setProperty('--panel-accent', accentHex);
    }

    const heroIcon = document.getElementById('inspector-hero-icon');
    if (heroIcon) {
        heroIcon.classList.toggle('is-moving', isMoving);
        heroIcon.classList.toggle('is-preview', Boolean(info.isPreviewOnly));
    }
    if (statusPill) {
        if (info.isPreviewOnly) {
            statusPill.textContent = ui('CHƯA THU CSI', 'CSI CAPTURE OFF');
            statusPill.className = 'dp-state-pill';
        } else if (!info.mac || (!cfrState.running && !info.dev)) {
            statusPill.textContent = ui('CHỜ DỮ LIỆU', 'WAITING FOR DATA');
            statusPill.className = 'dp-state-pill';
        } else if (isFall) {
            statusPill.textContent = ui('● PHÁT HIỆN NGÃ', '● FALL DETECTED');
            statusPill.className = 'dp-state-pill is-moving';
        } else if (isMoving) {
            statusPill.textContent = ui('● CÓ CHUYỂN ĐỘNG', '● MOTION');
            statusPill.className = 'dp-state-pill is-moving';
        } else {
            statusPill.textContent = ui('● KHÔNG CHUYỂN ĐỘNG', '● NO MOTION');
            statusPill.className = 'dp-state-pill';
        }
    }
    if (rateTag) {
        const hz = Math.round(1000 / Math.max(1, Number(cfrState.probe_interval_ms) || 20));
        rateTag.textContent = (cfrState.running && isInQueue) ? `${hz} Hz` : '0 Hz';
    }
    if (energyCard) {
        energyCard.classList.toggle('is-alert', isMoving);
    }
    const presCard = document.getElementById('inspector-presence-card');
    if (presCard) {
        presCard.classList.toggle('is-alert', isMoving);
    }

    if (info.isPreviewOnly) {
        updateStabilityUI({ link_stability_score: 0 }, false);
    } else if (info.dev && Number(info.dev.link_stability_score) > 0) {
        updateStabilityUI(info.dev, false);
    } else if (!cfrState.running) {
        updateStabilityUI({ link_stability_score: 0 }, false);
    }

    if (pillsWrap) {
        const txList = info.txList || [];
        const focusLower = (info.mac || '').toLowerCase();
        const singleMac = cfrState.target_mac || cfrState.targetMac || '';
        const pillItems = txList.length > 0
            ? txList
            : (singleMac ? [{ mac: singleMac, mac_key: singleMac.toLowerCase(), ip: cfrState.target_ip || cfrState.targetIp || '', band: latestFrame?.distance_band || '', doppler_energy_db: latestFrame?.doppler_energy_db || 0, presence_status: latestFrame?.presence_status, wave_detected: latestFrame?.wave_detected }] : []);

        const pillsSig = currentLang + pillItems.map((d, idx) => {
            const mk = (d.mac_key || d.mac || '').toLowerCase();
            const moving = d.presence_status === 'human_moving' || d.wave_detected;
            const labelName = getDeviceDisplayName(d.mac, `TX${idx + 1}`);
            return `${mk}:${labelName}:${moving ? 1 : 0}:${!info.isPreviewOnly && mk === focusLower ? 1 : 0}:${cfrState.running ? 1 : 0}`;
        }).join('|');

        if (pillsWrap._lastSig !== pillsSig) {
            pillsWrap._lastSig = pillsSig;
            pillsWrap.replaceChildren();
            pillItems.forEach((d, idx) => {
                const mk = (d.mac_key || d.mac || '').toLowerCase();
                const moving = d.presence_status === 'human_moving' || d.wave_detected;
                const labelName = getDeviceDisplayName(d.mac, `TX${idx + 1}`);
                const bMeta = getBandDisplayMeta(inferBandFromClientOrIface(d.band, d.iface) || info.band);
                const dbVal = Number(d.doppler_energy_db || 0).toFixed(1);
                const pill = document.createElement('div');
                pill.className = 'inspector-dev-pill' + (!info.isPreviewOnly && mk === focusLower ? ' active' : '') + (moving ? ' moving' : '');
                pill.setAttribute('role', 'button');
                pill.tabIndex = 0;
                pill.title = `${d.mac}${d.ip ? ' · ' + d.ip : ''} · ${bMeta.label}`;

                const txt = document.createElement('span');
                txt.textContent = `${labelName} · ${bMeta.label} · ${dbVal} dB${moving ? ' (!)' : ''}`;
                pill.addEventListener('click', () => focusDeviceByMac(d.mac, true));
                pill.addEventListener('keydown', ev => {
                    if (ev.key === 'Enter' || ev.key === ' ') {
                        ev.preventDefault();
                        focusDeviceByMac(d.mac, true);
                    }
                });

                if (!cfrState.running) {
                    const rmBtn = document.createElement('button');
                    rmBtn.type = 'button';
                    rmBtn.className = 'inspector-pill-remove';
                    rmBtn.title = `${ui('Xóa', 'Remove')} ${labelName} ${ui('khỏi hàng', 'from queue')}`;
                    rmBtn.textContent = '×';
                    rmBtn.addEventListener('click', ev => {
                        ev.stopPropagation();
                        removeTargetDeviceByMac(d.mac);
                    });
                    pill.append(txt, rmBtn);
                } else {
                    pill.append(txt);
                }
                pillsWrap.appendChild(pill);
            });
        } else {
            pillItems.forEach((d, idx) => {
                const pill = pillsWrap.children[idx];
                const txt = pill?.children?.[0];
                if (!txt) return;
                const moving = d.presence_status === 'human_moving' || d.wave_detected;
                const labelName = getDeviceDisplayName(d.mac, `TX${idx + 1}`);
                const bMeta = getBandDisplayMeta(inferBandFromClientOrIface(d.band, d.iface) || info.band);
                const dbVal = Number(d.doppler_energy_db || 0).toFixed(1);
                const nextTxt = `${labelName} · ${bMeta.label} · ${dbVal} dB${moving ? ' (!)' : ''}`;
                if (txt.textContent !== nextTxt) txt.textContent = nextTxt;
            });
        }
    }
}

function createRadarLinkEntry(macKey) {
    const linkG = svgEl('g', {
        class: 'tx-link-group',
        'data-id': macKey,
        'data-state': 'still'
    });
    const basePath = svgEl('path', { class: 'link-base' });
    const flowPath = svgEl('path', { class: 'link-flow' });
    const particlePath = svgEl('path', { class: 'link-particle' });
    const chevron = svgEl('path', {
        class: 'link-chevron',
        d: 'M -4 -3.5 L 2 0 L -4 3.5'
    });
    linkG.appendChild(basePath);
    linkG.appendChild(flowPath);
    linkG.appendChild(particlePath);
    linkG.appendChild(chevron);
    return { linkG, basePath, flowPath, particlePath, chevron };
}

function updateRadarLinkGeometry(entry, pos, cx, cy) {
    const dx = cx - pos.x;
    const dy = cy - pos.y;
    const dist = Math.hypot(dx, dy) || 1;
    const ux = dx / dist;
    const uy = dy / dist;

    const startOffset = 25 * pos.scale;
    const endOffset = 38;
    const sx = pos.x + ux * startOffset;
    const sy = pos.y + uy * startOffset;
    const ex = cx - ux * endOffset;
    const ey = cy - uy * endOffset;

    const nx = -uy;
    const ny = ux;
    const curve = Math.min(18, dist * 0.06) * (pos.x >= cx ? 1 : -1);
    const mx = (sx + ex) / 2 + nx * curve;
    const my = (sy + ey) / 2 + ny * curve;

    const d = `M ${sx.toFixed(1)} ${sy.toFixed(1)} Q ${mx.toFixed(1)} ${my.toFixed(1)} ${ex.toFixed(1)} ${ey.toFixed(1)}`;
    entry.basePath.setAttribute('d', d);
    entry.flowPath.setAttribute('d', d);
    entry.particlePath.setAttribute('d', d);

    const t = 0.52;
    const omt = 1 - t;
    const px = omt * omt * sx + 2 * omt * t * mx + t * t * ex;
    const py = omt * omt * sy + 2 * omt * t * my + t * t * ey;
    const txSlope = 2 * omt * (mx - sx) + 2 * t * (ex - mx);
    const tySlope = 2 * omt * (my - sy) + 2 * t * (ey - my);
    const angleDeg = (Math.atan2(tySlope, txSlope) * 180) / Math.PI;
    entry.chevron.setAttribute('transform', `translate(${px.toFixed(1)}, ${py.toFixed(1)}) rotate(${angleDeg.toFixed(1)})`);
}

let radarTooltipCursor = { x: 0, y: 0, hasPos: false };

function renderTxTooltipContent(item, stateKey) {
    const tip = document.getElementById('tx-tooltip');
    if (!tip || !item) return;
    const meta = RADAR_STATE_META[stateKey] || RADAR_STATE_META.still;
    const dispName = getDeviceDisplayName(item.mac, item.hostname || item.ip || item.mac);
    const bandMeta = getBandDisplayMeta(item.band);
    const energyStr = item.inCapture && item.tx ? `${Number(item.tx.doppler_energy_db || 0).toFixed(1)} dB` : ui('Chưa thu', 'Not capturing');
    const rssiStr = Number.isFinite(item.rssi) && item.rssi < 0 ? `${item.rssi} dBm` : '—';

    tip.replaceChildren();
    const head = document.createElement('strong');
    const nameEl = document.createElement('span');
    nameEl.textContent = `${dispName} · ${bandMeta.label}`;
    const stEl = document.createElement('span');
    stEl.style.color = meta.color;
    stEl.style.fontSize = '10.5px';
    stEl.textContent = meta.label;
    head.append(nameEl, stEl);

    tip.appendChild(head);
    [
        ['MAC', item.mac],
        ['IP / RSSI', `${item.ip || '—'} · ${rssiStr}`],
        [ui('Năng lượng', 'Energy'), energyStr]
    ].forEach(([k, v]) => {
        const row = document.createElement('div');
        row.className = 'tx-tooltip-row';
        const s = document.createElement('span');
        s.textContent = k;
        const b = document.createElement('b');
        b.textContent = v;
        row.append(s, b);
        tip.appendChild(row);
    });
}

function showTxTooltip(item, stateKey, x, y) {
    const tip = document.getElementById('tx-tooltip');
    if (!tip || !item) return;
    radarTooltipMac = item.mac_key;
    radarTooltipCursor = { x, y, hasPos: true };
    renderTxTooltipContent(item, stateKey);
    tip.hidden = false;
    positionTxTooltip(x, y);
}

function positionTxTooltip(x, y) {
    const tip = document.getElementById('tx-tooltip');
    const stage = document.getElementById('radar-stage');
    if (!tip || tip.hidden || !stage) return;
    radarTooltipCursor = { x, y, hasPos: true };
    const rect = stage.getBoundingClientRect ? stage.getBoundingClientRect() : { width: 960, height: 640 };
    const W = rect.width || 960;
    const H = rect.height || 640;
    const tipW = tip.offsetWidth || 215;
    const tipH = tip.offsetHeight || 96;
    const gap = 22;

    let tx = x + gap;
    if (tx + tipW > W - 12) {
        tx = Math.max(10, x - tipW - gap);
    }
    let ty = y + 18;
    if (ty + tipH > H - 48) {
        ty = Math.max(54, y - tipH - 18);
    }
    if (ty < 54) ty = 54;
    tip.style.left = `${Math.round(tx)}px`;
    tip.style.top = `${Math.round(ty)}px`;
}

function hideTxTooltip() {
    radarTooltipMac = '';
    radarTooltipCursor.hasPos = false;
    const tip = document.getElementById('tx-tooltip');
    if (tip) tip.hidden = true;
}

function computeTxPositions(items, m) {
    const count = items.length;
    const positions = new Map();
    if (count === 0) return positions;
    const { cx, cy, txRx, txRy } = m;
    const isCompact = Math.min(txRx, txRy) < 165 || count > 7;
    const nodeScale = count > 8 ? 0.88 : isCompact ? 0.94 : 1.0;

    if (count <= 7) {
        const rx = Math.round(txRx * (count <= 4 ? 0.86 : 0.94));
        const ry = Math.round(txRy * (count <= 4 ? 0.86 : 0.94));
        const startDeg = count === 6 ? -120 : count === 4 ? -135 : -126;
        const stepDeg = 360 / count;
        items.forEach((item, idx) => {
            const deg = startDeg + idx * stepDeg;
            const rad = (deg * Math.PI) / 180;
            positions.set(item.mac_key, {
                x: cx + Math.cos(rad) * rx,
                y: cy + Math.sin(rad) * ry,
                scale: nodeScale
            });
        });
    } else {
        const innerCount = Math.min(5, Math.floor(count / 2));
        const outerCount = count - innerCount;
        const innerRx = Math.round(txRx * 0.56);
        const innerRy = Math.round(txRy * 0.56);
        const outerRx = Math.round(txRx * 0.98);
        const outerRy = Math.round(txRy * 0.96);
        items.forEach((item, idx) => {
            const isInner = idx < innerCount;
            const ringIdx = isInner ? idx : idx - innerCount;
            const ringTotal = isInner ? innerCount : outerCount;
            const rx = isInner ? innerRx : outerRx;
            const ry = isInner ? innerRy : outerRy;
            const offset = isInner ? -126 : -126 + (180 / ringTotal);
            const deg = offset + (ringIdx * 360) / ringTotal;
            const rad = (deg * Math.PI) / 180;
            positions.set(item.mac_key, {
                x: cx + Math.cos(rad) * rx,
                y: cy + Math.sin(rad) * ry,
                scale: nodeScale
            });
        });
    }
    return positions;
}

function createRadarTxEntry(item) {
    const nodeG = svgEl('g', {
        class: 'tx-node',
        'data-id': item.mac_key,
        'data-state': 'still',
        tabindex: '0',
        role: 'button'
    });

    const innerScaleG = svgEl('g', { class: 'tx-scale-group' });
    const haloCircle = svgEl('circle', { cx: 0, cy: 0, r: 52, class: 'tx-ambient-zone', fill: 'url(#halo-still)' });
    innerScaleG.appendChild(haloCircle);
    innerScaleG.appendChild(svgEl('circle', { cx: 0, cy: 0, r: 38, class: 'tx-fall-pulse' }));
    innerScaleG.appendChild(svgEl('circle', { cx: 0, cy: 0, r: 22, class: 'tx-wave-ring w1' }));
    innerScaleG.appendChild(svgEl('circle', { cx: 0, cy: 0, r: 22, class: 'tx-wave-ring w2' }));
    innerScaleG.appendChild(svgEl('circle', { cx: 0, cy: 0, r: 22, class: 'tx-wave-ring w3' }));
    innerScaleG.appendChild(svgEl('circle', { cx: 0, cy: 0, r: 29, class: 'tx-select-reticle' }));
    innerScaleG.appendChild(svgEl('circle', { cx: 0, cy: 0, r: 22, class: 'tx-core-circle' }));

    const iconG = svgEl('g', { class: 'tx-antenna-icon', transform: 'translate(-11, -11) scale(0.92)' });
    iconG.appendChild(svgEl('path', { d: 'M4.9 16.1C1 12.2 1 5.8 4.9 1.9' }));
    iconG.appendChild(svgEl('path', { d: 'M7.8 13.2a4.5 4.5 0 0 1 0-6.4' }));
    iconG.appendChild(svgEl('circle', { cx: 12, cy: 10, r: 1.8 }));
    iconG.appendChild(svgEl('path', { d: 'M16.2 6.8a4.5 4.5 0 0 1 0 6.4' }));
    iconG.appendChild(svgEl('path', { d: 'M19.1 1.9c3.9 3.9 3.9 10.2 0 14.1' }));
    iconG.appendChild(svgEl('path', { d: 'M12 11.8 L8.5 21 M12 11.8 L15.5 21 M9.7 17.5 H14.3' }));
    innerScaleG.appendChild(iconG);

    const labelG = svgEl('g', { class: 'tx-label-group', transform: 'translate(0, 29)' });
    labelG.appendChild(svgEl('rect', { x: -64, y: 0, width: 128, height: 39, rx: 7, class: 'tx-label-card' }));
    const nameTxt = svgEl('text', { x: -55, y: 15, class: 'tx-label-name' });
    labelG.appendChild(nameTxt);
    labelG.appendChild(svgEl('rect', { x: 11, y: 5, width: 46, height: 14, rx: 4, class: 'tx-label-band-bg' }));
    const bandTxt = svgEl('text', { x: 34, y: 15, 'text-anchor': 'middle', class: 'tx-label-band' });
    labelG.appendChild(bandTxt);
    labelG.appendChild(svgEl('circle', { cx: -51, cy: 29, r: 3, class: 'tx-label-status-dot' }));
    const statusTxt = svgEl('text', { x: -43, y: 32.5, class: 'tx-label-status' });
    labelG.appendChild(statusTxt);

    innerScaleG.appendChild(labelG);
    nodeG.appendChild(innerScaleG);

    const activateNode = () => {
        const cur = nodeG._currentItem;
        if (!cur) return;
        openInspectorPanel();
        if (cur.inCapture) {
            focusDeviceByMac(cur.mac, true);
        } else {
            previewNonCapturingDeviceByMac(cur.mac);
        }
    };

    const toggleNodeTarget = () => {
        const cur = nodeG._currentItem;
        if (!cur) return;
        if (cur.inCapture) {
            removeTargetDeviceByMac(cur.mac);
        } else {
            handleNewDeviceRadarAdd(cur.cli || cur);
        }
    };

    nodeG.addEventListener('click', ev => {
        if (typeof ev.stopPropagation === 'function') ev.stopPropagation();
        activateNode();
    });
    nodeG.addEventListener('dblclick', ev => {
        if (typeof ev.stopPropagation === 'function') ev.stopPropagation();
        if (typeof ev.preventDefault === 'function') ev.preventDefault();
        toggleNodeTarget();
    });
    nodeG.addEventListener('keydown', ev => {
        if (ev.key === 'Enter' || ev.key === ' ') {
            if (typeof ev.preventDefault === 'function') ev.preventDefault();
            activateNode();
        }
    });
    nodeG.addEventListener('mouseenter', ev => {
        const cur = nodeG._currentItem;
        if (!cur) return;
        const stage = document.getElementById('radar-stage');
        const rect = stage && stage.getBoundingClientRect ? stage.getBoundingClientRect() : { left: 0, top: 0 };
        showTxTooltip(cur, nodeG.getAttribute('data-state') || 'still', (ev.clientX || 120) - (rect.left || 0), (ev.clientY || 120) - (rect.top || 0));
    });
    nodeG.addEventListener('mousemove', ev => {
        const stage = document.getElementById('radar-stage');
        const rect = stage && stage.getBoundingClientRect ? stage.getBoundingClientRect() : { left: 0, top: 0 };
        positionTxTooltip((ev.clientX || 120) - (rect.left || 0), (ev.clientY || 120) - (rect.top || 0));
    });
    nodeG.addEventListener('mouseleave', hideTxTooltip);

    return { nodeG, innerScaleG, haloCircle, labelG, nameTxt, bandTxt, statusTxt };
}

function updateRadarTxEntry(entry, item, pos, H, stateKey, isSelected) {
    const meta = RADAR_STATE_META[stateKey] || RADAR_STATE_META.still;
    const bandMeta = getBandDisplayMeta(item.band);
    const fullName = getDeviceDisplayName(item.mac, item.hostname || item.ip || item.mac);
    const shortName = fullName.length > 10 ? `${fullName.slice(0, 9)}…` : fullName;

    entry.nodeG._currentItem = item;
    entry.nodeG.setAttribute('transform', `translate(${pos.x.toFixed(1)}, ${pos.y.toFixed(1)})`);
    entry.innerScaleG.setAttribute('transform', `scale(${pos.scale.toFixed(2)})`);
    entry.nodeG.setAttribute('data-state', stateKey);
    entry.nodeG.setAttribute('aria-label', `${fullName}, ${bandMeta.label}, ${meta.label}`);
    entry.nodeG.classList.toggle('selected', isSelected);

    const nearBottom = pos.y > H - 118;
    entry.labelG.setAttribute('transform', nearBottom ? 'translate(0, -68)' : 'translate(0, 29)');

    entry.haloCircle.setAttribute('fill', meta.halo);
    if (entry.nameTxt.textContent !== shortName) entry.nameTxt.textContent = shortName;
    if (entry.bandTxt.textContent !== bandMeta.label) entry.bandTxt.textContent = bandMeta.label;
    if (entry.statusTxt.textContent !== meta.label) entry.statusTxt.textContent = meta.label;

    if (radarTooltipMac === item.mac_key) {
        renderTxTooltipContent(item, stateKey);
        if (radarTooltipCursor.hasPos) {
            positionTxTooltip(radarTooltipCursor.x, radarTooltipCursor.y);
        }
    }
}

function renderDeviceListTable(items) {
    const drawer = document.getElementById('cfr-advanced-drawer');
    const tbody = document.getElementById('device-table-body');
    if (!drawer || !tbody || drawer.hidden) return;
    const selectedMac = (typeof inspectorTargetMac === 'string' ? inspectorTargetMac : '').toLowerCase();
    tbody.innerHTML = items.map((item, idx) => {
        const isFall = item.inCapture && ((item.tx && item.tx.wave_detected) || window.__fallModelAlarms?.has(item.mac_key));
        const isMoving = item.inCapture && !isFall && item.tx && item.tx.presence_status === 'human_moving';
        const stateKey = !item.inCapture ? 'offline' : isFall ? 'fall' : isMoving ? 'motion' : 'still';
        const meta = RADAR_STATE_META[stateKey] || RADAR_STATE_META.still || { label: ui('Tĩnh', 'Still'), color: '#22D3EE' };
        const stateLabel = !item.inCapture ? ui('Xung quanh', 'Nearby') : meta.label;
        const active = item.inCapture && cfrState.running && item.tx;
        const energyStr = active && Number.isFinite(Number(item.tx.doppler_energy_db)) ? `${Number(item.tx.doppler_energy_db).toFixed(1)} dB` : '—';
        const f90Val = item.tx?.doppler_f90_hz ?? item.tx?.f90_hz ?? item.tx?.doppler_velocity_mps;
        const f90Str = active && Number.isFinite(Number(item.tx.doppler_f90_hz ?? item.tx.f90_hz))
            ? `${Number(item.tx.doppler_f90_hz ?? item.tx.f90_hz).toFixed(1)} Hz`
            : (active && Number.isFinite(Number(f90Val)) ? `${Number(f90Val).toFixed(2)} m/s` : '—');
        const dispName = (typeof getDeviceDisplayName === 'function' ? getDeviceDisplayName(item.mac, item.hostname, item.ip) : null) || item.hostname || `TX ${idx + 1}`;
        const idStr = item.txIdx >= 0 ? `TX-${String(item.txIdx + 1).padStart(2, '0')}` : '—';
        const rssiStr = Number.isFinite(item.rssi) ? `${Math.round(item.rssi)} dBm` : '—';
        return `
            <tr data-table-mac="${item.mac_key}" class="${selectedMac === item.mac_key ? 'selected-row' : ''}">
                <td><strong>${dispName}</strong></td>
                <td class="mono">${idStr}</td>
                <td class="mono">${item.band || 'Wi-Fi'}</td>
                <td class="mono">${item.mac} · ${item.ip || '—'}</td>
                <td class="mono">${rssiStr}</td>
                <td class="mono">${energyStr}</td>
                <td class="mono">${f90Str}</td>
                <td><span class="table-state-pill" style="color:${meta.color}">${stateLabel}</span></td>
                <td>
                    <div class="table-action-group">
                        <button type="button" class="tbl-btn" data-tbl-inspect="${item.mac_key}">${ui('Phân tích', 'Inspect')}</button>
                    </div>
                </td>
            </tr>
        `;
    }).join('');
    tbody.querySelectorAll('tr[data-table-mac]').forEach(tr => {
        tr.onclick = () => {
            const mk = tr.dataset.tableMac;
            const node = document.querySelector(`.tx-node[data-mac="${mk}"]`);
            if (node) node.dispatchEvent(new MouseEvent('click', { bubbles: true }));
            drawer.hidden = true;
            const btn = document.getElementById('cfr-drawer-toggle-btn');
            if (btn) {
                btn.setAttribute('aria-expanded', 'false');
                btn.querySelector('span').textContent = ui('Chi tiết & Danh sách ▾', 'Details & devices ▾');
            }
        };
    });
}

function renderRadarTopology() {
    const svg = document.getElementById('radar-svg');
    const linksLayer = document.getElementById('radar-links-layer');
    const txLayer = document.getElementById('radar-tx-layer');
    if (!svg || !linksLayer || !txLayer) return;

    const metrics = computeRadarLayoutMetrics();
    renderRadarBackdropAndRouter(metrics);

    const clients = getVisibleProberClients(currentProberConfig?.clients);
    const txList = getMultiTxListSnapshot(multiSummaryData);
    const isMulti = cfrState.capture_mode === 'multi';

    const devMap = new Map();
    clients.forEach(c => {
        if (!c.mac) return;
        const mk = c.mac.toLowerCase();
        devMap.set(mk, {
            mac: c.mac,
            mac_key: mk,
            ip: c.ip || '',
            iface: c.iface || '',
            band: inferBandFromClientOrIface(c.band, c.iface) || 'Wi-Fi',
            hostname: c.hostname || '',
            rssi: parseClientRssiNum(c),
            cli: c,
            tx: null,
            txIdx: -1,
            inCapture: false
        });
    });

    if (isMulti) {
        txList.forEach((d, idx) => {
            if (!d.mac) return;
            const mk = d.mac.toLowerCase();
            const existing = devMap.get(mk) || {
                mac: d.mac,
                mac_key: mk,
                ip: d.ip || '',
                iface: d.iface || '',
                band: inferBandFromClientOrIface(d.band, d.iface) || 'Wi-Fi',
                hostname: d.hostname || '',
                rssi: Number(d.rssi_comb_db) || -60,
                cli: null
            };
            existing.tx = d;
            existing.txIdx = idx;
            existing.inCapture = true;
            if (d.ip && !existing.ip) existing.ip = d.ip;
            if (d.hostname && !existing.hostname) existing.hostname = d.hostname;
            devMap.set(mk, existing);
        });
    } else {
        const activeMac = (cfrState.running
            ? (cfrState.target_mac || cfrState.targetMac || '')
            : (cfrState.targetMac || cfrState.target_mac || '')).toLowerCase();
        const activeIp = cfrState.running
            ? (cfrState.target_ip || cfrState.targetIp || '')
            : (currentProberConfig?.target_ip || '');
        for (const [mk, item] of devMap.entries()) {
            const match = activeMac
                ? (mk === activeMac)
                : Boolean(activeIp && activeIp !== 'auto' && (item.ip === activeIp || mk === activeIp.toLowerCase()));
            if (match) {
                item.inCapture = true;
                item.txIdx = 0;
                item.tx = latestFrame ? {
                    mac: item.mac,
                    presence_status: latestFrame.presence_status,
                    wave_detected: latestFrame.wave_detected,
                    doppler_energy_db: latestFrame.doppler_energy_db,
                    doppler_velocity_mps: latestFrame.doppler_velocity_mps,
                    estimated_distance_m: latestFrame.estimated_distance_m,
                    has_data: true
                } : null;
            }
        }
    }

    const items = Array.from(devMap.values());
    const unseen = items.filter(it => !radarSlotOrder.has(it.mac_key)).sort((a, b) => a.mac_key.localeCompare(b.mac_key));
    unseen.forEach(it => radarSlotOrder.set(it.mac_key, radarSlotOrder.size));
    items.sort((a, b) => (radarSlotOrder.get(a.mac_key) ?? 0) - (radarSlotOrder.get(b.mac_key) ?? 0));

    let staticCnt = 0;
    let movingCnt = 0;
    let fallCnt = 0;
    let newCnt = 0;
    items.forEach(x => {
        if (!x.inCapture) newCnt++;
        else if ((x.tx && x.tx.wave_detected) || window.__fallModelAlarms?.has(x.mac_key)) fallCnt++;
        else if (x.tx && x.tx.presence_status === 'human_moving') movingCnt++;
        else staticCnt++;
    });

    const liveCount = isMulti
        ? (multiSummaryData?.fusion?.live_tx_count ?? items.filter(x => x.tx?.live).length)
        : (cfrState.running && latestFrame ? 1 : 0);

    if (radarSvgRouterG && radarSvgRouterG.subText) {
        const prefix = cfrState.running ? `RX · ${ui('Thu CSI', 'Capturing CSI')} (${liveCount}/${staticCnt + movingCnt + fallCnt} TX)` : `RX · ${items.length} ${ui('thiết bị', 'devices')}`;
        if (radarSvgRouterG.subText.textContent !== prefix) {
            radarSvgRouterG.subText.textContent = prefix;
        }
    }

    const rsTotal = document.getElementById('rs-total');
    const rsStatic = document.getElementById('rs-static');
    const rsMoving = document.getElementById('rs-moving');
    const rsFall = document.getElementById('rs-fall');
    const rsNew = document.getElementById('rs-new');
    if (rsTotal) rsTotal.textContent = String(items.length);
    if (rsStatic) rsStatic.textContent = String(staticCnt);
    if (rsMoving) rsMoving.textContent = String(movingCnt);
    if (rsFall) rsFall.textContent = String(fallCnt);
    if (rsNew) rsNew.textContent = String(newCnt);

    renderDeviceListTable(items);

    const activeSet = new Set(items.map(it => it.mac_key));
    for (const [k, entry] of radarTxMap.entries()) {
        if (!activeSet.has(k)) {
            if (typeof entry.nodeG.remove === 'function') entry.nodeG.remove();
            radarTxMap.delete(k);
        }
    }
    for (const [k, entry] of radarLinkMap.entries()) {
        if (!activeSet.has(k)) {
            if (typeof entry.linkG.remove === 'function') entry.linkG.remove();
            radarLinkMap.delete(k);
        }
    }

    if (items.length === 0) {
        linksLayer.replaceChildren();
        txLayer.replaceChildren();
        return;
    }

    const focusLower = (cfrState.running && inspectedPreviewMac)
        ? inspectedPreviewMac.toLowerCase()
        : (isMulti ? (focusedMultiMac || txList[0]?.mac || '') : (cfrState.target_mac || cfrState.targetMac || '')).toLowerCase();

    const positions = computeTxPositions(items, metrics);
    const orderedLinks = [];
    const orderedTx = [];

    items.forEach(item => {
        const pos = positions.get(item.mac_key);
        if (!pos) return;

        let stateKey = 'still';
        if (!item.inCapture) stateKey = 'offline';
        else if ((item.tx && item.tx.wave_detected) || window.__fallModelAlarms?.has(item.mac_key)) stateKey = 'fall';
        else if (item.tx && item.tx.presence_status === 'human_moving') stateKey = 'motion';
        const isSelected = Boolean(inspectorOpen && focusLower && item.mac_key === focusLower);

        let linkEntry = radarLinkMap.get(item.mac_key);
        if (!linkEntry) {
            linkEntry = createRadarLinkEntry(item.mac_key);
            radarLinkMap.set(item.mac_key, linkEntry);
        }
        linkEntry.linkG.setAttribute('data-state', stateKey);
        linkEntry.linkG.classList.toggle('selected', isSelected);
        updateRadarLinkGeometry(linkEntry, pos, metrics.cx, metrics.cy);
        orderedLinks.push(linkEntry.linkG);

        let txEntry = radarTxMap.get(item.mac_key);
        if (!txEntry) {
            txEntry = createRadarTxEntry(item);
            radarTxMap.set(item.mac_key, txEntry);
        }
        updateRadarTxEntry(txEntry, item, pos, metrics.H, stateKey, isSelected);
        orderedTx.push(txEntry.nodeG);
    });

    if (linksLayer.children.length !== orderedLinks.length) {
        linksLayer.replaceChildren(...orderedLinks);
    }
    if (txLayer.children.length !== orderedTx.length) {
        txLayer.replaceChildren(...orderedTx);
    }
}

function updateMultiTxWorkspaceDOM(msData) {
    syncMultiWorkspaceVisibility();
    const txList = getMultiTxListSnapshot(msData);

    // 1. Update Fusion header & KPI strip
    const fusion = msData?.fusion;
    const liveEl = document.getElementById('fusion-live-count');
    const presEl = document.getElementById('fusion-presence-chip');
    const enEl = document.getElementById('fusion-energy-val');
    const moEl = document.getElementById('fusion-motion-val');
    const domEl = document.getElementById('fusion-dominant-val');
    const barEl = document.getElementById('fusion-dom-bar');
    const lblEl = document.getElementById('fusion-dom-labels');

    if (liveEl) {
        const liveCnt = fusion ? fusion.live_tx_count : 0;
        const totCnt = fusion ? fusion.total_tx_count : txList.length;
        liveEl.textContent = `${liveCnt}/${totCnt} TX Live`;
    }
    if (presEl) {
        if (!fusion || txList.length === 0) {
            presEl.textContent = ui('CHỜ DỮ LIỆU', 'WAITING FOR DATA');
            presEl.className = 'motion-chip';
        } else {
            const p = formatMultiPresenceBadge({
                wave_detected: fusion.macro_activity === 'waving',
                macro_activity: fusion.macro_activity,
                presence_status: fusion.presence_status,
                motion_calibrated: fusion.presence_status !== 'calibrating',
                motion_calibration_frames: 0
            });
            presEl.textContent = p.text;
            presEl.className = p.cls;
        }
    }
    if (enEl) enEl.textContent = `${Number(fusion?.energy_db || 0).toFixed(1)} dB`;
    if (moEl) moEl.textContent = Number(fusion?.motion_score || 0).toFixed(3);
    if (domEl) {
        if (fusion && fusion.dominant_mac && Number(fusion.energy_db || 0) >= 0.25) {
            const domIdx = txList.findIndex(t => t.mac && t.mac.toUpperCase() === fusion.dominant_mac.toUpperCase());
            const domItem = domIdx >= 0 ? txList[domIdx] : null;
            const alias = getDeviceAlias(fusion.dominant_mac);
            const prefix = (!alias && domIdx >= 0) ? `TX${domIdx + 1} · ` : '';
            const dispName = alias || fusion.dominant_name || (domItem ? resolveTxHostname(domItem, domIdx) : fusion.dominant_mac);
            domEl.textContent = `${prefix}${dispName}`;
        } else {
            domEl.textContent = '—';
        }
    }
    if (barEl && lblEl) {
        const shares = Array.isArray(fusion?.shares) ? fusion.shares : [];
        if (shares.length === 0) {
            barEl.replaceChildren();
            lblEl.textContent = '—';
        } else {
            if (barEl.children.length !== shares.length) {
                barEl.replaceChildren();
                shares.forEach((s, idx) => {
                    const seg = document.createElement('div');
                    seg.className = 'fusion-dom-seg';
                    seg.style.background = TX_PALETTE[idx % TX_PALETTE.length];
                    barEl.appendChild(seg);
                });
            }
            shares.forEach((s, idx) => {
                if (barEl.children[idx]) {
                    barEl.children[idx].style.width = `${Math.max(0, Math.min(100, Number(s.pct) || 0)).toFixed(1)}%`;
                }
            });
            lblEl.innerHTML = shares.map((s, idx) => {
                const sMac = (s.mac_key || s.mac || '').toLowerCase();
                const txIdx = sMac ? txList.findIndex(t => (t.mac_key || t.mac || '').toLowerCase() === sMac) : idx;
                const useIdx = txIdx >= 0 ? txIdx : idx;
                const col = TX_PALETTE[useIdx % TX_PALETTE.length];
                const txItem = txList[useIdx];
                const txName = txItem ? resolveTxHostname(txItem, useIdx) : `TX${useIdx + 1}`;
                const tagPrefix = getDeviceAlias(txItem?.mac) ? '' : `TX${useIdx + 1} · `;
                return `<span style="color:${col}">${tagPrefix}${escapeHtml(txName)}: ${Number(s.pct || 0).toFixed(0)}%</span>`;
            }).join('');
        }
    }

    // 2. Render compact comparison strip in #multi-tx-grid
    const grid = document.getElementById('multi-tx-grid');
    if (!grid) return;

    const sig = txList.map(t => (t.mac_key || t.mac || '').toLowerCase()).join('|');
    if (sig !== multiLastRenderKey) {
        multiLastRenderKey = sig;
        grid.replaceChildren();
        txList.forEach((d, idx) => {
            const mk = (d.mac_key || d.mac || '').toLowerCase();
            const color = TX_PALETTE[idx % TX_PALETTE.length];
            const card = document.createElement('article');
            card.className = 'multi-tx-card-mini';
            card.dataset.macKey = mk;
            card.innerHTML = `
                <div class="multi-tx-mini-top">
                    <div class="multi-tx-mini-title">
                        <span class="multi-tx-index" data-role="tag" style="background:${color}">TX${idx + 1}</span>
                        <strong data-role="name">${escapeHtml(resolveTxHostname(d, idx))}</strong>
                    </div>
                    <div class="radar-node-label-actions">
                        <button type="button" class="radar-node-rename-btn" data-role="rename" title="${ui('Đặt tên thiết bị', 'Rename device')}">✎</button>
                        <button type="button" class="radar-node-remove-btn" data-role="remove" title="${ui('Xóa khỏi hàng', 'Remove from queue')}">×</button>
                    </div>
                </div>
                <div class="multi-tx-mini-stat" data-role="stat">0.0 dB · ${ui('TĨNH', 'STILL')}</div>
                <div class="multi-tx-mini-bar"><div data-role="bar" style="width:4%;background:${color}"></div></div>
            `;
            card._refs = {
                tagEl: card.querySelector('[data-role="tag"]'),
                nameEl: card.querySelector('[data-role="name"]'),
                statEl: card.querySelector('[data-role="stat"]'),
                barEl: card.querySelector('[data-role="bar"]'),
                renBtn: card.querySelector('[data-role="rename"]'),
                rmBtn: card.querySelector('[data-role="remove"]')
            };
            card.addEventListener('click', () => focusDeviceByMac(d.mac, true));
            if (card._refs.renBtn) {
                card._refs.renBtn.addEventListener('click', ev => {
                    ev.stopPropagation();
                    focusDeviceByMac(d.mac, true);
                    openDeviceRenameForm(d.mac);
                });
            }
            if (card._refs.rmBtn) {
                card._refs.rmBtn.addEventListener('click', ev => {
                    ev.stopPropagation();
                    removeTargetDeviceByMac(d.mac);
                });
            }
            grid.appendChild(card);
        });
    }

    const focusLower = (focusedMultiMac || '').toLowerCase();
    txList.forEach((d, idx) => {
        const mk = (d.mac_key || d.mac || '').toLowerCase();
        const card = grid.children[idx];
        if (!card) return;
        const r = card._refs || {};
        const isFocused = (mk === focusLower) || (!focusLower && idx === 0);
        const isMoving = d.presence_status === 'human_moving' || d.wave_detected;
        const dbVal = Number(d.doppler_energy_db || 0);
        const color = isMoving ? '#ef4444' : TX_PALETTE[idx % TX_PALETTE.length];

        card.classList.toggle('focused-tx', isFocused);
        card.classList.toggle('is-moving', isMoving);
        if (r.tagEl) {
            r.tagEl.textContent = getDeviceShortTag(d.mac, `TX${idx + 1}`);
            r.tagEl.style.background = isMoving ? '#ef4444' : TX_PALETTE[idx % TX_PALETTE.length];
        }
        if (r.nameEl) r.nameEl.textContent = resolveTxHostname(d, idx);
        if (r.statEl) r.statEl.textContent = `${dbVal.toFixed(1)} dB · ${isMoving ? ui('ĐỘNG', 'MOVING') : (d.motion_calibrated ? ui('TĨNH', 'STILL') : ui('HIỆU CHUẨN', 'CALIBRATING'))}`;
        if (r.barEl) {
            r.barEl.style.width = `${Math.max(4, Math.min(100, (dbVal / 30.0) * 100)).toFixed(1)}%`;
            r.barEl.style.background = color;
        }
    });
}

function drawMultiTxCanvases() {
    drawCurrent();
}

async function pollDopplerHeatmap() {
    if (document.hidden || activeView !== 'overview' || (overviewChartMode !== 'heatmap' && overviewChartMode !== 'motion')) return;
    if (dopplerFetchInFlight) return;
    dopplerFetchInFlight = true;
    try {
        const isMulti = (cfrState.capture_mode === 'multi') || (multiSummaryData && Array.isArray(multiSummaryData.devices) && multiSummaryData.devices.length > 1);
        const base = isMulti ? '/api/doppler?all=1&compact=1' : '/api/doppler?compact=1';
        const url = lastDopplerSig ? `${base}&sig=${encodeURIComponent(lastDopplerSig)}` : base;
        const res = await fetch(url);
        if (!res.ok) return;
        const payload = await res.json();
        if (payload && payload.unchanged) {
            if (payload.sig) lastDopplerSig = payload.sig;
            return;
        }
        if (payload && payload.sig) {
            lastDopplerSig = payload.sig;
        }

        let mon = payload;
        if (isMulti && payload && payload.devices && typeof payload.devices === 'object') {
            const normalizedMap = {};
            Object.entries(payload.devices).forEach(([k, v]) => {
                if (k) normalizedMap[String(k).toLowerCase()] = v;
            });
            multiDopplerMap = normalizedMap;
            const focusKey = (focusedMultiMac || '').toLowerCase();
            if (focusKey) {
                mon = multiDopplerMap[focusKey] || null;
            } else {
                const keys = Object.keys(multiDopplerMap);
                mon = keys.length ? multiDopplerMap[keys[0]] : null;
            }
        }
        if (mon) {
            latestDopplerSnapshot = mon;
            if (!(cfrState.running && inspectedPreviewMac)) {
                updateDopplerKpiUI(mon);
            }
        }
        if (cfrState.running && inspectedPreviewMac) return;
        const endT = Number(mon?.end_t ?? -1);
        const ready = Boolean(mon?.ready);
        const multiSig = isMulti ? (payload?.sig || Object.keys(multiDopplerMap).map(k => `${k}:${multiDopplerMap[k]?.end_t ?? ''}`).join('|')) : '';
        if (isMulti) {
            if (multiSig !== lastRenderedMultiSig || !ready) {
                lastRenderedMultiSig = multiSig;
                scheduleRender();
            }
        } else if (endT !== lastRenderedDopplerEndT || ready !== lastRenderedDopplerReady || !ready) {
            lastRenderedDopplerEndT = endT;
            lastRenderedDopplerReady = ready;
            scheduleRender();
        }
    } catch (_) {
    } finally {
        dopplerFetchInFlight = false;
    }
}

function initRadarAndInspectorControls() {
    renderRadarTopology();
    const closeBtn = document.getElementById('inspector-close-btn');
    if (closeBtn && !closeBtn.dataset.bound) {
        closeBtn.dataset.bound = '1';
        closeBtn.addEventListener('click', closeInspectorPanel);
    }
    const stageEl = document.getElementById('radar-stage');
    if (stageEl && !stageEl.dataset.resizeBound) {
        stageEl.dataset.resizeBound = '1';
        if (typeof ResizeObserver !== 'undefined') {
            const ro = new ResizeObserver(() => renderRadarTopology());
            ro.observe(stageEl);
        }
        window.addEventListener('resize', () => renderRadarTopology());
        document.addEventListener('keydown', ev => {
            if (ev.key === 'Escape' && inspectorOpen) {
                const rf = document.getElementById('inspector-rename-form');
                if (rf && !rf.hidden) return;
                closeInspectorPanel();
            }
        });
    }

    const drawerBtn = document.getElementById('cfr-drawer-toggle-btn');
    const drawerEl = document.getElementById('cfr-advanced-drawer');
    if (drawerBtn && drawerEl && !drawerBtn.dataset.bound) {
        drawerBtn.dataset.bound = '1';
        drawerBtn.addEventListener('click', () => {
            const nextHidden = !drawerEl.hidden;
            drawerEl.hidden = nextHidden;
            drawerBtn.setAttribute('aria-expanded', nextHidden ? 'false' : 'true');
            drawerBtn.querySelector('span').textContent = nextHidden
                ? ui('Chi tiết & Danh sách ▾', 'Details & devices ▾')
                : ui('Chi tiết & Danh sách ▴', 'Details & devices ▴');
            if (!nextHidden) renderRadarTopology();
        });
    }

    const autoBtn = document.getElementById('radar-autofocus-btn');
    if (autoBtn && !autoBtn.dataset.bound) {
        autoBtn.dataset.bound = '1';
        autoBtn.addEventListener('click', () => {
            setRadarAutoFocus(!radarAutoFocusEnabled);
            if (radarAutoFocusEnabled && multiSummaryData) {
                maybeAutoFocusMovingTx(multiSummaryData);
                updateInspectorHeaderUI();
                renderRadarTopology();
            }
        });
    }

    const renameForm = document.getElementById('inspector-rename-form');
    const renameInput = document.getElementById('inspector-rename-input');
    const saveBtn = document.getElementById('inspector-rename-save');
    const resetBtn = document.getElementById('inspector-rename-reset');
    const cancelBtn = document.getElementById('inspector-rename-cancel');
    const applyRename = (val) => {
        const targetMac = activeRenameMac || getInspectedDeviceInfo().mac;
        if (targetMac) {
            setDeviceAlias(targetMac, val);
        }
        if (renameForm) renameForm.hidden = true;
        activeRenameMac = '';
        renderRadarTopology();
        updateInspectorHeaderUI();
        updateMultiTxWorkspaceDOM(multiSummaryData);
        renderProberUI(currentProberConfig, true);
        renderCfrUI();
        scheduleRender();
    };
    if (saveBtn && !saveBtn.dataset.bound) {
        saveBtn.dataset.bound = '1';
        saveBtn.addEventListener('click', () => applyRename(renameInput ? renameInput.value : ''));
        if (resetBtn) resetBtn.addEventListener('click', () => applyRename(''));
        if (cancelBtn) cancelBtn.addEventListener('click', () => {
            if (renameForm) renameForm.hidden = true;
            activeRenameMac = '';
        });
        if (renameInput) {
            renameInput.addEventListener('keydown', ev => {
                if (ev.key === 'Enter') {
                    ev.preventDefault();
                    applyRename(renameInput.value);
                } else if (ev.key === 'Escape') {
                    if (renameForm) renameForm.hidden = true;
                    activeRenameMac = '';
                }
            });
        }
    }
}

function initChartModeTabs() {
    overviewChartMode = 'heatmap';
    const chartPanel = document.getElementById('chart-panel');
    if (chartPanel) {
        chartPanel.hidden = false;
        chartPanel.style.display = '';
    }
    updateOverviewChartHeader();
    if (!chartTabsInitialized) {
        chartTabsInitialized = true;
        lastDopplerSig = '';
        pollDopplerHeatmap();
        if (!dopplerPollTimer) {
            dopplerPollTimer = setInterval(pollDopplerHeatmap, 300);
        }
        resizeCanvas();
        scheduleRender();
    }
}

window.addEventListener('DOMContentLoaded', () => {
    initSidebarQr();
    initSidebarQrTabs();
    initChartModeTabs();
    initRadarAndInspectorControls();
    renderRadarTopology();
    updateInspectorHeaderUI();
});
setTimeout(() => {
    initSidebarQr();
    initSidebarQrTabs();
    initChartModeTabs();
    initRadarAndInspectorControls();
    renderRadarTopology();
    updateInspectorHeaderUI();
}, 600);
