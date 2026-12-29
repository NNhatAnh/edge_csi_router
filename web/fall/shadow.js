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
let replayMode = false;
let spanSec = 18;
let replayRel = -4.5;
let playActive = false;
let playTimer = 0;
let scrubInspect = null;
let inspectBusy = false;
let inspectPending = null;
let names = {};
let roleOverrides = {};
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

function timeTicks(span) {
    if (span >= 95) return [-120, -90, -60, -30, 0].filter(t => t >= -span - 0.1);
    if (span >= 45) return [-60, -45, -30, -15, 0].filter(t => t >= -span - 0.1);
    return [-18, -12, -6, 0];
}

function drawReplayBands(ctx, xOf, padT, ph, span, cursorRel) {
    if (!replayMode && selectedEventWallMs == null) return;
    const drawBand = (a, b, fill, lbl) => {
        const lo = Math.max(-span, a), hi = Math.min(0, b);
        if (hi <= lo) return;
        const x1 = xOf(lo), x2 = xOf(hi);
        ctx.fillStyle = fill;
        ctx.fillRect(x1, padT, x2 - x1, ph);
        ctx.fillStyle = 'rgba(226, 232, 240, 0.72)';
        ctx.font = '9px "JetBrains Mono", monospace';
        ctx.textAlign = 'center';
        ctx.textBaseline = 'top';
        if (x2 - x1 >= 18) ctx.fillText(lbl, (x1 + x2) / 2, padT + 3);
    };
    drawBand(cursorRel - 4.0, cursorRel - 1.5, 'rgba(34, 211, 238, 0.13)', 'Pre');
    drawBand(cursorRel + 1.8, cursorRel + 4.3, 'rgba(245, 158, 11, 0.13)', 'Post');
    if (cursorRel >= -span && cursorRel <= 0) {
        const cx = xOf(cursorRel);
        ctx.save();
        ctx.strokeStyle = '#F8FAFC';
        ctx.lineWidth = 1.6;
        ctx.beginPath();
        ctx.moveTo(cx, padT);
        ctx.lineTo(cx, padT + ph);
        ctx.stroke();
        ctx.restore();
    }
}

function drawScoreChart(canvas, link, threshold, span, cursorRel) {
    const { ctx, w, h } = resizeCanvas(canvas);
    ctx.clearRect(0, 0, w, h);
    const padL = 38, padR = 12, padT = 10, padB = 22;
    const pw = Math.max(10, w - padL - padR);
    const ph = Math.max(10, h - padT - padB);
    canvas._chartPlot = { padL, pw, span };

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

    const xOf = tRel => padL + ((Math.max(-span, Math.min(0, tRel)) + span) / span) * pw;
    const yOf = frac => padT + (1 - Math.max(0, Math.min(1, frac))) * ph;

    drawReplayBands(ctx, xOf, padT, ph, span, cursorRel);

    ctx.fillStyle = '#94A3B8';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'top';
    for (const t of timeTicks(span)) {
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
        if (ev.t_rel < -span || ev.t_rel > 0.5) continue;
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

function drawRssiLosChart(canvas, link, span, cursorRel) {
    const { ctx, w, h } = resizeCanvas(canvas);
    ctx.clearRect(0, 0, w, h);
    const padL = 42, padR = 38, padT = 10, padB = 22;
    const pw = Math.max(10, w - padL - padR);
    const ph = Math.max(10, h - padT - padB);
    canvas._chartPlot = { padL, pw, span };
    const series = link?.series || [];

    let rMin = -80, rMax = -30;
    if (series.length) {
        const rs = series.map(p => p[1]).filter(Number.isFinite);
        if (rs.length) {
            const lo = Math.min(...rs), hi = Math.max(...rs);
            const spanR = Math.max(8, (hi - lo) + 4);
            const mid = (hi + lo) / 2;
            rMin = Math.floor(mid - spanR / 2);
            rMax = Math.ceil(mid + spanR / 2);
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

    const xOf = tRel => padL + ((Math.max(-span, Math.min(0, tRel)) + span) / span) * pw;
    drawReplayBands(ctx, xOf, padT, ph, span, cursorRel);

    ctx.fillStyle = '#94A3B8';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'top';
    for (const t of timeTicks(span)) {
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

const ROLE_SHORT = { auto: 'Auto', high: 'Cao', low: 'Thấp' };
const ROLE_LONG = { auto: 'Tự động (có hướng)', high: 'Đặt Cao (~1.2m)', low: 'Đặt Thấp (~0.3m)' };

function roleOf(link) {
    if (!link) return 'auto';
    const mac = link.mac.toLowerCase();
    return link.role || link.inspect?.role || roleOverrides[mac] || 'auto';
}

function minScrubRel(d, link, span) {
    const mr = typeof link?.min_rel === 'number' && link.min_rel < 0 ? link.min_rel : -span;
    return Math.max(-span, Math.min(-0.5, mr));
}

function stopPlayback() {
    playActive = false;
    if (playTimer) { clearInterval(playTimer); playTimer = 0; }
}

function requestScrubInspect(mac, tRel, anchor) {
    if (!mac) return;
    const req = { mac, tRel, anchor };
    if (inspectBusy) { inspectPending = req; return; }
    inspectBusy = true;
    const qs = `mac=${encodeURIComponent(mac)}&t_rel=${req.tRel.toFixed(2)}` +
        (typeof anchor === 'number' && anchor > 0 ? `&anchor=${anchor.toFixed(4)}` : '');
    fetchWithTimeout(`/api/fall/shadow/inspect?${qs}`, { cache: 'no-store' }, 2500)
        .then(r => (r.ok ? r.json() : null))
        .then(res => {
            if (res && res.ok) {
                scrubInspect = res;
                render();
            }
        })
        .catch(() => {})
        .finally(() => {
            inspectBusy = false;
            if (inspectPending) {
                const next = inspectPending;
                inspectPending = null;
                requestScrubInspect(next.mac, next.tRel, next.anchor);
            }
        });
}

function enterReplay(targetRel) {
    replayMode = true;
    if (spanSec < 120) spanSec = 120;
    if (typeof targetRel === 'number' && Number.isFinite(targetRel)) {
        replayRel = targetRel;
    }
    fetchWithTimeout(`/api/fall/shadow?span=${spanSec}`, { cache: 'no-store' }, 3000)
        .then(r => (r.ok ? r.json() : null))
        .then(d => {
            if (d) latestData = d;
            const link = (latestData?.links || []).find(l => l.mac.toLowerCase() === selectedMac) || latestData?.links?.[0];
            if (link) {
                const mn = minScrubRel(latestData, link, spanSec);
                replayRel = Math.max(mn, Math.min(0, replayRel));
                requestScrubInspect(link.mac, replayRel, link.t_anchor);
            }
            render();
        })
        .catch(() => render());
}

function exitReplay() {
    stopPlayback();
    replayMode = false;
    selectedEventWallMs = null;
    scrubInspect = null;
    replayRel = -4.5;
    pollNow();
}

function setReplayCursor(nextRel) {
    const links = latestData?.links || [];
    const activeLink = links.find(l => l.mac.toLowerCase() === selectedMac) || null;
    const span = Math.max(18, latestData?.span_s || spanSec);
    const mn = minScrubRel(latestData, activeLink, span);
    replayRel = Math.max(mn, Math.min(0, Math.round(nextRel * 10) / 10));
    selectedEventWallMs = null;
    if (!replayMode) {
        enterReplay(replayRel);
        return;
    }
    if (activeLink) {
        requestScrubInspect(activeLink.mac, replayRel, activeLink.t_anchor);
    }
    render();
}

function render() {
    const d = latestData;
    const links = d?.links || [];
    const gateOn = Boolean(d?.shadow_gate);
    const threshold = typeof d?.threshold === 'number' ? d.threshold : 0.32;
    const activeSpan = Math.max(18, d?.span_s || spanSec);

    $('sh-status').textContent = !d ? 'Mất kết nối'
        : replayMode ? (playActive ? '▶ Đang phát tua' : '⏪ Đang tua lại')
        : d.running ? '● Đang thu' : 'Đã dừng';
    $('sh-status').className = 'fm-status-pill ' + (replayMode ? 'review' : (d?.running ? 'live' : ''));
    $('sh-live-btn').textContent = replayMode ? '● Về trực tiếp' : '⏸ Tua lại / Khóa';
    $('sh-replay-btn').textContent = replayMode ? '● Về trực tiếp' : '⏪ Tua lại';
    $('sh-replay-btn').setAttribute('aria-checked', String(replayMode));
    $('sh-gate-btn').setAttribute('aria-checked', String(gateOn));
    $('sh-gate-lbl').textContent = gateOn ? 'Bật · Lọc' : 'Chỉ đo';
    $('sh-c1-title').textContent = `1. Độ phủ bóng & Độ lệch phổ theo thời gian (${Math.round(activeSpan)} giây gần nhất)`;

    document.querySelectorAll('#sh-span-grp .sh-mini-btn').forEach(btn => {
        btn.classList.toggle('active', Number(btn.dataset.span) === spanSec);
    });

    const strip = $('sh-tx-strip');
    strip.replaceChildren();
    if (!selectedMac || !links.some(l => l.mac.toLowerCase() === selectedMac)) {
        selectedMac = links[0]?.mac?.toLowerCase() || '';
    }
    links.forEach((l, i) => {
        const mac = l.mac.toLowerCase();
        const role = roleOf(l);
        const btn = document.createElement('button');
        btn.type = 'button';
        btn.className = 'fm-tx-pill' + (mac === selectedMac ? ' active' : '');
        btn.style.setProperty('--tx', TX_COLORS[i % TX_COLORS.length]);
        const name = names[mac] || (`TX ${i + 1} · ${mac.slice(-5).toUpperCase()}`);
        const pct = l.inspect?.ready ? (Math.round(l.inspect.score * 100) + '%') : '—';
        btn.innerHTML = '<i class="fm-tx-dot"></i><span class="fm-tx-lbl"></span><span class="sh-tx-role"></span><span class="fm-tx-score"></span>';
        btn.querySelector('.fm-tx-lbl').textContent = name;
        const rEl = btn.querySelector('.sh-tx-role');
        rEl.textContent = ROLE_SHORT[role] || 'Auto';
        rEl.className = 'sh-tx-role ' + role;
        btn.querySelector('.fm-tx-score').textContent = pct;
        btn.onclick = () => {
            selectedMac = mac;
            selectedEventWallMs = null;
            if (replayMode) requestScrubInspect(l.mac, replayRel, l.t_anchor);
            render();
        };
        strip.append(btn);
    });

    const activeLink = links.find(l => l.mac.toLowerCase() === selectedMac) || null;
    const activeRole = roleOf(activeLink);
    const activeName = activeLink
        ? (names[selectedMac] || selectedMac.toUpperCase())
        : '—';
    $('sh-role-tx').textContent = activeName;
    document.querySelectorAll('#sh-role-group .sh-role-btn').forEach(btn => {
        btn.disabled = !activeLink;
        btn.classList.toggle('active', Boolean(activeLink) && btn.dataset.role === activeRole);
    });

    const scrubEl = $('sh-scrub');
    const mnRel = minScrubRel(d, activeLink, activeSpan);
    scrubEl.min = mnRel.toFixed(1);
    scrubEl.max = '0';
    scrubEl.disabled = !activeLink;
    const cursorRel = replayMode ? replayRel : -4.5;
    scrubEl.value = Math.max(mnRel, Math.min(0, cursorRel)).toFixed(1);
    $('sh-scrub-lbl').textContent = replayMode
        ? `${replayRel.toFixed(1)}s · Pre[${(replayRel - 4).toFixed(1)}..${(replayRel - 1.5).toFixed(1)}]`
        : 'Trực tiếp (-4.5s)';
    $('sh-play-btn').textContent = playActive ? '⏸ Dừng' : '▶ Phát';
    $('sh-play-btn').classList.toggle('play-on', playActive);
    ['sh-step-m5', 'sh-step-m05', 'sh-play-btn', 'sh-step-p05', 'sh-step-p5'].forEach(id => {
        $(id).disabled = !activeLink;
    });

    const evs = activeLink?.events || [];
    const activeEvent = selectedEventWallMs != null
        ? evs.find(e => e.wall_ms === selectedEventWallMs) || null
        : null;
    const matchedScrub = replayMode && scrubInspect && scrubInspect.mac?.toLowerCase() === selectedMac
        ? scrubInspect
        : null;

    const fused = activeEvent?.fused?.active ? activeEvent.fused
        : (matchedScrub?.fused?.active ? matchedScrub.fused : (d?.fused || null));
    const fPill = $('sh-fused-pill');
    if (fused && fused.active) {
        const fPct = Math.round(fused.score * 100);
        const lPct = Math.round(fused.low_score * 100);
        const hcPct = Math.round(fused.high_clear * 100);
        const hbPct = Math.round(fused.high_block * 100);
        fPill.className = 'sh-fused-pill ' + (fused.pass ? 'pass' : 'block');
        fPill.textContent = `Ghép Cao + Thấp: ${fPct}% (${fused.pass ? 'ĐẠT NGÃ' : 'CHẶN'}) · Low ${lPct}% | Thoáng Cao ${hcPct}% | Che Cao ${hbPct}%`;
    } else if (d?.fused?.configured) {
        fPill.className = 'sh-fused-pill';
        fPill.textContent = 'Ghép Cao + Thấp: Đã gán đôi TX · chờ đủ ~9s mẫu Pre/Post…';
    } else {
        fPill.className = 'sh-fused-pill';
        fPill.textContent = 'Ghép Cao + Thấp: Chưa kích hoạt (chọn 1 TX Cao & 1 TX Thấp)';
    }

    const modeTag = gateOn ? `BẬT lọc (${Math.round(threshold * 100)}%)` : 'CHỈ ĐO (an toàn)';
    if (replayMode) {
        $('sh-note').textContent = `${modeTag} · CHẾ ĐỘ TUA LẠI tại mốc ${replayRel.toFixed(1)}s: vùng xanh Pre [${(replayRel - 4).toFixed(1)}..${(replayRel - 1.5).toFixed(1)}s] vs vùng cam Post [${(replayRel + 1.8).toFixed(1)}..${(replayRel + 4.3).toFixed(1)}s]. Kéo thanh trượt hoặc nhấp trực tiếp lên biểu đồ.`;
    } else if (fused && fused.active) {
        $('sh-note').textContent = `${modeTag} · Đang ghép 2 tầng: TX Thấp bị che + TX Cao thoáng => Ngã thật; TX Cao bị che + TX Thấp thoáng => Đứng lên (bị phạt chặn).`;
    } else if (activeRole === 'low') {
        $('sh-note').textContent = `${modeTag} · Vai trò ${ROLE_LONG.low}: chỉ cộng điểm khi vùng thấp SỤT sóng sau event và phạt nếu sóng thoáng lên (đứng dậy).`;
    } else if (activeRole === 'high') {
        $('sh-note').textContent = `${modeTag} · Vai trò ${ROLE_LONG.high}: phạt mạnh nếu vùng cao bị CHE thêm (+dB sau event, dấu hiệu đứng lên/đi ngang).`;
    } else {
        $('sh-note').textContent = `${modeTag} · Vai trò ${ROLE_LONG.auto}: dùng điểm phủ bóng CÓ HƯỚNG (loại bỏ abs() đối xứng cũ). Gán 1 TX Cao + 1 TX Thấp để kích hoạt ghép 2 tầng.`;
    }

    const insp = activeEvent ? activeEvent.inspect
        : (matchedScrub ? matchedScrub.inspect : activeLink?.inspect);

    if (insp && insp.ready) {
        const pct = Math.round(insp.score * 100);
        const pass = insp.pass;
        $('sh-card-score').className = 'sh-kpi-card ' + (pass ? 'pass' : 'low');
        $('sh-kpi-score').textContent = `${pct}%`;
        $('sh-tag-pass').textContent = `${ROLE_SHORT[insp.role || activeRole] || 'Auto'} · ` +
            (pass ? `ĐẠT (>=${Math.round(threshold * 100)}%)` : `THẤP (<${Math.round(threshold * 100)}%)`);
        $('sh-kpi-samples').textContent = `Pre ${insp.pre_samples} mẫu · Post ${insp.post_samples} mẫu`;
        $('sh-kpi-tone').textContent = `${Math.round(insp.tone_shift * 100)}%`;
        const sgn = insp.rssi_drop_db >= 0 ? '+' : '';
        const rssiHint = insp.rssi_drop_db >= 0.4 ? 'Sụt' : insp.rssi_drop_db <= -0.4 ? 'Thoáng' : 'Ổn định';
        $('sh-kpi-rssi').textContent = `${sgn}${insp.rssi_drop_db.toFixed(1)} dB`;
        $('sh-kpi-rssi-pair').textContent = `${rssiHint} · ${insp.pre_rssi_dbm.toFixed(1)} → ${insp.post_rssi_dbm.toFixed(1)} dBm`;
        const lSgn = insp.los_drop >= 0 ? '+' : '';
        const losHint = insp.los_drop >= 0.03 ? 'Che tia' : insp.los_drop <= -0.03 ? 'Rõ tia' : 'Ít đổi';
        $('sh-kpi-los').textContent = `${lSgn}${Math.round(insp.los_drop * 100)}%`;
        $('sh-kpi-los-pair').textContent = `${losHint} · ${Math.round(insp.pre_los_ratio * 100)}% → ${Math.round(insp.post_los_ratio * 100)}%`;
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
        : (replayMode
            ? `3. Phổ 54 Subcarrier tại mốc tua ${replayRel.toFixed(1)}s`
            : '3. Phổ 54 Subcarrier: Trước (Pre) vs Sau (Post)');
    $('sh-ev-mode').textContent = activeEvent
        ? 'Đang soi 1 sự kiện'
        : (replayMode ? `Tua lại (${replayRel.toFixed(1)}s)` : 'Đang xem trực tiếp');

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
            const fTxt = ev.fused?.active ? ` · Ghép <b>${Math.round(ev.fused.score * 100)}%</b>` : '';
            const cls = ev.blocked ? 'blocked' : 'alarm';
            const tag = ev.blocked ? 'BỊ CHẶN' : 'CẢNH BÁO NGÃ';
            btn.innerHTML = `<span><b class="mono">${tm}</b> · Điểm ngã <b>${ev.fall_score.toFixed(2)}</b> · Phủ bóng <b>${shPct}%</b>${fTxt} (ΔTone ${tPct}%)</span><span class="sh-ev-pill ${cls}">${tag}</span>`;
            btn.onclick = () => {
                if (selectedEventWallMs === ev.wall_ms) {
                    exitReplay();
                    return;
                }
                selectedEventWallMs = ev.wall_ms;
                replayMode = true;
                stopPlayback();
                replayRel = typeof ev.t_rel === 'number' ? ev.t_rel : -4.5;
                if (spanSec < Math.abs(replayRel) + 5 && spanSec < 120) {
                    spanSec = Math.abs(replayRel) > 55 ? 120 : 60;
                }
                scrubInspect = { mac: activeLink?.mac || selectedMac, t_rel: replayRel, inspect: ev.inspect, fused: ev.fused };
                render();
            };
            evList.append(btn);
        }
    }

    drawScoreChart($('sh-cv-score'), activeLink, threshold, activeSpan, cursorRel);
    drawRssiLosChart($('sh-cv-rssi'), activeLink, activeSpan, cursorRel);
    drawSpectrumChart($('sh-cv-spec'), insp);
}

$('sh-live-btn').onclick = () => { if (replayMode) exitReplay(); else enterReplay(-4.5); };
$('sh-replay-btn').onclick = () => { if (replayMode) exitReplay(); else enterReplay(-4.5); };

document.querySelectorAll('#sh-span-grp .sh-mini-btn').forEach(btn => {
    btn.onclick = () => {
        spanSec = Number(btn.dataset.span) || 18;
        if (replayMode) enterReplay(replayRel); else pollNow();
    };
});

$('sh-scrub').oninput = e => {
    stopPlayback();
    setReplayCursor(parseFloat(e.target.value));
};
$('sh-step-m5').onclick = () => { stopPlayback(); setReplayCursor((replayMode ? replayRel : -4.5) - 5.0); };
$('sh-step-m05').onclick = () => { stopPlayback(); setReplayCursor((replayMode ? replayRel : -4.5) - 0.5); };
$('sh-step-p05').onclick = () => { stopPlayback(); setReplayCursor((replayMode ? replayRel : -4.5) + 0.5); };
$('sh-step-p5').onclick = () => { stopPlayback(); setReplayCursor((replayMode ? replayRel : -4.5) + 5.0); };

$('sh-play-btn').onclick = () => {
    if (playActive) {
        stopPlayback();
        render();
        return;
    }
    if (!replayMode) {
        const activeLink = (latestData?.links || []).find(l => l.mac.toLowerCase() === selectedMac) || null;
        const mn = minScrubRel(latestData, activeLink, Math.max(18, latestData?.span_s || 120));
        enterReplay(Math.max(mn, -25));
    }
    playActive = true;
    playTimer = setInterval(() => {
        if (!replayMode || !playActive) { stopPlayback(); render(); return; }
        if (replayRel >= -0.05) {
            stopPlayback();
            render();
            return;
        }
        setReplayCursor(Math.min(0, replayRel + 0.3));
    }, 300);
    render();
};

[$('sh-cv-score'), $('sh-cv-rssi')].forEach(cv => {
    cv.style.cursor = 'crosshair';
    cv.onclick = e => {
        const p = cv._chartPlot;
        if (!p) return;
        const rect = cv.getBoundingClientRect();
        const x = e.clientX - rect.left;
        const frac = Math.max(0, Math.min(1, (x - p.padL) / Math.max(1, p.pw)));
        const tRel = -p.span + frac * p.span;
        stopPlayback();
        setReplayCursor(tRel);
    };
});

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

document.querySelectorAll('#sh-role-group .sh-role-btn').forEach(btn => {
    btn.onclick = async () => {
        if (!selectedMac) return;
        const role = btn.dataset.role || 'auto';
        roleOverrides[selectedMac] = role;
        try {
            const res = await fetchWithTimeout('/api/fall/shadow_role', {
                method: 'POST',
                headers: {
                    'X-Fall-Control': '1',
                    'Content-Type': 'application/x-www-form-urlencoded'
                },
                body: `mac=${encodeURIComponent(selectedMac)}&role=${encodeURIComponent(role)}`
            }, 3000);
            if (res.ok) {
                latestData = await res.json();
                if (replayMode) {
                    const link = (latestData?.links || []).find(l => l.mac.toLowerCase() === selectedMac);
                    if (link) requestScrubInspect(link.mac, replayRel, link.t_anchor);
                }
            }
        } catch {}
        render();
    };
});

window.onresize = () => render();

function schedulePoll(ms) {
    if (pollTimer) clearTimeout(pollTimer);
    pollTimer = setTimeout(pollNow, ms);
}

async function pollNow() {
    pollTimer = 0;
    if (hiddenTab || document.hidden) { schedulePoll(600); return; }
    try {
        if (!replayMode) {
            const [sRes, pRes] = await Promise.all([
                fetchWithTimeout(`/api/fall/shadow?span=${spanSec}`, { cache: 'no-store' }, 3000),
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
