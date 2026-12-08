#!/usr/bin/env python3
"""
KPI evaluator and self-contained HTML report generator for edge_csi_daemon benchmarks.
Maps raw measurements from benchmark_edge_csi.py JSON into an intuitive KPI Scorecard,
4 summary Stat Cards, and real-data SVG time-series charts.
"""

import html
import json
import os
import sys


def _get(d, *keys, default=None):
    cur = d
    for k in keys:
        if not isinstance(cur, dict) or k not in cur:
            return default
        cur = cur[k]
    return cur


def evaluate_kpis(report_data, cpu_4core_target=8.0):
    active = report_data.get("active_100hz", {})
    sse = active.get("sse_summary", {})
    proc = active.get("proc_summary", {})
    daemon = proc.get("edge_csi_daemon", {})
    cfr = proc.get("cfr_test_app", {})
    rest = active.get("rest_latency", {})

    csi_hz = sse.get("internal_csi_rate_hz")
    sse_hz = sse.get("steady_fps_hz")
    dt_p50 = _get(sse, "inter_arrival_steady_ms", "p50")
    dt_sigma = _get(sse, "inter_arrival_steady_ms", "stdev")
    dt_max = _get(sse, "inter_arrival_steady_ms", "max")

    cpu4_mean = _get(daemon, "cpu_4core_pct", "mean")
    cpu1_mean = _get(daemon, "cpu_1core_pct", "mean")
    cpu4_max = _get(daemon, "cpu_4core_pct", "max")
    cpu1_max = _get(daemon, "cpu_1core_pct", "max")

    cfr4_mean = _get(cfr, "cpu_4core_pct", "mean")
    cfr1_mean = _get(cfr, "cpu_1core_pct", "mean")
    sys_idle = _get(proc, "system_idle_pct", "mean")

    rss_kb_max = _get(daemon, "rss_kb", "max")
    delta_rss_kb = daemon.get("delta_rss_kb")

    wire_kbps = sse.get("sse_wire_kbps")
    json_b_mean = _get(sse, "json_bytes", "mean")
    rest_cfr_ms = _get(rest, "/api/cfr", "latency_ms", "mean")

    period_ms = _get(report_data, "config", "period_ms", default=10)
    target_hz = round(1000.0 / period_ms, 1) if period_ms else 100.0

    rows = []

    def add_row(group, name, target_text, actual_text, passed, explain):
        rows.append({
            "group": group,
            "name": name,
            "target": target_text,
            "actual": actual_text,
            "passed": passed,
            "explain": explain,
        })

    # Group 1: CSI & SSE Pipeline
    add_row(
        "Đường ống dữ liệu CSI & SSE",
        "Tốc độ xử lý CSI nội bộ (qua sse_id)",
        f"≥ 80.0 Hz (đặt {target_hz:.0f} Hz)",
        f"{csi_hz:.1f} Hz" if csi_hz is not None else "N/A",
        (csi_hz is not None and csi_hz >= 80.0),
        "Số khung CSI thực tế daemon bóc tách mỗi giây từ chip Wi-Fi.",
    )
    add_row(
        "",
        "Tần số luồng Web SSE (/events)",
        "≥ 45.0 Hz (tối đa 50 FPS)",
        f"{sse_hz:.1f} Hz" if sse_hz is not None else "N/A",
        (sse_hz is not None and sse_hz >= 45.0),
        "Số khung đẩy ra trình duyệt mỗi giây (WebServer chủ động tiết lưu 20 ms/khung).",
    )
    add_row(
        "",
        "Khoảng cách khung hình trung vị SSE (Median Δt)",
        "18.0 – 25.0 ms",
        f"{dt_p50:.1f} ms" if dt_p50 is not None else "N/A",
        (dt_p50 is not None and 18.0 <= dt_p50 <= 25.0),
        "Khoảng chờ chuẩn giữa 2 lần đẩy dữ liệu lên web (lý tưởng ~20 ms).",
    )
    add_row(
        "",
        "Độ giật thời gian SSE (Jitter σ)",
        "≤ 5.0 ms",
        f"{dt_sigma:.2f} ms" if dt_sigma is not None else "N/A",
        (dt_sigma is not None and dt_sigma <= 5.0),
        "Độ lệch chuẩn của Δt — càng nhỏ thì biểu đồ sóng thở trên web càng mượt.",
    )
    add_row(
        "",
        "Khoảng cách khung hình lớn nhất SSE (Max Δt)",
        "≤ 80.0 ms",
        f"{dt_max:.1f} ms" if dt_max is not None else "N/A",
        (dt_max is not None and dt_max <= 80.0),
        "Độ trễ khựng lâu nhất từng xảy ra giữa 2 khung liên tiếp.",
    )

    # Group 2: Router Hardware Resources
    cpu1_target = cpu_4core_target * 4.0
    add_row(
        "Tài nguyên phần cứng Router",
        "Tải CPU daemon (edge_csi_daemon) trung bình",
        f"≤ {cpu_4core_target:.1f}% (4 nhân) / ≤ {cpu1_target:.0f}% (1 nhân)",
        f"{cpu4_mean:.2f}% ({cpu1_mean:.1f}% / 1 nhân)" if cpu4_mean is not None else "N/A",
        (cpu4_mean is not None and cpu4_mean <= cpu_4core_target),
        "Tỷ lệ chiếm CPU toàn router 4 nhân (trong ngoặc là quy đổi trên 1 nhân xử lý).",
    )
    add_row(
        "",
        "Tải CPU daemon (Đỉnh Max)",
        f"≤ {cpu_4core_target * 1.5:.1f}% (4 nhân)",
        f"{cpu4_max:.2f}% ({cpu1_max:.1f}% / 1 nhân)" if cpu4_max is not None else "N/A",
        (cpu4_max is not None and cpu4_max <= cpu_4core_target * 1.5),
        "Mức đỉnh CPU cao nhất của daemon trong lúc thu 100 Hz.",
    )
    add_row(
        "",
        "Tải CPU tiến trình thu cfr_test_app",
        "≤ 2.0% (4 nhân)",
        f"{cfr4_mean:.2f}% ({cfr1_mean:.1f}% / 1 nhân)" if cfr4_mean is not None else "N/A",
        (cfr4_mean is not None and cfr4_mean <= 2.0),
        "Chi phí CPU của tiến trình kích hoạt driver thu gói tin từ phần cứng.",
    )
    add_row(
        "",
        "CPU Router rảnh rỗi (System Idle)",
        "≥ 80.0%",
        f"{sys_idle:.1f}%" if sys_idle is not None else "N/A",
        (sys_idle is not None and sys_idle >= 80.0),
        "Công suất CPU còn trống cho Wi-Fi/NAT và các tác vụ khác của router.",
    )
    rss_mb = (rss_kb_max / 1024.0) if rss_kb_max is not None else None
    add_row(
        "",
        "Bộ nhớ RAM chiếm dụng thực tế (VmRSS)",
        "≤ 10.0 MB",
        f"{rss_mb:.2f} MB ({rss_kb_max} kB)" if rss_mb is not None else "N/A",
        (rss_mb is not None and rss_mb <= 10.0),
        "Dung lượng RAM thật mà edge_csi_daemon đang dùng trên tổng ~907 MB của router.",
    )
    delta_mb = (delta_rss_kb / 1024.0) if delta_rss_kb is not None else None
    add_row(
        "",
        "Độ biến thiên bộ nhớ RAM (ΔRSS)",
        "≤ 0.50 MB (Không rò rỉ)",
        f"{delta_mb:+.2f} MB ({delta_rss_kb:+d} kB)" if delta_mb is not None else "N/A",
        (delta_mb is not None and abs(delta_mb) <= 0.50),
        "Mức tăng RAM từ đầu đến cuối phiên Active (kiểm tra rò rỉ bộ nhớ).",
    )

    # Group 3: Network & Web Server
    wire_mbps = (wire_kbps / 1000.0) if wire_kbps is not None else None
    add_row(
        "Mạng & Web Server",
        "Băng thông luồng sự kiện Web SSE",
        "≤ 2.00 Mbps",
        f"{wire_mbps:.2f} Mbps ({wire_kbps:.1f} kbps)" if wire_mbps is not None else "N/A",
        (wire_mbps is not None and wire_mbps <= 2.0),
        "Băng thông LAN truyền liên tục từ router tới 1 trình duyệt đang mở.",
    )
    json_kb = (json_b_mean / 1024.0) if json_b_mean is not None else None
    add_row(
        "",
        "Kích thước gói tin JSON trung bình",
        "≤ 4.0 KB",
        f"{json_kb:.2f} KB ({json_b_mean:.0f} B)" if json_kb is not None else "N/A",
        (json_kb is not None and json_kb <= 4.0),
        "Dung lượng mỗi gói JSON (đã tối ưu gọn nhẹ so với bản 8-12 KB trước đây).",
    )
    add_row(
        "",
        "Độ trễ phản hồi REST API (/api/cfr)",
        "≤ 5.0 ms (trung bình)",
        f"{rest_cfr_ms:.2f} ms" if rest_cfr_ms is not None else "N/A",
        (rest_cfr_ms is not None and rest_cfr_ms <= 5.0),
        "Thời gian router trả lời lệnh HTTP khi đang bận thu 100 Hz.",
    )

    return rows


def print_kpi_table(kpis):
    passed_cnt = sum(1 for r in kpis if r["passed"])
    total_cnt = len(kpis)
    headers = ("Nhóm chỉ số", "Tên chỉ số đo đạc", "Tiêu chuẩn mục tiêu", "Kết quả thực tế", "Đánh giá")
    table_rows = []
    for r in kpis:
        status = "ĐẠT CHUẨN" if r["passed"] else "CẦN CẢI TIẾN"
        table_rows.append((r["group"], r["name"], r["target"], r["actual"], status))

    widths = [max(len(headers[i]), *(len(row[i]) for row in table_rows)) for i in range(5)]
    sep_len = sum(widths) + 12
    print("\n" + "=" * sep_len)
    print(f" BẢNG ĐIỂM ĐỐI SOÁT HIỆU NĂNG THỰC TẾ (KPI SCORECARD) - ĐẠT {passed_cnt}/{total_cnt} CHỈ TIÊU")
    print("=" * sep_len)
    print(" | ".join(headers[i].ljust(widths[i]) for i in range(5)))
    print("-" * sep_len)
    for row in table_rows:
        print(" | ".join(row[i].ljust(widths[i]) for i in range(5)))
    print("=" * sep_len + "\n")


def _svg_dt_chart(dt_vals, target_ms=20.0):
    if not dt_vals or len(dt_vals) < 2:
        return (
            '<div class="callout callout-info">Dữ liệu chuỗi thời gian Δt chưa có trong file JSON này '
            '(hãy chạy lại <code>benchmark_edge_csi.py</code> bản mới để thu chuỗi vẽ biểu đồ).</div>'
        )
    w, h = 840, 220
    pad_l, pad_r, pad_t, pad_b = 58, 25, 24, 34
    plot_w = w - pad_l - pad_r
    plot_h = h - pad_t - pad_b
    y_max = max(45.0, max(dt_vals) * 1.12)
    n = len(dt_vals)
    pts = []
    for i, val in enumerate(dt_vals):
        x = pad_l + (i / (n - 1)) * plot_w
        y = pad_t + plot_h - (min(val, y_max) / y_max) * plot_h
        pts.append(f"{x:.1f},{y:.1f}")
    y_target = pad_t + plot_h - (target_ms / y_max) * plot_h
    y_mid = pad_t + plot_h * 0.5
    return f"""
    <div class="svg-container">
      <svg width="{w}" height="{h}" viewBox="0 0 {w} {h}">
        <rect x="{pad_l}" y="{pad_t}" width="{plot_w}" height="{plot_h}" fill="#ffffff" stroke="#dadce0" stroke-width="1"/>
        <line x1="{pad_l}" y1="{y_mid:.1f}" x2="{pad_l + plot_w}" y2="{y_mid:.1f}" stroke="#e8eaed" stroke-dasharray="2,2"/>
        <line x1="{pad_l}" y1="{y_target:.1f}" x2="{pad_l + plot_w}" y2="{y_target:.1f}" stroke="#137333" stroke-width="1.5" stroke-dasharray="5,3"/>
        <text x="{pad_l + plot_w - 6}" y="{y_target - 5:.1f}" font-size="10.5" font-weight="600" fill="#137333" text-anchor="end">Nhịp mục tiêu Web SSE: {target_ms:.0f} ms (50 FPS)</text>
        <polyline points="{' '.join(pts)}" fill="none" stroke="#1a73e8" stroke-width="1.7"/>
        <text x="{pad_l - 8}" y="{pad_t + 8}" font-size="10.5" fill="#5f6368" text-anchor="end">{y_max:.0f} ms</text>
        <text x="{pad_l - 8}" y="{y_mid + 4:.1f}" font-size="10.5" fill="#5f6368" text-anchor="end">{y_max/2:.0f} ms</text>
        <text x="{pad_l - 8}" y="{pad_t + plot_h}" font-size="10.5" fill="#5f6368" text-anchor="end">0 ms</text>
        <text x="{pad_l}" y="{h - 10}" font-size="10.5" fill="#5f6368">Khung 1</text>
        <text x="{pad_l + plot_w}" y="{h - 10}" font-size="10.5" fill="#5f6368" text-anchor="end">Khung {n}</text>
      </svg>
    </div>"""


def _svg_cpu_chart(proc_series):
    if not proc_series or len(proc_series) < 2:
        return (
            '<div class="callout callout-info">Dữ liệu chuỗi thời gian CPU theo giây chưa có trong file JSON này '
            '(hãy chạy lại <code>benchmark_edge_csi.py</code> bản mới để thu chuỗi vẽ biểu đồ).</div>'
        )
    w, h = 840, 220
    pad_l, pad_r, pad_t, pad_b = 58, 25, 24, 34
    plot_w = w - pad_l - pad_r
    plot_h = h - pad_t - pad_b
    n = len(proc_series)
    busy_vals = [max(0.0, 100.0 - float(p["sys_idle_pct"])) for p in proc_series]
    d4_vals = [float(p["daemon_cpu_4core_pct"]) for p in proc_series]
    d1_vals = [float(p["daemon_cpu_1core_pct"]) for p in proc_series]
    y_max = max(35.0, max(d1_vals) * 1.15, max(busy_vals) * 1.15)

    def build_pts(vals):
        pts = []
        for i, v in enumerate(vals):
            x = pad_l + (i / (n - 1)) * plot_w
            y = pad_t + plot_h - (min(v, y_max) / y_max) * plot_h
            pts.append(f"{x:.1f},{y:.1f}")
        return " ".join(pts)

    y_20 = pad_t + plot_h - (20.0 / y_max) * plot_h
    return f"""
    <div class="svg-container">
      <svg width="{w}" height="{h}" viewBox="0 0 {w} {h}">
        <rect x="{pad_l}" y="{pad_t}" width="{plot_w}" height="{plot_h}" fill="#ffffff" stroke="#dadce0" stroke-width="1"/>
        <line x1="{pad_l}" y1="{y_20:.1f}" x2="{pad_l + plot_w}" y2="{y_20:.1f}" stroke="#fce8e6" stroke-width="1.2" stroke-dasharray="4,3"/>
        <polyline points="{build_pts(d1_vals)}" fill="none" stroke="#fbbc04" stroke-width="1.6" stroke-dasharray="4,2"/>
        <polyline points="{build_pts(busy_vals)}" fill="none" stroke="#34a853" stroke-width="1.8"/>
        <polyline points="{build_pts(d4_vals)}" fill="none" stroke="#1a73e8" stroke-width="2.1"/>
        <text x="{pad_l - 8}" y="{pad_t + 8}" font-size="10.5" fill="#5f6368" text-anchor="end">{y_max:.0f}%</text>
        <text x="{pad_l - 8}" y="{y_20 + 4:.1f}" font-size="10.5" fill="#5f6368" text-anchor="end">20%</text>
        <text x="{pad_l - 8}" y="{pad_t + plot_h}" font-size="10.5" fill="#5f6368" text-anchor="end">0%</text>
        <text x="{pad_l}" y="{h - 10}" font-size="10.5" fill="#5f6368">Giây 1</text>
        <text x="{pad_l + plot_w}" y="{h - 10}" font-size="10.5" fill="#5f6368" text-anchor="end">Giây {n}</text>
        <g transform="translate({pad_l + 10}, {pad_t + 12})" font-size="10.5">
          <rect x="0" y="-8" width="12" height="3" fill="#1a73e8"/><text x="16" y="-4" fill="#202124">CPU edge_csi_daemon (toàn máy 4 nhân)</text>
          <rect x="255" y="-8" width="12" height="3" fill="#34a853"/><text x="271" y="-4" fill="#202124">Tổng tải toàn Router (100% - Idle)</text>
          <rect x="495" y="-8" width="12" height="3" fill="#fbbc04"/><text x="511" y="-4" fill="#202124">CPU daemon (quy đổi 1 nhân)</text>
        </g>
      </svg>
    </div>"""


def render_html_report(report_data, out_html_path, cpu_4core_target=8.0):
    kpis = evaluate_kpis(report_data, cpu_4core_target=cpu_4core_target)
    passed_cnt = sum(1 for r in kpis if r["passed"])
    total_cnt = len(kpis)

    active = report_data.get("active_100hz", {})
    idle = report_data.get("idle", {})
    sse = active.get("sse_summary", {})
    proc = active.get("proc_summary", {})
    daemon = proc.get("edge_csi_daemon", {})
    rest_act = active.get("rest_latency", {})
    target = report_data.get("target_client", {})
    cfg = report_data.get("config", {})
    cleanup = report_data.get("cleanup", {})

    csi_hz = sse.get("internal_csi_rate_hz")
    sse_hz = sse.get("steady_fps_hz")
    dt_sigma = _get(sse, "inter_arrival_steady_ms", "stdev")
    cpu4 = _get(daemon, "cpu_4core_pct", "mean")
    cpu1 = _get(daemon, "cpu_1core_pct", "mean")
    rss_kb = _get(daemon, "rss_kb", "max")
    delta_rss_kb = daemon.get("delta_rss_kb")
    rss_mb = (rss_kb / 1024.0) if rss_kb is not None else None
    delta_mb = (delta_rss_kb / 1024.0) if delta_rss_kb is not None else None

    sys_lines = report_data.get("system_info_raw", "").splitlines()
    board_name = sys_lines[1] if len(sys_lines) > 1 else "Qualcomm IPQ5210 ARM64"
    measured_at = report_data.get("measured_at_iso", "")
    active_span = sse.get("all_span_s") or cfg.get("active_sec")
    frame_cnt = sse.get("event_count", 0)
    internal_cnt = sse.get("internal_csi_frames_steady", 0)

    table_rows_html = []
    for r in kpis:
        badge_cls = "badge-green" if r["passed"] else "badge-yellow"
        badge_lbl = "Đạt chuẩn" if r["passed"] else "Cần cải tiến"
        grp_html = f"<strong>{html.escape(r['group'])}</strong>" if r["group"] else ""
        table_rows_html.append(
            f"""        <tr>
          <td>{grp_html}</td>
          <td><div><strong>{html.escape(r['name'])}</strong></div><div class="sub-note">{html.escape(r['explain'])}</div></td>
          <td style="text-align: center;">{html.escape(r['target'])}</td>
          <td style="text-align: center;"><strong>{html.escape(r['actual'])}</strong></td>
          <td style="text-align: center;"><span class="badge {badge_cls}">{badge_lbl}</span></td>
        </tr>"""
        )

    dt_chart_html = _svg_dt_chart(sse.get("dt_sample_ms", []), target_ms=20.0)
    cpu_chart_html = _svg_cpu_chart(proc.get("series", []))

    idle_cpu4 = _get(idle, "proc_summary", "edge_csi_daemon", "cpu_4core_pct", "mean")
    idle_rss_kb = _get(idle, "proc_summary", "edge_csi_daemon", "rss_kb", "max")
    h_ms = _get(rest_act, "/health.json", "latency_ms", "mean")
    l_ms = _get(rest_act, "/latest_csi.json", "latency_ms", "mean")
    cfr_after = _get(cleanup, "cfr_status_after", "running")

    doc = f"""<!DOCTYPE html>
<html lang="vi">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>Báo Cáo Đo Lường Hiệu Năng Thực Tế — edge_csi_daemon</title>
  <style>
:root {{
  --primary: #1a73e8;
  --primary-dark: #1557b0;
  --text-main: #202124;
  --text-muted: #5f6368;
  --bg-page: #f8f9fa;
  --card-bg: #ffffff;
  --border-color: #dadce0;
  --tag-green-bg: #e6f4ea;
  --tag-green-text: #137333;
  --tag-green-border: #ceead6;
  --tag-yellow-bg: #fef7e0;
  --tag-yellow-text: #b06000;
  --tag-yellow-border: #feefc3;
  --tag-blue-bg: #e8f0fe;
  --tag-blue-text: #1a73e8;
  --tag-blue-border: #d2e3fc;
}}
* {{ box-sizing: border-box; margin: 0; padding: 0; }}
body {{
  font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, Arial, sans-serif;
  line-height: 1.55;
  color: var(--text-main);
  background-color: var(--bg-page);
  padding: 24px 16px;
}}
.container {{
  max-width: 1020px;
  margin: 0 auto;
  background: var(--card-bg);
  padding: 32px 40px;
  border-radius: 10px;
  box-shadow: 0 1px 3px rgba(60,64,67,0.12), 0 4px 8px rgba(60,64,67,0.04);
  border: 1px solid var(--border-color);
}}
.header {{
  border-bottom: 2px solid var(--primary);
  padding-bottom: 16px;
  margin-bottom: 24px;
}}
.header h1 {{
  font-size: 22px;
  font-weight: 700;
  color: #1a1a1a;
  margin-bottom: 12px;
}}
.meta-box {{
  background: #f1f3f4;
  padding: 12px 16px;
  border-radius: 6px;
  font-size: 13px;
  color: #3c4043;
  display: grid;
  grid-template-columns: repeat(auto-fit, minmax(260px, 1fr));
  gap: 8px;
}}
.meta-item strong {{ color: #1a1a1a; }}
h2 {{
  font-size: 18px;
  font-weight: 700;
  color: var(--primary-dark);
  margin: 28px 0 14px 0;
  padding-bottom: 6px;
  border-bottom: 1px solid var(--border-color);
}}
.stat-grid {{
  display: grid;
  grid-template-columns: repeat(auto-fit, minmax(200px, 1fr));
  gap: 14px;
  margin: 16px 0 22px 0;
}}
.stat-card {{
  background: #ffffff;
  border: 1px solid var(--border-color);
  border-radius: 8px;
  padding: 15px 12px;
  text-align: center;
  box-shadow: 0 1px 2px rgba(0,0,0,0.04);
}}
.stat-value {{
  font-size: 22px;
  font-weight: 700;
  color: var(--primary);
  margin: 6px 0;
}}
.stat-label {{
  font-size: 11.5px;
  color: var(--text-muted);
  text-transform: uppercase;
  font-weight: 600;
}}
.stat-sub {{
  font-size: 12px;
  color: #137333;
  font-weight: 500;
}}
.table-container {{ overflow-x: auto; margin: 14px 0 20px 0; }}
table {{ width: 100%; border-collapse: collapse; font-size: 13.5px; text-align: left; }}
th, td {{ padding: 10px 12px; border: 1px solid var(--border-color); vertical-align: middle; }}
th {{ background-color: #f1f3f4; font-weight: 600; color: #202124; }}
tr:nth-child(even) {{ background-color: #fafbfc; }}
.sub-note {{ font-size: 11.8px; color: var(--text-muted); margin-top: 2px; }}
.badge {{
  display: inline-block;
  padding: 3px 10px;
  border-radius: 4px;
  font-size: 12px;
  font-weight: 600;
  white-space: nowrap;
}}
.badge-green {{ background: var(--tag-green-bg); color: var(--tag-green-text); border: 1px solid var(--tag-green-border); }}
.badge-yellow {{ background: var(--tag-yellow-bg); color: var(--tag-yellow-text); border: 1px solid var(--tag-yellow-border); }}
.callout {{
  padding: 12px 16px;
  border-radius: 6px;
  margin: 14px 0;
  font-size: 13.5px;
  border-left: 4px solid;
}}
.callout-info {{ background: var(--tag-blue-bg); border-color: var(--primary); color: #174ea6; }}
.callout-success {{ background: var(--tag-green-bg); border-color: #34a853; color: #0d652d; }}
.figure-box {{
  border: 1px solid var(--border-color);
  border-radius: 8px;
  padding: 16px;
  margin: 16px 0;
  background: #ffffff;
}}
.figure-title {{ font-weight: 700; font-size: 14px; color: #202124; margin-bottom: 10px; }}
.figure-caption {{ font-size: 12.5px; color: var(--text-muted); margin-top: 8px; }}
.svg-container {{ overflow-x: auto; text-align: center; }}
  </style>
</head>
<body>
<div class="container">
  <div class="header">
    <h1>Báo Cáo Đo Lường &amp; Đánh Giá: Hiệu Năng Hệ Thống (KPI Scorecard)</h1>
    <div class="meta-box">
      <div class="meta-item"><strong>Thiết bị đo:</strong> {html.escape(board_name)} (4 nhân ARM64)</div>
      <div class="meta-item"><strong>Thời điểm đo:</strong> {html.escape(measured_at)}</div>
      <div class="meta-item"><strong>Client Wi-Fi 5GHz:</strong> {html.escape(str(target.get('hostname')))} ({html.escape(str(target.get('ip')))}, {html.escape(str(target.get('signal_dbm')))})</div>
      <div class="meta-item"><strong>Thời lượng Active:</strong> {active_span} s ({frame_cnt} khung SSE / {internal_cnt} khung CSI nội bộ)</div>
    </div>
  </div>

  <div class="callout callout-success">
    <strong>Tổng kết nhanh:</strong> Đạt <strong>{passed_cnt}/{total_cnt}</strong> chỉ tiêu hiệu năng KPI ở chế độ thu <strong>{round(1000/cfg.get('period_ms', 10)) if cfg.get('period_ms') else 100} Hz</strong> (kênh 80 MHz, đẩy web SSE giới hạn <strong>50 FPS</strong>). Trạng thái router sau đo: <code>running={cfr_after}</code>.
  </div>

  <h2>1. Tóm Tắt Số Liệu Đo Kiểm Thực Tế</h2>
  <div class="stat-grid">
    <div class="stat-card">
      <div class="stat-label">Tốc Độ CSI / SSE</div>
      <div class="stat-value">{f'{csi_hz:.1f}' if csi_hz is not None else 'N/A'} / {f'{sse_hz:.1f}' if sse_hz is not None else 'N/A'} Hz</div>
      <div class="stat-sub">Nội bộ ~100 Hz • Web SSE ~50 FPS</div>
    </div>
    <div class="stat-card">
      <div class="stat-label">Độ Giật Web SSE (Jitter σ)</div>
      <div class="stat-value">{f'{dt_sigma:.2f} ms' if dt_sigma is not None else 'N/A'}</div>
      <div class="stat-sub">Mục tiêu ≤ 5.0 ms</div>
    </div>
    <div class="stat-card">
      <div class="stat-label">Tải CPU Daemon (4 Nhân)</div>
      <div class="stat-value">{f'{cpu4:.2f}%' if cpu4 is not None else 'N/A'}</div>
      <div class="stat-sub">{f'{cpu1:.1f}% nếu tính trên 1 nhân' if cpu1 is not None else ''}</div>
    </div>
    <div class="stat-card">
      <div class="stat-label">Bộ Nhớ RAM (VmRSS)</div>
      <div class="stat-value">{f'{rss_mb:.2f} MB' if rss_mb is not None else 'N/A'}</div>
      <div class="stat-sub">Biến thiên ΔRSS: {f'{delta_mb:+.2f} MB' if delta_mb is not None else 'N/A'}</div>
    </div>
  </div>

  <h2>2. Bảng Điểm Đối Soát Hiệu Năng Thực Tế (KPI Evaluation Scorecard)</h2>
  <div class="table-container">
    <table>
      <thead>
        <tr>
          <th style="width: 19%;">Nhóm chỉ số</th>
          <th style="width: 34%;">Tên chỉ số đo đạc</th>
          <th style="width: 19%; text-align: center;">Tiêu chuẩn mục tiêu</th>
          <th style="width: 16%; text-align: center;">Kết quả thực tế</th>
          <th style="width: 12%; text-align: center;">Đánh giá</th>
        </tr>
      </thead>
      <tbody>
{chr(10).join(table_rows_html)}
      </tbody>
    </table>
  </div>

  <div class="callout callout-info">
    <strong>So sánh nhanh Idle → Active &amp; API khác:</strong> Khi nghỉ (Idle), <code>edge_csi_daemon</code> chỉ tốn <strong>{f'{idle_cpu4:.2f}%' if idle_cpu4 is not None else 'N/A'}</strong> CPU (4 nhân) và <strong>{f'{idle_rss_kb} kB' if idle_rss_kb is not None else 'N/A'}</strong> RAM. Độ trễ các API khác khi đang thu: <code>/health.json</code> = <strong>{f'{h_ms:.2f} ms' if h_ms is not None else 'N/A'}</strong>, <code>/latest_csi.json</code> = <strong>{f'{l_ms:.2f} ms' if l_ms is not None else 'N/A'}</strong>.
  </div>

  <h2>3. Biểu Đồ Độ Ổn Định Khung Hình Web SSE (Δt Real-time)</h2>
  <div class="figure-box">
    <div class="figure-title">Khoảng Cách Thời Gian Giữa Hai Khung SSE Liên Tiếp (Δt ms)</div>
    {dt_chart_html}
    <div class="figure-caption">Đường nét đứt màu xanh lá đánh dấu mốc lý tưởng 20 ms (~50 FPS) theo thiết kế bộ tiết lưu <code>kPaceMs = 20</code> của WebServer.</div>
  </div>

  <h2>4. Biểu Đồ Mức Chiếm CPU Trên Router Theo Từng Giây</h2>
  <div class="figure-box">
    <div class="figure-title">Tải CPU Thực Tế Đo Từ <code>/proc/stat</code> &amp; <code>/proc/&lt;pid&gt;/stat</code> Trong Pha Thu Active</div>
    {cpu_chart_html}
    <div class="figure-caption">Đường xanh dương là CPU thực của <code>edge_csi_daemon</code> tính trên tổng 4 nhân của IPQ5210; đường vàng là tỷ lệ tính trên 1 nhân xử lý chính.</div>
  </div>
</div>
</body>
</html>
"""
    os.makedirs(os.path.dirname(os.path.abspath(out_html_path)), exist_ok=True)
    with open(out_html_path, "w", encoding="utf-8") as f:
        f.write(doc)
    return kpis


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("Usage: render_kpi_html.py <perf_json> [out_html] [cpu_4core_target]")
        sys.exit(1)
    in_json = sys.argv[1]
    out_html = sys.argv[2] if len(sys.argv) >= 3 else os.path.join(os.path.dirname(in_json), "BAO_CAO_KPI_MOI_NHAT.html")
    cpu_tgt = float(sys.argv[3]) if len(sys.argv) >= 4 else 8.0
    with open(in_json, "r", encoding="utf-8") as f:
        data = json.load(f)
    kpis = render_html_report(data, out_html, cpu_4core_target=cpu_tgt)
    print_kpi_table(kpis)
    print(f"HTML saved to: {out_html}")
