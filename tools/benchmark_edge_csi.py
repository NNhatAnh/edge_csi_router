#!/usr/bin/env python3
"""
Real-world performance benchmark for edge_csi_daemon on OpenWrt router (192.168.10.1).
Collects synchronized router /proc telemetry (via persistent SSH) and HTTP/SSE metrics
across Idle and Active 100 Hz CFR Capture phases, then stops capture cleanly.
"""

import argparse
import json
import math
import os
import re
import socket
import statistics
import subprocess
import sys
import threading
import time
import urllib.request
from datetime import datetime, timezone

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from render_kpi_html import print_kpi_table, render_html_report


def percentile(sorted_vals, p):
    if not sorted_vals:
        return None
    if len(sorted_vals) == 1:
        return sorted_vals[0]
    idx = (len(sorted_vals) - 1) * (p / 100.0)
    lo = math.floor(idx)
    hi = math.ceil(idx)
    if lo == hi:
        return sorted_vals[lo]
    return sorted_vals[lo] + (sorted_vals[hi] - sorted_vals[lo]) * (idx - lo)


def summarize(vals):
    if not vals:
        return {"n": 0}
    s = sorted(vals)
    return {
        "n": len(s),
        "min": round(s[0], 4),
        "p50": round(percentile(s, 50), 4),
        "mean": round(statistics.fmean(s), 4),
        "p95": round(percentile(s, 95), 4),
        "p99": round(percentile(s, 99), 4),
        "max": round(s[-1], 4),
        "stdev": round(statistics.pstdev(s), 4) if len(s) > 1 else 0.0,
    }


def http_get_timed(host, port, path, timeout=5.0):
    t0 = time.perf_counter()
    req = (
        f"GET {path} HTTP/1.1\r\n"
        f"Host: {host}:{port}\r\n"
        f"Connection: close\r\n\r\n"
    ).encode("utf-8")
    sock = socket.create_connection((host, port), timeout=timeout)
    try:
        sock.sendall(req)
        chunks = []
        while True:
            data = sock.recv(65536)
            if not data:
                break
            chunks.append(data)
    finally:
        sock.close()
    elapsed_ms = (time.perf_counter() - t0) * 1000.0
    raw = b"".join(chunks)
    sep = raw.find(b"\r\n\r\n")
    if sep < 0:
        raise RuntimeError(f"Malformed HTTP response from {path}")
    header_text = raw[:sep].decode("utf-8", errors="replace")
    body_bytes = raw[sep + 4 :]
    status_line = header_text.splitlines()[0]
    status_code = int(status_line.split()[1])
    return status_code, body_bytes, elapsed_ms


def http_post_single_packet(host, port, path, payload_dict, timeout=8.0):
    body_bytes = json.dumps(payload_dict, separators=(",", ":")).encode("utf-8")
    header_bytes = (
        f"POST {path} HTTP/1.1\r\n"
        f"Host: {host}:{port}\r\n"
        f"Content-Type: application/json\r\n"
        f"Content-Length: {len(body_bytes)}\r\n"
        f"Connection: close\r\n\r\n"
    ).encode("utf-8")
    packet = header_bytes + body_bytes
    t0 = time.perf_counter()
    sock = socket.create_connection((host, port), timeout=timeout)
    try:
        sock.sendall(packet)
        chunks = []
        while True:
            data = sock.recv(65536)
            if not data:
                break
            chunks.append(data)
    finally:
        sock.close()
    elapsed_ms = (time.perf_counter() - t0) * 1000.0
    raw = b"".join(chunks)
    sep = raw.find(b"\r\n\r\n")
    if sep < 0:
        raise RuntimeError(f"Malformed POST response from {path}: {raw[:120]!r}")
    header_text = raw[:sep].decode("utf-8", errors="replace")
    body_text = raw[sep + 4 :].decode("utf-8", errors="replace")
    status_code = int(header_text.splitlines()[0].split()[1])
    return status_code, body_text, elapsed_ms


def ssh_run(ssh_target, remote_cmd, timeout=15):
    res = subprocess.run(
        ["ssh", "-o", "BatchMode=yes", "-o", "ConnectTimeout=5", ssh_target, remote_cmd],
        capture_output=True,
        text=True,
        timeout=timeout,
    )
    if res.returncode != 0:
        raise RuntimeError(f"SSH failed ({res.returncode}): {res.stderr.strip()}")
    return res.stdout


REMOTE_SAMPLER_SH = r"""
ITERATIONS=__ITERATIONS__
INTERVAL=__INTERVAL__
i=0
while [ "$i" -lt "$ITERATIONS" ]; do
  echo "===TICK_START==="
  echo "TICK_IDX=$i"
  cat /proc/uptime
  grep '^cpu' /proc/stat
  grep -E '^(MemTotal|MemFree|MemAvailable):' /proc/meminfo
  df -k /tmp | tail -n 1
  DPID=$(pidof edge_csi_daemon | awk '{print $1}')
  echo "DPID=$DPID"
  if [ -n "$DPID" ] && [ -r "/proc/$DPID/stat" ]; then
    echo "DSTAT=$(cat /proc/$DPID/stat)"
    grep -E '^(VmSize|VmRSS|VmHWM|Threads):' /proc/$DPID/status | tr '\n' ';'
    echo ""
    for tf in /proc/$DPID/task/*/stat; do
      [ -r "$tf" ] && echo "TSTAT=$(cat "$tf")"
    done
  fi
  CPID=$(pidof cfr_test_app | awk '{print $1}')
  echo "CPID=$CPID"
  if [ -n "$CPID" ] && [ -r "/proc/$CPID/stat" ]; then
    echo "CSTAT=$(cat /proc/$CPID/stat)"
    grep -E '^(VmSize|VmRSS|VmHWM):' /proc/$CPID/status | tr '\n' ';'
    echo ""
  fi
  for ef in /sys/kernel/debug/ath12k/*/mac*/enable_cfr; do
    [ -r "$ef" ] && echo "ECFR=$ef:$(cat "$ef")"
  done
  echo "===TICK_END==="
  i=$((i + 1))
  if [ "$i" -lt "$ITERATIONS" ]; then
    sleep "$INTERVAL"
  fi
done
"""


def parse_proc_stat_line(stat_line):
    rparen = stat_line.rfind(")")
    if rparen < 0:
        return None
    pid = int(stat_line[: stat_line.find("(")].strip())
    fields = stat_line[rparen + 2 :].split()
    return {
        "pid": pid,
        "state": fields[0],
        "utime": int(fields[11]),
        "stime": int(fields[12]),
        "num_threads": int(fields[17]),
    }


def parse_proc_ticks(raw_text):
    ticks = []
    cur = None
    for line in raw_text.splitlines():
        line = line.strip()
        if not line:
            continue
        if line == "===TICK_START===":
            cur = {
                "cpus": {},
                "meminfo_kb": {},
                "daemon": {"threads": {}},
                "cfr": {},
                "enable_cfr": {},
            }
            continue
        if line == "===TICK_END===":
            if cur is not None:
                ticks.append(cur)
            cur = None
            continue
        if cur is None:
            continue
        if line.startswith("TICK_IDX="):
            cur["idx"] = int(line.split("=", 1)[1])
        elif re.match(r"^\d+\.\d+\s+\d+\.\d+$", line):
            parts = line.split()
            cur["uptime_s"] = float(parts[0])
        elif line.startswith("cpu"):
            parts = line.split()
            name = parts[0]
            nums = [int(x) for x in parts[1:]]
            total = sum(nums)
            idle = nums[3] + (nums[4] if len(nums) > 4 else 0)
            cur["cpus"][name] = {"total": total, "idle": idle, "raw": nums}
        elif line.startswith(("MemTotal:", "MemFree:", "MemAvailable:")):
            k, v = line.split(":", 1)
            cur["meminfo_kb"][k] = int(v.strip().split()[0])
        elif line.startswith("tmpfs") or ("/tmp" in line and not line.startswith("ECFR=")):
            parts = line.split()
            if len(parts) >= 5:
                cur["tmpfs_kb"] = {
                    "size_kb": int(parts[1]),
                    "used_kb": int(parts[2]),
                    "avail_kb": int(parts[3]),
                    "use_pct": int(parts[4].rstrip("%")),
                }
        elif line.startswith("DPID="):
            val = line.split("=", 1)[1].strip()
            cur["daemon"]["pid"] = int(val) if val else None
        elif line.startswith("DSTAT="):
            parsed = parse_proc_stat_line(line[6:])
            if parsed:
                cur["daemon"]["stat"] = parsed
        elif line.startswith("TSTAT="):
            parsed = parse_proc_stat_line(line[6:])
            if parsed:
                cur["daemon"]["threads"][parsed["pid"]] = parsed
        elif line.startswith("CPID="):
            val = line.split("=", 1)[1].strip()
            cur["cfr"]["pid"] = int(val) if val else None
        elif line.startswith("CSTAT="):
            parsed = parse_proc_stat_line(line[6:])
            if parsed:
                cur["cfr"]["stat"] = parsed
        elif line.startswith("ECFR="):
            rest = line[5:]
            path, val = rest.rsplit(":", 1)
            cur["enable_cfr"][path] = val.strip()
        elif "VmRSS:" in line or "VmSize:" in line:
            target = cur["cfr"] if (cur["cfr"].get("pid") and "Threads:" not in line and "vm_kb" in cur["daemon"]) else cur["daemon"]
            vm = {}
            for item in line.split(";"):
                item = item.strip()
                if not item or ":" not in item:
                    continue
                k, v = item.split(":", 1)
                vm[k.strip()] = int(v.strip().split()[0])
            target["vm_kb"] = vm
    return ticks


def analyze_proc_ticks(ticks, num_cpus=4):
    if len(ticks) < 2:
        return {"error": "insufficient_ticks", "tick_count": len(ticks)}

    sys_busy_pcts = []
    sys_idle_pcts = []
    daemon_cpu_1core = []
    daemon_cpu_4core = []
    cfr_cpu_1core = []
    cfr_cpu_4core = []
    per_thread_1core = {}

    daemon_rss_kb = []
    daemon_hwm_kb = []
    daemon_vsz_kb = []
    daemon_threads_cnt = []
    cfr_rss_kb = []
    tmp_used_kb = []
    mem_avail_kb = []
    series = []

    for i, t in enumerate(ticks):
        d_vm = t["daemon"].get("vm_kb", {})
        if "VmRSS" in d_vm:
            daemon_rss_kb.append(d_vm["VmRSS"])
        if "VmHWM" in d_vm:
            daemon_hwm_kb.append(d_vm["VmHWM"])
        if "VmSize" in d_vm:
            daemon_vsz_kb.append(d_vm["VmSize"])
        if "Threads" in d_vm:
            daemon_threads_cnt.append(d_vm["Threads"])
        c_vm = t["cfr"].get("vm_kb", {})
        if "VmRSS" in c_vm:
            cfr_rss_kb.append(c_vm["VmRSS"])
        if "tmpfs_kb" in t:
            tmp_used_kb.append(t["tmpfs_kb"]["used_kb"])
        if "MemAvailable" in t["meminfo_kb"]:
            mem_avail_kb.append(t["meminfo_kb"]["MemAvailable"])

        if i == 0:
            continue
        prev = ticks[i - 1]
        c1 = prev["cpus"].get("cpu")
        c2 = t["cpus"].get("cpu")
        if not c1 or not c2:
            continue
        d_total = c2["total"] - c1["total"]
        d_idle = c2["idle"] - c1["idle"]
        if d_total <= 0:
            continue
        idle_pct = 100.0 * d_idle / d_total
        sys_idle_pcts.append(idle_pct)
        sys_busy_pcts.append(100.0 * (d_total - d_idle) / d_total)

        d4 = 0.0
        d1 = 0.0
        ds1 = prev["daemon"].get("stat")
        ds2 = t["daemon"].get("stat")
        if ds1 and ds2 and prev["daemon"].get("pid") == t["daemon"].get("pid"):
            dp = (ds2["utime"] + ds2["stime"]) - (ds1["utime"] + ds1["stime"])
            d4 = 100.0 * dp / d_total
            d1 = 100.0 * dp / (d_total / num_cpus)
            daemon_cpu_4core.append(d4)
            daemon_cpu_1core.append(d1)

        for tid, ts2 in t["daemon"].get("threads", {}).items():
            ts1 = prev["daemon"].get("threads", {}).get(tid)
            if ts1:
                dt_tid = (ts2["utime"] + ts2["stime"]) - (ts1["utime"] + ts1["stime"])
                per_thread_1core.setdefault(str(tid), []).append(
                    100.0 * dt_tid / (d_total / num_cpus)
                )

        c4 = 0.0
        cs1 = prev["cfr"].get("stat")
        cs2 = t["cfr"].get("stat")
        if cs1 and cs2 and prev["cfr"].get("pid") == t["cfr"].get("pid"):
            cp = (cs2["utime"] + cs2["stime"]) - (cs1["utime"] + cs1["stime"])
            c4 = 100.0 * cp / d_total
            cfr_cpu_4core.append(c4)
            cfr_cpu_1core.append(100.0 * cp / (d_total / num_cpus))

        series.append({
            "sec": i,
            "sys_idle_pct": round(idle_pct, 2),
            "daemon_cpu_4core_pct": round(d4, 2),
            "daemon_cpu_1core_pct": round(d1, 2),
            "cfr_cpu_4core_pct": round(c4, 2),
            "daemon_rss_kb": d_vm.get("VmRSS"),
            "tmpfs_used_kb": t.get("tmpfs_kb", {}).get("used_kb"),
        })

    delta_rss_kb = (daemon_rss_kb[-1] - daemon_rss_kb[0]) if len(daemon_rss_kb) >= 2 else None
    delta_tmp_kb = (tmp_used_kb[-1] - tmp_used_kb[0]) if len(tmp_used_kb) >= 2 else None

    return {
        "tick_count": len(ticks),
        "elapsed_uptime_s": round(ticks[-1]["uptime_s"] - ticks[0]["uptime_s"], 3)
        if ("uptime_s" in ticks[0] and "uptime_s" in ticks[-1])
        else None,
        "system_idle_pct": summarize(sys_idle_pcts),
        "system_busy_pct": summarize(sys_busy_pcts),
        "edge_csi_daemon": {
            "cpu_1core_pct": summarize(daemon_cpu_1core),
            "cpu_4core_pct": summarize(daemon_cpu_4core),
            "rss_kb": summarize(daemon_rss_kb),
            "delta_rss_kb": delta_rss_kb,
            "vm_hwm_kb": summarize(daemon_hwm_kb),
            "vm_size_kb": summarize(daemon_vsz_kb),
            "threads": summarize(daemon_threads_cnt),
            "per_thread_1core_pct": {
                tid: summarize(vals) for tid, vals in sorted(per_thread_1core.items())
            },
        },
        "cfr_test_app": {
            "cpu_1core_pct": summarize(cfr_cpu_1core),
            "cpu_4core_pct": summarize(cfr_cpu_4core),
            "rss_kb": summarize(cfr_rss_kb),
        },
        "tmpfs_used_kb": summarize(tmp_used_kb),
        "delta_tmpfs_used_kb": delta_tmp_kb,
        "mem_available_kb": summarize(mem_avail_kb),
        "first_enable_cfr": ticks[0].get("enable_cfr", {}),
        "last_enable_cfr": ticks[-1].get("enable_cfr", {}),
        "series": series,
    }


def run_remote_sampler(ssh_target, iterations, interval_sec=1):
    script = (
        REMOTE_SAMPLER_SH.replace("__ITERATIONS__", str(iterations))
        .replace("__INTERVAL__", str(interval_sec))
    )
    res = subprocess.run(
        ["ssh", "-o", "BatchMode=yes", "-o", "ConnectTimeout=5", ssh_target, "sh", "-s"],
        input=script,
        capture_output=True,
        text=True,
        timeout=iterations * interval_sec + 30,
    )
    if res.returncode != 0:
        raise RuntimeError(f"Remote sampler failed: {res.stderr.strip()}")
    return parse_proc_ticks(res.stdout)


def probe_rest_latency(host, port, count=30):
    endpoints = ["/health.json", "/api/cfr", "/latest_csi.json"]
    results = {ep: [] for ep in endpoints}
    errors = {ep: 0 for ep in endpoints}
    status_codes = {ep: set() for ep in endpoints}
    payload_bytes = {ep: [] for ep in endpoints}

    for _ in range(count):
        for ep in endpoints:
            try:
                code, body, ms = http_get_timed(host, port, ep, timeout=5.0)
                status_codes[ep].add(code)
                if code == 200:
                    results[ep].append(ms)
                    payload_bytes[ep].append(len(body))
                else:
                    errors[ep] += 1
            except Exception:
                errors[ep] += 1
            time.sleep(0.02)

    out = {}
    for ep in endpoints:
        out[ep] = {
            "latency_ms": summarize(results[ep]),
            "payload_bytes": summarize(payload_bytes[ep]),
            "status_codes": sorted(status_codes[ep]),
            "errors": errors[ep],
        }
    return out


def collect_sse_stream(host, port, duration_sec, start_mono_ns):
    req = (
        f"GET /events HTTP/1.1\r\n"
        f"Host: {host}:{port}\r\n"
        f"Accept: text/event-stream\r\n"
        f"Connection: close\r\n\r\n"
    ).encode("utf-8")

    sock = socket.create_connection((host, port), timeout=5.0)
    sock.settimeout(2.0)
    sock.sendall(req)

    buf = b""
    headers_done = False
    events = []
    total_wire_bytes = 0
    deadline = time.monotonic() + duration_sec

    try:
        while time.monotonic() < deadline:
            try:
                chunk = sock.recv(65536)
            except socket.timeout:
                continue
            if not chunk:
                break
            total_wire_bytes += len(chunk)
            buf += chunk
            if not headers_done:
                sep = buf.find(b"\r\n\r\n")
                if sep < 0:
                    continue
                buf = buf[sep + 4 :]
                headers_done = True

            while b"\n\n" in buf:
                frame, buf = buf.split(b"\n\n", 1)
                arr_ns = time.monotonic_ns()
                text = frame.decode("utf-8", errors="replace").strip()
                if not text or text.startswith(":"):
                    continue
                sse_id = None
                event_name = None
                data_lines = []
                for ln in text.splitlines():
                    if ln.startswith("id:"):
                        try:
                            sse_id = int(ln[3:].strip())
                        except ValueError:
                            pass
                    elif ln.startswith("event:"):
                        event_name = ln[6:].strip()
                    elif ln.startswith("data:"):
                        data_lines.append(ln[5:].strip())
                if not data_lines:
                    continue
                json_str = "\n".join(data_lines)
                try:
                    obj = json.loads(json_str)
                except json.JSONDecodeError:
                    continue
                events.append(
                    {
                        "arr_ns": arr_ns,
                        "since_start_ms": (arr_ns - start_mono_ns) / 1e6,
                        "sse_id": sse_id,
                        "event": event_name,
                        "json_bytes": len(json_str.encode("utf-8")),
                        "timestamp_ns": obj.get("timestamp_ns"),
                        "chip_tsf_us": obj.get("chip_tsf_us"),
                        "phy_ppdu_id": obj.get("phy_ppdu_id"),
                        "tones_per_chain": obj.get("tones_per_chain"),
                        "packet_bw_code": obj.get("packet_bw_code"),
                        "channel_bw_code": obj.get("channel_bw_code"),
                        "rssi_comb_db": obj.get("rssi_comb_db"),
                    }
                )
    finally:
        sock.close()

    if not events:
        return {"event_count": 0, "total_wire_bytes": total_wire_bytes}

    ttff_ms = events[0]["since_start_ms"]
    steady_events = [e for e in events if e["since_start_ms"] >= 2000.0]
    if len(steady_events) < 10:
        steady_events = events

    dt_all_ms = [
        (events[i]["arr_ns"] - events[i - 1]["arr_ns"]) / 1e6
        for i in range(1, len(events))
    ]
    dt_steady_ms = [
        (steady_events[i]["arr_ns"] - steady_events[i - 1]["arr_ns"]) / 1e6
        for i in range(1, len(steady_events))
    ]
    tsf_dt_ms = []
    for i in range(1, len(steady_events)):
        t1 = steady_events[i - 1].get("chip_tsf_us")
        t2 = steady_events[i].get("chip_tsf_us")
        if t1 and t2 and t2 > t1:
            tsf_dt_ms.append((t2 - t1) / 1000.0)

    id_deltas = []
    for i in range(1, len(steady_events)):
        id1 = steady_events[i - 1].get("sse_id")
        id2 = steady_events[i].get("sse_id")
        if id1 is not None and id2 is not None and id2 >= id1:
            id_deltas.append(id2 - id1)

    all_dur_s = (events[-1]["arr_ns"] - events[0]["arr_ns"]) / 1e9
    steady_dur_s = (steady_events[-1]["arr_ns"] - steady_events[0]["arr_ns"]) / 1e9

    first_sid = steady_events[0].get("sse_id")
    last_sid = steady_events[-1].get("sse_id")
    internal_csi_frames = (last_sid - first_sid) if (first_sid is not None and last_sid is not None and last_sid >= first_sid) else None
    internal_csi_rate_hz = (
        round(internal_csi_frames / steady_dur_s, 3)
        if (internal_csi_frames is not None and steady_dur_s > 0)
        else None
    )

    bw_counts = {}
    tones_counts = {}
    for e in steady_events:
        bw = str(e.get("packet_bw_code"))
        bw_counts[bw] = bw_counts.get(bw, 0) + 1
        tc = str(e.get("tones_per_chain"))
        tones_counts[tc] = tones_counts.get(tc, 0) + 1

    json_sizes = [e["json_bytes"] for e in events]
    wall_dur_s = max(0.001, (events[-1]["arr_ns"] - start_mono_ns) / 1e9)
    wire_kbps = (total_wire_bytes * 8.0 / 1000.0) / wall_dur_s

    return {
        "event_count": len(events),
        "steady_event_count": len(steady_events),
        "startup_to_first_frame_ms": round(ttff_ms, 2),
        "all_span_s": round(all_dur_s, 3),
        "steady_span_s": round(steady_dur_s, 3),
        "avg_fps_hz": round((len(events) - 1) / all_dur_s, 3) if all_dur_s > 0 else None,
        "steady_fps_hz": round((len(steady_events) - 1) / steady_dur_s, 3) if steady_dur_s > 0 else None,
        "internal_csi_frames_steady": internal_csi_frames,
        "internal_csi_rate_hz": internal_csi_rate_hz,
        "sse_id_delta_per_event": summarize(id_deltas),
        "sse_wire_bytes": total_wire_bytes,
        "sse_wire_kbps": round(wire_kbps, 2),
        "json_bytes": summarize(json_sizes),
        "inter_arrival_all_ms": summarize(dt_all_ms),
        "inter_arrival_steady_ms": summarize(dt_steady_ms),
        "chip_tsf_dt_steady_ms": summarize(tsf_dt_ms),
        "gaps_gt_20ms": sum(1 for x in dt_steady_ms if x > 20.0),
        "gaps_gt_35ms": sum(1 for x in dt_steady_ms if x > 35.0),
        "gaps_gt_50ms": sum(1 for x in dt_steady_ms if x > 50.0),
        "packet_bw_code_dist": bw_counts,
        "tones_per_chain_dist": tones_counts,
        "rssi_comb_db": summarize([e["rssi_comb_db"] for e in steady_events if e.get("rssi_comb_db") is not None]),
        "dt_sample_ms": [round(x, 3) for x in dt_steady_ms[:240]],
    }


def select_target_client(host, port, preferred_ip=None):
    _, body, _ = http_get_timed(host, port, "/api/prober", timeout=5.0)
    data = json.loads(body.decode("utf-8"))
    clients = data.get("clients", [])
    if preferred_ip:
        for c in clients:
            if c.get("ip") == preferred_ip:
                return c
        raise RuntimeError(f"Requested IP {preferred_ip} not found in /api/prober")

    candidates = [c for c in clients if "5" in str(c.get("band", "")) and c.get("mac") and c.get("iface")]
    if not candidates:
        candidates = [c for c in clients if c.get("mac") and c.get("iface")]
    if not candidates:
        raise RuntimeError("No active Wi-Fi clients found in /api/prober")

    def rank_key(c):
        inactive_str = str(c.get("inactive_ms", "9999"))
        active_now = 1 if inactive_str.startswith("0") else 0
        m = re.search(r"-?\d+", str(c.get("signal_dbm", "-100")))
        rssi = int(m.group(0)) if m else -100
        return (active_now, rssi)

    candidates.sort(key=rank_key, reverse=True)
    return candidates[0]


def main():
    parser = argparse.ArgumentParser(description="Benchmark edge_csi_daemon on router")
    parser.add_argument("--host", default="192.168.10.1")
    parser.add_argument("--port", type=int, default=5243)
    parser.add_argument("--ssh-target", default="root@192.168.10.1")
    parser.add_argument("--ip", default=None)
    parser.add_argument("--idle-sec", type=int, default=15)
    parser.add_argument("--active-sec", type=int, default=45)
    parser.add_argument("--bw", type=int, default=2)
    parser.add_argument("--period", type=int, default=10)
    parser.add_argument("--rest-probes", type=int, default=30)
    parser.add_argument("--out-dir", default="report/Hieu_nang")
    parser.add_argument("--cpu-target", type=float, default=8.0, help="4-core CPU mean limit (percent)")
    parser.add_argument("--html-from", default=None, help="Re-render KPI HTML from existing perf_*.json")
    parser.add_argument("--keep-router-tmp", action="store_true", help="Do not delete temporary /tmp/cfr_dump_*.bin created during run")
    args = parser.parse_args()

    os.makedirs(args.out_dir, exist_ok=True)
    if args.html_from:
        with open(args.html_from, "r", encoding="utf-8") as f:
            report_data = json.load(f)
        out_latest_html = os.path.join(args.out_dir, "BAO_CAO_KPI_MOI_NHAT.html")
        kpis = render_html_report(report_data, out_latest_html, cpu_4core_target=args.cpu_target)
        print_kpi_table(kpis)
        print(f"HTML saved to: {out_latest_html}")
        return

    ts_label = datetime.now().strftime("%Y%m%d_%H%M%S")
    out_json = os.path.join(args.out_dir, f"perf_{ts_label}.json")
    out_html = os.path.join(args.out_dir, f"BAO_CAO_KPI_{ts_label}.html")
    out_latest_html = os.path.join(args.out_dir, "BAO_CAO_KPI_MOI_NHAT.html")

    print("[0] Gathering system baseline & verifying clean initial state...", flush=True)
    sys_info = ssh_run(
        args.ssh_target,
        "uname -a; cat /tmp/sysinfo/model 2>/dev/null; nproc; "
        "ls -la /root/build_demo/edge_csi_daemon /root/build_breath/edge_csi_daemon /usr/sbin/cfr_test_app 2>/dev/null; "
        "pidof edge_csi_daemon; pidof cfr_test_app || true",
    )
    _, cfr_init_body, _ = http_get_timed(args.host, args.port, "/api/cfr")
    cfr_init = json.loads(cfr_init_body.decode("utf-8"))
    if cfr_init.get("running"):
        print("    Stopping pre-existing capture first...", flush=True)
        http_post_single_packet(args.host, args.port, "/api/cfr", {"action": "stop"})
        time.sleep(1.5)

    target = select_target_client(args.host, args.port, args.ip)
    print(f"    Selected target: {target.get('hostname')} ({target.get('ip')} / {target.get('mac')}, iface={target.get('iface')}, rssi={target.get('signal_dbm')} dBm)", flush=True)

    print(f"[1] Phase 1 - IDLE baseline ({args.idle_sec}s SSH proc + {args.rest_probes}x3 REST probes)...", flush=True)
    idle_rest = {}
    idle_ticks_holder = {}

    def _idle_sampler():
        idle_ticks_holder["ticks"] = run_remote_sampler(args.ssh_target, args.idle_sec + 1, 1)

    t_idle = threading.Thread(target=_idle_sampler, daemon=True)
    t_idle.start()
    time.sleep(2.0)
    idle_rest = probe_rest_latency(args.host, args.port, args.rest_probes)
    t_idle.join()
    idle_summary = analyze_proc_ticks(idle_ticks_holder["ticks"])

    print("[2] Phase 2 - ACTIVE 100 Hz CFR CAPTURE...", flush=True)
    start_payload = {
        "action": "start",
        "mac": target["mac"],
        "ip": target["ip"],
        "iface": target["iface"],
        "bandwidth": args.bw,
        "period": args.period,
        "auto_probe": True,
    }

    active_ticks_holder = {}
    sse_holder = {}
    active_rest = {}
    post_start_res = {}
    post_stop_res = {}
    cfr_active_snapshot = None

    try:
        start_mono_ns = time.monotonic_ns()
        code, body, post_ms = http_post_single_packet(args.host, args.port, "/api/cfr", start_payload)
        post_start_res = {"http_code": code, "ms": round(post_ms, 2), "body": body.strip()}
        if code != 200:
            raise RuntimeError(f"POST /api/cfr start failed: {post_start_res}")
        print(f"    Capture started in {post_ms:.1f} ms -> {body.strip()}", flush=True)

        def _active_sampler():
            active_ticks_holder["ticks"] = run_remote_sampler(args.ssh_target, args.active_sec + 1, 1)

        def _sse_collector():
            sse_holder["sse"] = collect_sse_stream(args.host, args.port, args.active_sec, start_mono_ns)

        t_samp = threading.Thread(target=_active_sampler, daemon=True)
        t_sse = threading.Thread(target=_sse_collector, daemon=True)
        t_samp.start()
        t_sse.start()

        time.sleep(min(10.0, args.active_sec * 0.35))
        _, cfr_act_body, _ = http_get_timed(args.host, args.port, "/api/cfr")
        cfr_active_snapshot = json.loads(cfr_act_body.decode("utf-8"))
        active_rest = probe_rest_latency(args.host, args.port, args.rest_probes)

        t_sse.join()
        t_samp.join()
    finally:
        print("[3] Stopping capture safely & verifying cleanup...", flush=True)
        try:
            code, body, stop_ms = http_post_single_packet(args.host, args.port, "/api/cfr", {"action": "stop"})
            post_stop_res = {"http_code": code, "ms": round(stop_ms, 2), "body": body.strip()}
        except Exception as exc:
            post_stop_res = {"error": str(exc)}
        time.sleep(2.0)
        _, cfr_after_body, _ = http_get_timed(args.host, args.port, "/api/cfr")
        cfr_after = json.loads(cfr_after_body.decode("utf-8"))
        latest_name = os.path.basename(str(cfr_after.get("latest_file", "")))
        rm_cmd = ""
        if (not args.keep_router_tmp) and re.fullmatch(r"cfr_dump_[A-Za-z0-9_:\-.]+\.bin", latest_name):
            rm_cmd = f"rm -f /tmp/{latest_name}; "
        cleanup_check = ssh_run(
            args.ssh_target,
            rm_cmd +
            "pidof cfr_test_app || echo NO_CFR_APP; "
            "for ef in /sys/kernel/debug/ath12k/*/mac*/enable_cfr; do [ -r \"$ef\" ] && echo \"$ef=$(cat $ef)\"; done; "
            "df -h /tmp; pmon edge_csi_daemon",
        )

    active_summary = analyze_proc_ticks(active_ticks_holder.get("ticks", []))

    report_data = {
        "measured_at_iso": datetime.now(timezone.utc).astimezone().isoformat(),
        "router_host": args.host,
        "web_port": args.port,
        "config": {
            "idle_sec": args.idle_sec,
            "active_sec": args.active_sec,
            "bandwidth_code": args.bw,
            "period_ms": args.period,
            "rest_probes": args.rest_probes,
        },
        "system_info_raw": sys_info.strip(),
        "target_client": target,
        "idle": {
            "proc_summary": idle_summary,
            "rest_latency": idle_rest,
        },
        "active_100hz": {
            "post_start": post_start_res,
            "cfr_status_snapshot": cfr_active_snapshot,
            "proc_summary": active_summary,
            "sse_summary": sse_holder.get("sse", {}),
            "rest_latency": active_rest,
        },
        "cleanup": {
            "post_stop": post_stop_res,
            "cfr_status_after": cfr_after,
            "router_cleanup_raw": cleanup_check.strip(),
        },
    }

    with open(out_json, "w", encoding="utf-8") as f:
        json.dump(report_data, f, indent=2, ensure_ascii=False)

    render_html_report(report_data, out_html, cpu_4core_target=args.cpu_target)
    kpis = render_html_report(report_data, out_latest_html, cpu_4core_target=args.cpu_target)
    print(f"[4] Saved JSON : {out_json}", flush=True)
    print(f"    Saved HTML : {out_html}", flush=True)
    print(f"    Latest HTML: {out_latest_html}", flush=True)
    print_kpi_table(kpis)


if __name__ == "__main__":
    main()
