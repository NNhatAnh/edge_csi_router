'use strict';
const $ = id => document.getElementById(id);
const host = new URL('/', location.href);
host.port = '5243';

async function fetchWithTimeout(input, options, timeoutMs) {
    if (typeof AbortSignal !== 'undefined' && typeof AbortSignal.timeout === 'function')
        return fetch(input, { ...options, signal: AbortSignal.timeout(timeoutMs) });
    if (typeof AbortController === 'undefined')
        throw new Error('Request timeouts are not supported by this browser');
    const controller = new AbortController();
    const timer = setTimeout(() => controller.abort(), timeoutMs);
    try { return await fetch(input, { ...options, signal: controller.signal }); }
    finally { clearTimeout(timer); }
}

function sendParent(msg) {
    if (parent !== window) parent.postMessage(msg, host.origin);
}

$('sh-cfg-link').href = host.href;
$('sh-cfg-link').onclick = e => { if (parent !== window) { e.preventDefault(); sendParent('shadow-config'); } };
$('sh-fall-link').href = '/';
$('sh-fall-link').onclick = e => { if (parent !== window) { e.preventDefault(); sendParent('shadow-fall'); } };

const TX_COLORS = ['#22D3EE', '#38BDF8', '#34D399', '#A78BFA', '#F472B6', '#FB923C', '#2DD4BF', '#818CF8'];
let latestData = null;
let selectedMac = '';
let selectedEventWallMs = null;
let paused = false;
let names = {};
let hiddenTab = false;
let pollTimer = 0;

window.addEventListener('message', e => {
    if (e.origin !== host.origin) return;
    if (e.data === 'shadow-hide') { hiddenTab = true; }
    if (e.data === 'shadow-show') { hiddenTab = false; pollNow(); }
});
document.addEventListener('visibilitychange', () => {
    if (!document.hidden && !hiddenTab) pollNow();
});

function resizeCanvas(canvas) {
    const rect = canvas.parentElement.getBoundingClientRect();
    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    const w = Math.max(120, Math.floor(rect.width));
    const h = Math.max(90, Math.floor(rect.height));
    if (canvas.width !== Math.floor(w * dpr) || canvas.height !== Math.floor(h * dpr)) {
        canvas.width = Math.floor(w * dpr);
        canvas.height = Math.floor(h * dpr);
    }
    const ctx = canvas.getContext('2d');
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    return { ctx, w, h };
}

function drawScoreChart(canvas, link, threshold) {
    const { ctx, w, h } = resizeCanvas(canvas);
    ctx.clearRect(0, 0, w, h);
    const padL = 38, padR = 12, padT = 10, padB = 22;
    const pw = Math.max(10, w - padL - padR);
    const ph = Math.max(10, h - padT - padB);

    ctx.strokeStyle = 'rgba(41, 64, 82, 0.45)';
    ctx.lineWidth = 1;
    ctx.font = '10px "JetBrains Mono", monospace';
    ctx.fillStyle = '#94A3B8';
    ctx.textAlign = 'right';
    ctx.textBaseline = 'middle';
    for (const pct of [0, 32, 60, 100]) {
        const y = padT + (1 - pct / 100) * ph;
        ctx.save();
        if (pct === Math.round(threshold * 100)) {
            ctx.setLineDash([4, 4]);
            ctx.strokeStyle = 'rgba(148, 163, 184, 0.75)';
        }
        ctx.beginPath();
        ctx.moveTo(padL, y);
        ctx.lineTo(w - padR, y);
        ctx.stroke();
        ctx.restore();
        ctx.fillText(pct + '%', padL - 5, y);
    }

    const xOf = tRel => padL + ((Math.max(-18, Math.min(0, tRel)) + 18) / 18) * pw;
    const yOf = frac => padT + (1 - Math.max(0, Math.min(1, frac))) * ph;

    ctx.textAlign = 'center';
    ctx.textBaseline = 'top';
    for (const t of [-18, -12, -6, 0]) {
        ctx.fillText(t === 0 ? 'Hiện tại' : `${t}s`, xOf(t), h - padB + 5);
    }

    const series = link?.series || [];
    if (!series.length) {
        ctx.fillStyle = '#64748B';
        ctx.textAlign = 'center';
        ctx.fillText('Chờ dữ liệu CSI thô từ TX…', w / 2, h / 2 - 6);
        return;
    }

    const drawLine = (idx, color, width) => {
        ctx.beginPath();
        series.forEach((pt, i) => {
            const x = xOf(pt[0]), y = yOf(pt[idx]);
            if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
        });
        ctx.strokeStyle = color;
        ctx.lineWidth = width;
        ctx.stroke();
    };
    drawLine(4, '#F59E0B', 1.6); // tone_shift
    drawLine(3, '#22D3EE', 2.2); // shadow score

    for (const ev of (link.events || [])) {
        if (ev.t_rel < -18 || ev.t_rel > 0.5) continue;
        const x = xOf(ev.t_rel);
        const c = ev.blocked ? '#F59E0B' : '#EF4444';
        ctx.save();
        ctx.strokeStyle = c;
        ctx.setLineDash([3, 3]);
        ctx.beginPath();
        ctx.moveTo(x, padT);
        ctx.lineTo(x, padT + ph);
        ctx.stroke();
        ctx.restore();
        ctx.fillStyle = c;
        ctx.beginPath();
        ctx.moveTo(x, padT + 2);
        ctx.lineTo(x - 4.5, padT + 10);
        ctx.lineTo(x + 4.5, padT + 10);
        ctx.closePath();
        ctx.fill();
    }
}

function drawRssiLosChart(canvas, link) {
    const { ctx, w, h } = resizeCanvas(canvas);
    ctx.clearRect(0, 0, w, h);
    const padL = 42, padR = 38, padT = 10, padB = 22;
    const pw = Math.max(10, w - padL - padR);
    const ph = Math.max(10, h - padT - padB);
    const series = link?.series || [];

    let rMin = -80, rMax = -30;
    if (series.length) {
        const rs = series.map(p => p[1]).filter(Number.isFinite);
        if (rs.length) {
            const lo = Math.min(...rs), hi = Math.max(...rs);
            const span = Math.max(8, (hi - lo) + 4);
            const mid = (hi + lo) / 2;
            rMin = Math.floor(mid - span / 2);
            rMax = Math.ceil(mid + span / 2);
        }
    }

    ctx.strokeStyle = 'rgba(41, 64, 82, 0.45)';
    ctx.lineWidth = 1;
    ctx.font = '10px "JetBrains Mono", monospace';
    for (let i = 0; i <= 2; i++) {
        const frac = i / 2;
        const y = padT + (1 - frac) * ph;
        ctx.beginPath();
        ctx.moveTo(padL, y);
        ctx.lineTo(w - padR, y);
        ctx.stroke();
        ctx.fillStyle = '#38BDF8';
        ctx.textAlign = 'right';
        ctx.textBaseline = 'middle';
        ctx.fillText(Math.round(rMin + frac * (rMax - rMin)) + 'dB', padL - 5, y);
        ctx.fillStyle = '#34D399';
        ctx.textAlign = 'left';
        ctx.fillText(Math.round(frac * 100) + '%', w - padR + 5, y);
    }

    const xOf = tRel => padL + ((Math.max(-18, Math.min(0, tRel)) + 18) / 18) * pw;
    ctx.fillStyle = '#94A3B8';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'top';
    for (const t of [-18, -12, -6, 0]) {
        ctx.fillText(t === 0 ? 'Hiện tại' : `${t}s`, xOf(t), h - padB + 5);
    }

    if (!series.length) return;
    ctx.beginPath();
    series.forEach((pt, i) => {
        const x = xOf(pt[0]);
        const y = padT + (1 - Math.max(0, Math.min(1, (pt[1] - rMin) / Math.max(1, rMax - rMin)))) * ph;
        if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
    });
    ctx.strokeStyle = '#38BDF8';
    ctx.lineWidth = 2;
    ctx.stroke();

    ctx.beginPath();
    series.forEach((pt, i) => {
        const x = xOf(pt[0]);
        const y = padT + (1 - Math.max(0, Math.min(1, pt[2]))) * ph;
        if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
    });
    ctx.strokeStyle = '#34D399';
    ctx.lineWidth = 1.8;
    ctx.stroke();
}

function drawSpectrumChart(canvas, inspect) {
    const { ctx, w, h } = resizeCanvas(canvas);
    ctx.clearRect(0, 0, w, h);
    const padL = 34, padR = 12, padT = 10, padB = 22;
    const pw = Math.max(10, w - padL - padR);
    const ph = Math.max(10, h - padT - padB);

    const pre = inspect?.pre_shape || [];
    const post = inspect?.post_shape || [];
    const n = Math.min(pre.length, post.length);
    if (!inspect?.ready || n < 8) {
        ctx.fillStyle = '#64748B';
        ctx.font = '12px "Inter", sans-serif';
        ctx.textAlign = 'center';
        ctx.textBaseline = 'middle';
        ctx.fillText('Đang tích lũy đủ mẫu Trước & Sau (~9 giây đầu)…', w / 2, h / 2);
        return;
    }

    const maxAmp = Math.max(1.8, ...pre, ...post) * 1.08;
    const xOf = idx => padL + (idx / Math.max(1, n - 1)) * pw;
    const yOf = val => padT + (1 - Math.max(0, Math.min(1, val / maxAmp))) * ph;

    ctx.strokeStyle = 'rgba(41, 64, 82, 0.45)';
    ctx.font = '10px "JetBrains Mono", monospace';
    ctx.fillStyle = '#94A3B8';
    ctx.textAlign = 'right';
    ctx.textBaseline = 'middle';
    for (const v of [0.5, 1.0, 1.5]) {
        if (v > maxAmp) continue;
        const y = yOf(v);
        ctx.beginPath();
        ctx.moveTo(padL, y);
        ctx.lineTo(w - padR, y);
        ctx.stroke();
        ctx.fillText(v.toFixed(1) + 'x', padL - 4, y);
    }

    const colW = Math.max(2, pw / n);
    for (let i = 0; i < n; i++) {
        const dev = Math.abs(post[i] - pre[i]) / (pre[i] + 0.05);
        if (dev > 0.18) {
            ctx.fillStyle = 'rgba(245, 158, 11, 0.20)';
            ctx.fillRect(xOf(i) - colW / 2, padT, colW, ph);
        }
    }

    ctx.save();
    ctx.setLineDash([4, 4]);
    ctx.beginPath();
    for (let i = 0; i < n; i++) {
        const x = xOf(i), y = yOf(pre[i]);
        if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
    }
    ctx.strokeStyle = '#22D3EE';
    ctx.lineWidth = 1.8;
    ctx.stroke();
    ctx.restore();

    ctx.beginPath();
    for (let i = 0; i < n; i++) {
        const x = xOf(i), y = yOf(post[i]);
        if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
    }
    ctx.strokeStyle = '#F59E0B';
    ctx.lineWidth = 2.2;
    ctx.stroke();

    ctx.fillStyle = '#94A3B8';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'top';
    ctx.fillText('Tone #1', padL + 16, h - padB + 5);
    ctx.fillText(`Tone #${Math.round(n / 2)}`, padL + pw / 2, h - padB + 5);
    ctx.fillText(`Tone #${n}`, w - padR - 18, h - padB + 5);
}

function render() {
    const d = latestData;
    const links = d?.links || [];
    const gateOn = Boolean(d?.shadow_gate);
    const threshold = typeof d?.threshold === 'number' ? d.threshold : 0.32;

    $('sh-status').textContent = !d ? 'Mất kết nối' : d.running ? (paused ? '⏸ Tạm dừng' : '● Đang thu') : 'Đã dừng';
    $('sh-status').className = 'fm-status-pill ' + (d?.running ? (paused ? 'review' : 'live') : '');
    $('sh-live-btn').textContent = paused ? '▶ Xem trực tiếp' : '⏸ Tạm dừng';
    $('sh-gate-btn').setAttribute('aria-checked', String(gateOn));
    $('sh-gate-lbl').textContent = gateOn ? 'Bật · Lọc' : 'Chỉ đo';
    $('sh-note').textContent = gateOn
        ? `Đang BẬT lọc Phủ bóng (ngưỡng ${Math.round(threshold * 100)}%): cảnh báo ngã thiếu biến đổi tĩnh Sau vs Trước sẽ bị chặn.`
        : `Đang ở chế độ CHỈ ĐO (an toàn): hiển thị điểm Phủ bóng Pre (-4..-1.5s) vs Post (+1.8..+4.3s), chưa chặn cảnh báo.`;

    const strip = $('sh-tx-strip');
    strip.replaceChildren();
    if (!selectedMac || !links.some(l => l.mac.toLowerCase() === selectedMac)) {
        selectedMac = links[0]?.mac?.toLowerCase() || '';
    }
    links.forEach((l, i) => {
        const mac = l.mac.toLowerCase();
        const btn = document.createElement('button');
        btn.type = 'button';
        btn.className = 'fm-tx-pill' + (mac === selectedMac ? ' active' : '');
        btn.style.setProperty('--tx', TX_COLORS[i % TX_COLORS.length]);
        const name = names[mac] || (`TX ${i + 1} · ${mac.slice(-5).toUpperCase()}`);
        const pct = l.inspect?.ready ? (Math.round(l.inspect.score * 100) + '%') : '—';
        btn.innerHTML = '<i class="fm-tx-dot"></i><span class="fm-tx-lbl"></span><span class="fm-tx-score"></span>';
        btn.querySelector('.fm-tx-lbl').textContent = name;
        btn.querySelector('.fm-tx-score').textContent = pct;
        btn.onclick = () => { selectedMac = mac; selectedEventWallMs = null; render(); };
        strip.append(btn);
    });

    const activeLink = links.find(l => l.mac.toLowerCase() === selectedMac) || null;
    const evs = activeLink?.events || [];
    const activeEvent = selectedEventWallMs != null
        ? evs.find(e => e.wall_ms === selectedEventWallMs) || null
        : null;
    const insp = activeEvent ? activeEvent.inspect : activeLink?.inspect;

    if (insp && insp.ready) {
        const pct = Math.round(insp.score * 100);
        const pass = insp.pass;
        $('sh-card-score').className = 'sh-kpi-card ' + (pass ? 'pass' : 'low');
        $('sh-kpi-score').textContent = `${pct}%`;
        $('sh-tag-pass').textContent = pass ? `ĐẠT LỌC (>=${Math.round(threshold * 100)}%)` : `THẤP (<${Math.round(threshold * 100)}%)`;
        $('sh-kpi-samples').textContent = `Pre ${insp.pre_samples} mẫu · Post ${insp.post_samples} mẫu`;
        $('sh-kpi-tone').textContent = `${Math.round(insp.tone_shift * 100)}%`;
        const sgn = insp.rssi_drop_db >= 0 ? '+' : '';
        $('sh-kpi-rssi').textContent = `${sgn}${insp.rssi_drop_db.toFixed(1)} dB`;
        $('sh-kpi-rssi-pair').textContent = `${insp.pre_rssi_dbm.toFixed(1)} → ${insp.post_rssi_dbm.toFixed(1)} dBm`;
        const lSgn = insp.los_drop >= 0 ? '+' : '';
        $('sh-kpi-los').textContent = `${lSgn}${Math.round(insp.los_drop * 100)}%`;
        $('sh-kpi-los-pair').textContent = `${Math.round(insp.pre_los_ratio * 100)}% → ${Math.round(insp.post_los_ratio * 100)}%`;
    } else {
        $('sh-card-score').className = 'sh-kpi-card';
        $('sh-kpi-score').textContent = '—';
        $('sh-tag-pass').textContent = 'CHỜ ĐỦ MẪU';
        $('sh-kpi-samples').textContent = `Cần thu ít nhất ~9 giây cho Pre & Post`;
        $('sh-kpi-tone').textContent = '—';
        $('sh-kpi-rssi').textContent = '—';
        $('sh-kpi-rssi-pair').textContent = '—';
        $('sh-kpi-los').textContent = '—';
        $('sh-kpi-los-pair').textContent = '—';
    }

    $('sh-spec-title').textContent = activeEvent
        ? `3. Phổ 54 Subcarrier tại sự kiện ${new Date(activeEvent.wall_ms).toLocaleTimeString('vi-VN')}`
        : '3. Phổ 54 Subcarrier: Trước (Pre) vs Sau (Post)';
    $('sh-ev-mode').textContent = activeEvent ? 'Đang soi 1 sự kiện (bấm lại để về trực tiếp)' : 'Đang xem trực tiếp';

    const evList = $('sh-ev-list');
    evList.replaceChildren();
    if (!evs.length) {
        evList.innerHTML = '<div style="color:#64748B;font-size:11.5px;padding:12px;text-align:center">Chưa có sự kiện ngã trong phiên này</div>';
    } else {
        for (const ev of [...evs].reverse()) {
            const btn = document.createElement('button');
            btn.type = 'button';
            btn.className = 'sh-ev-btn' + (selectedEventWallMs === ev.wall_ms ? ' active' : '');
            const tm = new Date(ev.wall_ms || Date.now()).toLocaleTimeString('vi-VN');
            const shPct = Math.round((ev.inspect?.score || 0) * 100);
            const tPct = Math.round((ev.inspect?.tone_shift || 0) * 100);
            const cls = ev.blocked ? 'blocked' : 'alarm';
            const tag = ev.blocked ? 'BỊ CHẶN' : 'CẢNH BÁO NGÃ';
            btn.innerHTML = `<span><b class="mono">${tm}</b> · Điểm ngã <b>${ev.fall_score.toFixed(2)}</b> · Phủ bóng <b>${shPct}%</b> (ΔTone ${tPct}%)</span><span class="sh-ev-pill ${cls}">${tag}</span>`;
            btn.onclick = () => {
                selectedEventWallMs = (selectedEventWallMs === ev.wall_ms) ? null : ev.wall_ms;
                render();
            };
            evList.append(btn);
        }
    }

    drawScoreChart($('sh-cv-score'), activeLink, threshold);
    drawRssiLosChart($('sh-cv-rssi'), activeLink);
    drawSpectrumChart($('sh-cv-spec'), insp);
}

$('sh-live-btn').onclick = () => {
    paused = !paused;
    if (!paused) selectedEventWallMs = null;
    render();
};

$('sh-gate-btn').onclick = async () => {
    const next = $('sh-gate-btn').getAttribute('aria-checked') !== 'true';
    try {
        await fetchWithTimeout('/api/fall/gates', {
            method: 'POST',
            headers: { 'X-Fall-Control': '1' },
            body: 'shadow=' + (next ? '1' : '0')
        }, 3000);
        pollNow();
    } catch {}
};

window.onresize = () => render();

function schedulePoll(ms) {
    if (pollTimer) clearTimeout(pollTimer);
    pollTimer = setTimeout(pollNow, ms);
}

async function pollNow() {
    pollTimer = 0;
    if (hiddenTab || document.hidden) { schedulePoll(600); return; }
    try {
        if (!paused) {
            const [sRes, pRes] = await Promise.all([
                fetchWithTimeout('/api/fall/shadow', { cache: 'no-store' }, 3000),
                Object.keys(names).length ? Promise.resolve(null) : fetchWithTimeout('/api/prober', { cache: 'no-store' }, 2500).catch(() => null)
            ]);
            if (pRes && pRes.ok) {
                const pd = await pRes.json();
                names = Object.fromEntries((pd.clients || []).map(c => [c.mac.toLowerCase(), c.hostname || c.ip]));
            }
            if (sRes.ok) {
                latestData = await sRes.json();
            }
        }
        render();
    } catch {
        $('sh-status').textContent = 'Mất kết nối';
        $('sh-status').className = 'fm-status-pill';
    } finally {
        schedulePoll(latestData?.running ? 250 : 1200);
    }
}
pollNow();
