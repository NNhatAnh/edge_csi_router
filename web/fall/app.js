'use strict';
const $ = id => document.getElementById(id);
const stage = $('fm-stage');
const host = new URL('/', location.href);
host.port = '5243';

let currentLang = (new URLSearchParams(location.search).get('lang') ||
    localStorage.getItem('edge_csi_lang')) === 'en' ? 'en' : 'vi';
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
document.documentElement.lang = currentLang;
translateLabels(document);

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

$('config').href = host.href;
function send(type) { if (parent !== window) parent.postMessage(type, host.origin); }
$('config').onclick = e => { if (parent !== window) { e.preventDefault(); send('fall-config'); } };

const TX_COLORS = ['#22D3EE', '#38BDF8', '#34D399', '#A78BFA', '#F472B6', '#FB923C', '#2DD4BF', '#818CF8'];
let tracks = [], names = {}, key = '', activeModel = '', running = false, frozen = false;
let cursor = null, origin = 0, originLocked = false, offline = false, spanSec = 10;
let viewMode = 'overlay', userPickedMode = false, focusMac = null, hoveredMac = null;
let structureKey = '', dom = null;

// Smooth 60 FPS timeline state
let dataEnd = 0, smoothEnd = 0, lastPollWallMs = 0, lastProgressWallMs = 0, lastFrameWallMs = 0;
let rafId = 0, pollTimer = 0, pollInFlight = false, sparkDirty = true;
let scoreYBoundsCache = new Map(); // chartKey -> { lo, hi }
let rmsYBoundsCache = new Map();   // mac -> { lo, hi }

const clamp = (v, lo, hi) => Math.max(lo, Math.min(hi, v));
const clock = t => Math.max(0, t - origin).toFixed(1) + ' s';
const isLogitModel = s => s?.score_unit === 'logit' || ['v131', 'v131t', 'v13_10s'].includes(activeModel);
const fallbackTau = () => activeModel === 'v131t' ? -0.940247 : -0.945554;
const fmtScore = (v, logit) => v == null || !Number.isFinite(v) ? '—' : (logit ? v.toFixed(2) : (v * 100).toFixed(1) + '%');
const rawEnd = () => Math.max(origin, ...tracks.map(a => Number.isFinite(a.snap?.t) ? a.snap.t : origin));
const displayEndNow = () => (frozen || !running || offline || !tracks.length) ? rawEnd() : Math.max(origin, smoothEnd);
const near = (rows, t) => rows.reduce((best, p) => !best || Math.abs(p[0] - t) < Math.abs(best[0] - t) ? p : best, null);

function hexAlpha(hex, alpha) {
    const m = /^#?([0-9a-f]{2})([0-9a-f]{2})([0-9a-f]{2})$/i.exec(hex);
    if (!m) return `rgba(34,211,238,${alpha})`;
    return `rgba(${parseInt(m[1], 16)},${parseInt(m[2], 16)},${parseInt(m[3], 16)},${alpha})`;
}

function roundRectPath(ctx, x, y, w, h, r) {
    ctx.beginPath();
    ctx.moveTo(x + r, y);
    ctx.lineTo(x + w - r, y);
    ctx.quadraticCurveTo(x + w, y, x + w, y + r);
    ctx.lineTo(x + w, y + h - r);
    ctx.quadraticCurveTo(x + w, y + h, x + w - r, y + h);
    ctx.lineTo(x + r, y + h);
    ctx.quadraticCurveTo(x, y + h, x, y + h - r);
    ctx.lineTo(x, y + r);
    ctx.quadraticCurveTo(x, y, x + r, y);
    ctx.closePath();
}

// Keep 1 anchor point immediately before `start` and 1 immediately after `endT`
// so sparse event-driven series (Fall 1.3 with dt = 2.1..9.0 s) never vanish.
function sliceWithAnchors(rows, start, endT, getVal) {
    if (!rows || !rows.length) return [];
    let firstIn = -1, lastIn = -1;
    for (let i = 0; i < rows.length; i++) {
        const t = rows[i][0];
        if (t >= start && t <= endT) {
            if (firstIn < 0) firstIn = i;
            lastIn = i;
        }
    }
    if (firstIn < 0) {
        let prev = -1, next = -1;
        for (let i = 0; i < rows.length; i++) {
            const t = rows[i][0];
            if (t < start && (!getVal || Number.isFinite(getVal(rows[i])))) prev = i;
            else if (t > endT && next < 0 && (!getVal || Number.isFinite(getVal(rows[i])))) next = i;
        }
        const res = [];
        if (prev >= 0) res.push(rows[prev]);
        if (next >= 0) res.push(rows[next]);
        return res;
    }
    let lo = firstIn, hi = lastIn;
    for (let i = firstIn - 1; i >= 0; i--) {
        if (!getVal || Number.isFinite(getVal(rows[i]))) { lo = i; break; }
    }
    for (let i = lastIn + 1; i < rows.length; i++) {
        if (!getVal || Number.isFinite(getVal(rows[i]))) { hi = i; break; }
    }
    return rows.slice(lo, hi + 1);
}

function append(rows, points, tKeep) {
    if (!Array.isArray(points) || !points.length) return rows;
    for (const p of points) {
        if (!rows.length || p[0] > rows[rows.length - 1][0] + 1e-6) {
            rows.push(p);
        }
    }
    const cutoff = tKeep - 65;
    let drop = 0;
    while (drop < rows.length && rows[drop][0] < cutoff) drop++;
    return drop > 0 ? rows.slice(drop) : rows;
}

function bindCanvasScrub(canvas) {
    let dragging = false;
    const seekAt = e => {
        const rect = canvas.getBoundingClientRect();
        const padL = 44;
        const padR = Math.max(58, rect.width * 0.09);
        const plotW = Math.max(20, rect.width - padL - padR);
        const ratio = clamp((e.clientX - rect.left - padL) / plotW, 0, 1);
        inspect((canvas._start ?? origin) + ratio * (canvas._span ?? spanSec));
    };
    canvas.addEventListener('pointerdown', e => { dragging = true; canvas.setPointerCapture(e.pointerId); seekAt(e); });
    canvas.addEventListener('pointermove', e => { if (dragging) seekAt(e); });
    canvas.addEventListener('pointerup', () => { dragging = false; });
    canvas.addEventListener('pointercancel', () => { dragging = false; });
}

function create(links) {
    cursor = null;
    frozen = false;
    structureKey = '';
    dom = null;
    originLocked = false;
    origin = 0;
    dataEnd = 0;
    smoothEnd = 0;
    lastPollWallMs = 0;
    lastProgressWallMs = 0;
    scoreYBoundsCache.clear();
    rmsYBoundsCache.clear();
    tracks = links.map(({ mac, snapshot }, i) => ({
        seq: i,
        mac: mac.toLowerCase(),
        color: TX_COLORS[i % TX_COLORS.length],
        snap: snapshot,
        rms: [],
        pred: [],
        heat: [],
        count: 0,
        updated: Date.now(),
        lastT: Number.isFinite(snapshot?.t) ? snapshot.t : 0
    }));
    if (!focusMac || !tracks.some(t => t.mac === focusMac)) {
        focusMac = tracks[0]?.mac || null;
    }
    if (!userPickedMode) {
        viewMode = tracks.length <= 1 ? 'single' : tracks.length === 2 ? 'compare' : 'overlay';
    }
    sparkDirty = true;
}

function inspect(t) {
    const tEnd = rawEnd();
    const tMin = Math.max(origin, tEnd - 60);
    frozen = true;
    cursor = clamp(t, tMin, tEnd);
    sparkDirty = true;
    updateUiAndCharts();
}

function returnLive() {
    cursor = null;
    frozen = false;
    smoothEnd = rawEnd();
    dataEnd = smoothEnd;
    lastPollWallMs = performance.now();
    sparkDirty = true;
    updateUiAndCharts();
    ensureRafLoop();
}

$('seek').oninput = e => inspect(origin + Number(e.target.value));
$('latest').onclick = () => returnLive();
$('pause').onclick = () => frozen ? returnLive() : inspect(rawEnd());
$('step-back').onclick = () => inspect((cursor ?? rawEnd()) - 1);
$('step-fwd').onclick = () => {
    const tEnd = rawEnd();
    const next = (cursor ?? tEnd) + 1;
    if (next >= tEnd - 0.15) returnLive();
    else inspect(next);
};

$('span-btns').querySelectorAll('button').forEach(btn => {
    btn.onclick = () => {
        spanSec = Number(btn.dataset.span);
        $('span-btns').querySelectorAll('button').forEach(b => b.setAttribute('aria-pressed', String(b === btn)));
        sparkDirty = true;
        updateUiAndCharts();
    };
});

$('modeSwitch').querySelectorAll('button').forEach(btn => {
    btn.onclick = () => {
        if (btn.disabled) return;
        viewMode = btn.dataset.mode;
        userPickedMode = true;
        structureKey = '';
        sparkDirty = true;
        updateUiAndCharts();
    };
});

window.onresize = () => {
    sparkDirty = true;
    updateUiAndCharts();
};

function drawSparkline(start, span, mark, tEnd, tau, logit) {
    const canvas = $('fm-sparkline');
    if (!canvas) return;
    const w = canvas.clientWidth, h = canvas.clientHeight;
    if (w < 60 || h < 20) return;
    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    if (canvas.width !== Math.round(w * dpr) || canvas.height !== Math.round(h * dpr)) {
        canvas.width = Math.round(w * dpr);
        canvas.height = Math.round(h * dpr);
    }
    const ctx = canvas.getContext('2d');
    ctx.save();
    ctx.scale(dpr, dpr);
    ctx.fillStyle = '#07111C';
    ctx.fillRect(0, 0, w, h);

    const winMin = Math.max(origin, tEnd - 60);
    const winSpan = Math.max(5, tEnd - winMin);
    const xOf = t => clamp(((t - winMin) / winSpan) * w, 0, w);
    const src = viewMode === 'single' ? tracks.filter(tx => tx.mac === focusMac) : tracks;
    const lo = logit ? -6 : 0;
    const hi = logit ? 6 : 1.0;
    const yOf = v => h - 5 - clamp((v - lo) / (hi - lo), 0, 1) * (h - 10);

    const yTau = yOf(tau);
    ctx.strokeStyle = 'rgba(245, 158, 11, 0.38)';
    ctx.setLineDash([3, 3]);
    ctx.beginPath();
    ctx.moveTo(0, yTau);
    ctx.lineTo(w, yTau);
    ctx.stroke();
    ctx.setLineDash([]);

    const bins = Math.min(140, Math.max(40, Math.floor(w / 5)));
    const maxVals = new Array(bins).fill(null);
    for (const tx of src) {
        for (const row of tx.pred) {
            if (row[0] < winMin || row[0] > tEnd || !Number.isFinite(row[2])) continue;
            const bi = clamp(Math.floor(((row[0] - winMin) / winSpan) * (bins - 1)), 0, bins - 1);
            if (maxVals[bi] == null || row[2] > maxVals[bi]) maxVals[bi] = row[2];
        }
    }
    ctx.beginPath();
    let started = false;
    for (let i = 0; i < bins; i++) {
        if (maxVals[i] == null) continue;
        const x = (i / (bins - 1)) * w;
        const y = yOf(maxVals[i]);
        if (!started) { ctx.moveTo(x, y); started = true; }
        else ctx.lineTo(x, y);
    }
    if (started) {
        ctx.strokeStyle = 'rgba(34, 211, 238, 0.72)';
        ctx.lineWidth = 1.4;
        ctx.stroke();
    }

    for (const tx of src) {
        for (const al of (tx.snap.alarms || [])) {
            if (al.t < winMin || al.t > tEnd) continue;
            const px = xOf(al.t);
            ctx.strokeStyle = 'rgba(239, 68, 68, 0.85)';
            ctx.lineWidth = 1.5;
            ctx.beginPath();
            ctx.moveTo(px, 6);
            ctx.lineTo(px, h - 2);
            ctx.stroke();
            ctx.fillStyle = '#EF4444';
            ctx.beginPath();
            ctx.arc(px, 6, 3.2, 0, Math.PI * 2);
            ctx.fill();
        }
    }

    const vx1 = xOf(start);
    const vx2 = xOf(Math.min(tEnd, start + span));
    const vw = Math.max(8, vx2 - vx1);
    ctx.fillStyle = 'rgba(34, 211, 238, 0.14)';
    ctx.fillRect(vx1, 1, vw, h - 2);
    ctx.strokeStyle = 'rgba(34, 211, 238, 0.85)';
    ctx.lineWidth = 1.5;
    ctx.strokeRect(vx1 + 0.5, 1.5, vw - 1, h - 3);

    const mx = xOf(mark);
    ctx.strokeStyle = '#F8FAFC';
    ctx.lineWidth = 1.8;
    ctx.beginPath();
    ctx.moveTo(mx, 0);
    ctx.lineTo(mx, h);
    ctx.stroke();

    ctx.restore();
}

function getDampedRmsBounds(mac, rows) {
    let minV = Infinity, maxV = -Infinity;
    for (const p of rows) {
        const v = p[1];
        if (!Number.isFinite(v)) continue;
        if (v < minV) minV = v;
        if (v > maxV) maxV = v;
    }
    if (!Number.isFinite(minV) || !Number.isFinite(maxV)) return { lo: 0, hi: 5 };
    const pad = Math.max(0.4, (maxV - minV) * 0.18);
    const tgtLo = Math.max(0, minV - pad);
    const tgtHi = Math.max(tgtLo + 1.0, maxV + pad);
    const prev = rmsYBoundsCache.get(mac);
    if (!prev) {
        const init = { lo: tgtLo, hi: tgtHi };
        rmsYBoundsCache.set(mac, init);
        return init;
    }
    // Expand quickly, shrink gently so the RMS wave never flickers vertically
    prev.lo += (tgtLo - prev.lo) * (tgtLo < prev.lo ? 0.35 : 0.06);
    prev.hi += (tgtHi - prev.hi) * (tgtHi > prev.hi ? 0.35 : 0.06);
    return prev;
}

function getDampedScoreBounds(cacheKey, list, start, endT, logit, tau) {
    if (!logit) return { lo: 0, hi: 1 };
    let tgtLo = Math.min(-6, Math.floor(tau - 4));
    let tgtHi = Math.max(6, Math.ceil(tau + 3));
    for (const tx of list) {
        const rows = sliceWithAnchors(tx.pred, start, endT, r => r[2]);
        for (const r of rows) {
            if (!Number.isFinite(r[2])) continue;
            // Keep axis readable around threshold; clamp extreme negative logits visually in range
            const v = Math.max(-24, Math.min(12, r[2]));
            if (v < tgtLo) tgtLo = Math.floor(v - 1);
            if (v > tgtHi) tgtHi = Math.ceil(v + 1);
        }
    }
    const prev = scoreYBoundsCache.get(cacheKey);
    if (!prev) {
        const init = { lo: tgtLo, hi: tgtHi };
        scoreYBoundsCache.set(cacheKey, init);
        return init;
    }
    prev.lo += (tgtLo - prev.lo) * (tgtLo < prev.lo ? 0.25 : 0.05);
    prev.hi += (tgtHi - prev.hi) * (tgtHi > prev.hi ? 0.25 : 0.05);
    return prev;
}

function drawRmsCanvas(canvas, tx, start, span) {
    const w = canvas.clientWidth, h = canvas.clientHeight;
    if (w < 60 || h < 36) return;
    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    if (canvas.width !== Math.round(w * dpr) || canvas.height !== Math.round(h * dpr)) {
        canvas.width = Math.round(w * dpr);
        canvas.height = Math.round(h * dpr);
    }
    canvas._start = start;
    canvas._span = span;

    const ctx = canvas.getContext('2d');
    ctx.save();
    ctx.scale(dpr, dpr);

    const padL = 44;
    const padR = Math.max(58, w * 0.09);
    const padT = 8;
    const padB = 18;
    const plotW = Math.max(40, w - padL - padR);
    const plotH = Math.max(20, h - padT - padB);
    const endT = start + span;
    const rows = sliceWithAnchors(tx.rms, start, endT, p => p[1]);
    const { lo, hi } = getDampedRmsBounds(tx.mac, rows);
    const range = Math.max(1e-4, hi - lo);
    const xOf = t => padL + ((t - start) / span) * plotW;
    const yOf = v => padT + plotH - ((v - lo) / range) * plotH;

    ctx.fillStyle = '#07111C';
    ctx.fillRect(0, 0, w, h);

    ctx.font = '9.5px "JetBrains Mono", Consolas, monospace';
    ctx.textAlign = 'right';
    ctx.textBaseline = 'middle';
    for (let i = 0; i <= 2; i++) {
        const v = lo + (range * i) / 2;
        const y = yOf(v);
        ctx.strokeStyle = 'rgba(148, 163, 184, 0.1)';
        ctx.lineWidth = 1;
        ctx.beginPath();
        ctx.moveTo(padL, y);
        ctx.lineTo(w - 8, y);
        ctx.stroke();
        ctx.fillStyle = '#64748B';
        ctx.fillText(v.toFixed(1), padL - 7, y);
    }

    ctx.save();
    ctx.beginPath();
    ctx.rect(padL, padT - 2, plotW + padR - 8, plotH + 4);
    ctx.clip();

    if (rows.length) {
        const gapBreakS = 0.65;
        let seg = [];
        const flushSeg = () => {
            if (!seg.length) return;
            if (seg.length === 1) {
                ctx.fillStyle = tx.color;
                ctx.beginPath();
                ctx.arc(seg[0].x, seg[0].y, 2, 0, Math.PI * 2);
                ctx.fill();
                seg = [];
                return;
            }
            const aGrad = ctx.createLinearGradient(0, padT, 0, padT + plotH);
            aGrad.addColorStop(0, hexAlpha(tx.color, 0.24));
            aGrad.addColorStop(1, hexAlpha(tx.color, 0.0));
            ctx.beginPath();
            ctx.moveTo(seg[0].x, seg[0].y);
            for (let i = 1; i < seg.length; i++) ctx.lineTo(seg[i].x, seg[i].y);
            ctx.lineTo(seg[seg.length - 1].x, padT + plotH);
            ctx.lineTo(seg[0].x, padT + plotH);
            ctx.closePath();
            ctx.fillStyle = aGrad;
            ctx.fill();

            ctx.beginPath();
            ctx.moveTo(seg[0].x, seg[0].y);
            for (let i = 1; i < seg.length; i++) ctx.lineTo(seg[i].x, seg[i].y);
            ctx.strokeStyle = tx.color;
            ctx.lineWidth = 1.6;
            ctx.lineJoin = 'round';
            ctx.stroke();
            seg = [];
        };

        let prevT = null;
        for (const p of rows) {
            if (!Number.isFinite(p[1])) continue;
            if (prevT != null && p[0] - prevT > gapBreakS) flushSeg();
            seg.push({ x: xOf(p[0]), y: yOf(p[1]), v: p[1], t: p[0] });
            prevT = p[0];
        }
        const lastRaw = seg.at(-1);
        flushSeg();

        if (lastRaw && lastRaw.x >= padL && lastRaw.x <= w - 10) {
            ctx.beginPath();
            ctx.arc(lastRaw.x, lastRaw.y, 3.0, 0, Math.PI * 2);
            ctx.fillStyle = '#F8FAFC';
            ctx.fill();
            ctx.lineWidth = 1.6;
            ctx.strokeStyle = tx.color;
            ctx.stroke();
        }
    } else {
        ctx.fillStyle = '#64748B';
        ctx.font = '10.5px "Segoe UI", sans-serif';
        ctx.textAlign = 'center';
        ctx.textBaseline = 'middle';
        ctx.fillText(ui('Đang chờ luồng CSI 50 Hz…', 'Waiting for the 50 Hz CSI stream…'), padL + plotW / 2, padT + plotH / 2);
    }

    if (cursor != null) {
        const cx = xOf(cursor);
        if (cx >= padL && cx <= w - 8) {
            ctx.strokeStyle = 'rgba(241, 245, 249, 0.78)';
            ctx.lineWidth = 1.2;
            ctx.beginPath();
            ctx.moveTo(cx, padT);
            ctx.lineTo(cx, padT + plotH);
            ctx.stroke();
        }
    }
    ctx.restore();

    ctx.strokeStyle = 'rgba(41, 64, 82, 0.55)';
    ctx.lineWidth = 1;
    ctx.strokeRect(padL, padT, plotW + padR - 8, plotH);
    ctx.restore();
}

function drawScoreCanvas(canvas, list, start, span, yBounds, opts) {
    const w = canvas.clientWidth, h = canvas.clientHeight;
    if (w < 60 || h < 50) return;
    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    if (canvas.width !== Math.round(w * dpr) || canvas.height !== Math.round(h * dpr)) {
        canvas.width = Math.round(w * dpr);
        canvas.height = Math.round(h * dpr);
    }
    canvas._start = start;
    canvas._span = span;

    const ctx = canvas.getContext('2d');
    ctx.save();
    ctx.scale(dpr, dpr);

    const padL = 44;
    const padR = Math.max(58, w * 0.09);
    const padT = 16;
    const padB = 24;
    const plotW = Math.max(40, w - padL - padR);
    const plotH = Math.max(40, h - padT - padB);
    const { lo, hi } = yBounds;
    const range = Math.max(1e-6, hi - lo);
    const xOf = t => padL + ((t - start) / span) * plotW;
    const yOf = v => padT + plotH - ((v - lo) / range) * plotH;
    const yTau = clamp(yOf(opts.tau), padT, padT + plotH);

    ctx.fillStyle = '#07111C';
    ctx.fillRect(0, 0, w, h);

    if (yTau > padT) {
        const dz = ctx.createLinearGradient(0, padT, 0, yTau);
        dz.addColorStop(0, 'rgba(239, 68, 68, 0.16)');
        dz.addColorStop(1, 'rgba(239, 68, 68, 0.05)');
        ctx.fillStyle = dz;
        ctx.fillRect(padL, padT, plotW + padR - 8, yTau - padT);
    }

    ctx.font = '10px "JetBrains Mono", Consolas, monospace';
    ctx.textAlign = 'right';
    ctx.textBaseline = 'middle';
    for (let i = 0; i <= 4; i++) {
        const v = lo + (range * i) / 4;
        const y = yOf(v);
        ctx.strokeStyle = 'rgba(148, 163, 184, 0.11)';
        ctx.lineWidth = 1;
        ctx.beginPath();
        ctx.moveTo(padL, y);
        ctx.lineTo(w - 8, y);
        ctx.stroke();
        ctx.fillStyle = '#94A3B8';
        ctx.fillText(opts.logit ? v.toFixed(1) : Math.round(v * 100) + '%', padL - 7, y);
    }

    const xSteps = span <= 10 ? 5 : 6;
    ctx.textAlign = 'center';
    ctx.textBaseline = 'top';
    for (let i = 0; i <= xSteps; i++) {
        const t = start + (span * i) / xSteps;
        const x = xOf(t);
        ctx.strokeStyle = 'rgba(148, 163, 184, 0.08)';
        ctx.beginPath();
        ctx.moveTo(x, padT);
        ctx.lineTo(x, padT + plotH);
        ctx.stroke();
        ctx.fillStyle = '#94A3B8';
        ctx.fillText(clock(t), x, padT + plotH + 6);
    }

    ctx.save();
    ctx.strokeStyle = 'rgba(245, 158, 11, 0.85)';
    ctx.lineWidth = 1.3;
    ctx.setLineDash([6, 5]);
    ctx.beginPath();
    ctx.moveTo(padL, yTau);
    ctx.lineTo(w - 8, yTau);
    ctx.stroke();
    ctx.restore();

    const tauLbl = ui('Ngưỡng ', 'Threshold ') + (opts.logit ? opts.tau.toFixed(2) : Math.round(opts.tau * 100) + '%');
    ctx.font = '600 9.5px "JetBrains Mono", Consolas, monospace';
    const tw = ctx.measureText(tauLbl).width + 10;
    ctx.fillStyle = 'rgba(7, 17, 28, 0.86)';
    ctx.fillRect(padL + 6, yTau - 14, tw, 12);
    ctx.fillStyle = '#FCD34D';
    ctx.textAlign = 'left';
    ctx.textBaseline = 'middle';
    ctx.fillText(tauLbl, padL + 11, yTau - 8);

    ctx.save();
    ctx.beginPath();
    ctx.rect(padL, padT - 4, plotW + padR - 8, plotH + 8);
    ctx.clip();

    const endT = start + span;
    const ordered = [...list];
    if (opts.overlay) {
        ordered.sort((a, b) => {
            const sa = (a.mac === hoveredMac ? 100 : 0) + (opts.isAlarm(a) ? 50 : 0);
            const sb = (b.mac === hoveredMac ? 100 : 0) + (opts.isAlarm(b) ? 50 : 0);
            return sa - sb;
        });
    }

    const tips = [];
    let anyPoints = false;
    for (const tx of ordered) {
        if (!tx.pred.length) continue;
        const sliced = sliceWithAnchors(tx.pred, start, endT, r => r[2]);
        if (!sliced.length) continue;
        const isHi = !opts.overlay || opts.isAlarm(tx) || tx.mac === hoveredMac || ordered.length <= 2;
        const pts = [];
        for (const row of sliced) {
            const [t, , s, flags] = row;
            if ((flags & 4) && t >= start && t <= endT) {
                ctx.fillStyle = '#EF4444';
                ctx.font = '700 11px "Segoe UI", sans-serif';
                ctx.textAlign = 'center';
                ctx.fillText('▲', xOf(t), padT + 8);
            }
            if (!Number.isFinite(s)) continue;
            pts.push({ t, v: s, x: xOf(t), y: yOf(s), isAlarm: Boolean(flags & 4) });
        }
        if (!pts.length) continue;
        anyPoints = true;

        const stopR = clamp((yTau - padT) / plotH, 0.02, 0.98);
        const lGrad = ctx.createLinearGradient(0, padT, 0, padT + plotH);
        lGrad.addColorStop(0, '#EF4444');
        lGrad.addColorStop(Math.max(0, stopR - 0.015), '#EF4444');
        lGrad.addColorStop(Math.min(1, stopR + 0.015), tx.color);
        lGrad.addColorStop(1, tx.color);

        if (pts.length >= 2 && (!opts.overlay || isHi)) {
            const aGrad = ctx.createLinearGradient(0, padT, 0, padT + plotH);
            aGrad.addColorStop(0, 'rgba(239, 68, 68, 0.22)');
            aGrad.addColorStop(stopR, 'rgba(239, 68, 68, 0.07)');
            aGrad.addColorStop(Math.min(1, stopR + 0.02), hexAlpha(tx.color, opts.overlay ? 0.10 : 0.16));
            aGrad.addColorStop(1, hexAlpha(tx.color, 0.0));
            ctx.beginPath();
            ctx.moveTo(pts[0].x, pts[0].y);
            for (let i = 1; i < pts.length; i++) ctx.lineTo(pts[i].x, pts[i].y);
            ctx.lineTo(pts[pts.length - 1].x, padT + plotH);
            ctx.lineTo(pts[0].x, padT + plotH);
            ctx.closePath();
            ctx.fillStyle = aGrad;
            ctx.fill();
        }

        ctx.save();
        if (pts.length >= 2) {
            ctx.beginPath();
            ctx.moveTo(pts[0].x, pts[0].y);
            for (let i = 1; i < pts.length; i++) ctx.lineTo(pts[i].x, pts[i].y);
            ctx.strokeStyle = lGrad;
            ctx.lineWidth = isHi ? 2.2 : 1.35;
            ctx.globalAlpha = isHi ? 1 : 0.45;
            ctx.lineJoin = 'round';
            ctx.lineCap = 'round';
            ctx.stroke();

            // Subtle dashed hold extension to live right edge when Fall 1.3 awaits next peak
            const lastPt = pts[pts.length - 1];
            const txLiveEnd = Math.min(endT, Number.isFinite(tx.snap?.t) ? tx.snap.t : endT);
            if (opts.logit && lastPt.t < txLiveEnd - 0.3 && txLiveEnd > start) {
                ctx.setLineDash([4, 4]);
                ctx.strokeStyle = hexAlpha(lastPt.isAlarm ? '#EF4444' : tx.color, isHi ? 0.55 : 0.25);
                ctx.lineWidth = 1.4;
                ctx.beginPath();
                ctx.moveTo(lastPt.x, lastPt.y);
                ctx.lineTo(xOf(txLiveEnd), lastPt.y);
                ctx.stroke();
                ctx.setLineDash([]);
            }
        }

        // Markers at actual model evaluation timestamps (keeps sparse Fall 1.3 points unmistakable)
        if (!opts.overlay || isHi) {
            const dotR = opts.logit ? 3.2 : 2.1;
            for (let i = 0; i < pts.length; i++) {
                const pt = pts[i];
                if (pt.x < padL - 2 || pt.x > w - 10) continue;
                ctx.beginPath();
                ctx.arc(pt.x, pt.y, dotR, 0, Math.PI * 2);
                ctx.fillStyle = pt.isAlarm ? '#EF4444' : tx.color;
                ctx.fill();
            }
        }
        ctx.restore();

        for (let i = 1; i < pts.length - 1; i++) {
            if (pts[i].isAlarm && pts[i].v >= pts[i - 1].v && pts[i].v > pts[i + 1].v) {
                const ty = Math.max(padT + 10, pts[i].y - 11);
                ctx.fillStyle = '#EF4444';
                ctx.beginPath();
                ctx.moveTo(pts[i].x, ty - 4);
                ctx.lineTo(pts[i].x - 4.5, ty + 3.5);
                ctx.lineTo(pts[i].x + 4.5, ty + 3.5);
                ctx.closePath();
                ctx.fill();
                if (!opts.overlay && !opts.compare) {
                    ctx.font = '700 10px "JetBrains Mono", Consolas, monospace';
                    ctx.textAlign = 'left';
                    ctx.textBaseline = 'middle';
                    ctx.fillStyle = '#FCA5A5';
                    ctx.fillText(fmtScore(pts[i].v, opts.logit), pts[i].x + 6, ty);
                }
            }
        }

        const lastPt = pts[pts.length - 1];
        const tipX = opts.logit ? clamp(lastPt.x, padL + 4, w - 10) : lastPt.x;
        if (tipX >= padL && tipX <= w - 10) {
            tips.push({ tx, pt: { x: tipX, y: lastPt.y, v: lastPt.v }, isOver: lastPt.v >= opts.tau, isHi });
        }
    }

    if (!anyPoints) {
        ctx.fillStyle = '#64748B';
        ctx.font = '11px "Segoe UI", sans-serif';
        ctx.textAlign = 'center';
        ctx.textBaseline = 'middle';
        ctx.fillText(opts.logit ? ui('Đang chờ đỉnh SNR ≥ 3.0 để model Fall 1.3 đánh giá…', 'Waiting for a peak with SNR ≥ 3.0 for Fall 1.3 to assess…') : ui('Đang chờ đủ cửa sổ dữ liệu…', 'Waiting for a full data window…'), padL + plotW / 2, padT + plotH / 2);
    }

    tips.sort((a, b) => a.pt.y - b.pt.y);
    let lastPillY = -999;
    for (const item of tips) {
        const { tx, pt, isOver, isHi } = item;
        const c = isOver ? '#EF4444' : tx.color;
        ctx.beginPath();
        ctx.arc(pt.x, pt.y, isHi ? 4.4 : 3.2, 0, Math.PI * 2);
        ctx.fillStyle = '#F8FAFC';
        ctx.fill();
        ctx.lineWidth = 2.2;
        ctx.strokeStyle = c;
        ctx.stroke();

        if (!opts.overlay || isHi || tips.length <= 4) {
            const lbl = opts.overlay ? `TX ${tx.seq + 1} · ${fmtScore(pt.v, opts.logit)}` : fmtScore(pt.v, opts.logit);
            ctx.font = '700 10px "JetBrains Mono", Consolas, monospace';
            const bw = ctx.measureText(lbl).width + 12;
            const bh = 18;
            let bx = pt.x + 10;
            if (bx + bw > w - 10) bx = pt.x - bw - 10;
            let by = clamp(pt.y - bh / 2, padT + 2, padT + plotH - bh - 2);
            if (by < lastPillY + bh + 3) by = Math.min(padT + plotH - bh - 2, lastPillY + bh + 3);
            lastPillY = by;

            roundRectPath(ctx, bx, by, bw, bh, 5);
            ctx.fillStyle = isOver ? 'rgba(127, 29, 29, 0.92)' : 'rgba(12, 24, 37, 0.94)';
            ctx.fill();
            ctx.strokeStyle = c;
            ctx.lineWidth = 1;
            ctx.stroke();

            ctx.fillStyle = isOver ? '#FECACA' : '#F1F5F9';
            ctx.textAlign = 'center';
            ctx.textBaseline = 'middle';
            ctx.fillText(lbl, bx + bw / 2, by + bh / 2 + 0.5);
        }
    }

    if (cursor != null) {
        const cx = xOf(cursor);
        if (cx >= padL && cx <= w - 8) {
            ctx.strokeStyle = 'rgba(241, 245, 249, 0.9)';
            ctx.lineWidth = 1.4;
            ctx.beginPath();
            ctx.moveTo(cx, padT);
            ctx.lineTo(cx, padT + plotH);
            ctx.stroke();

            const tag = clock(cursor);
            ctx.font = '700 10px "JetBrains Mono", Consolas, monospace';
            const tw2 = ctx.measureText(tag).width + 10;
            const tx2 = clamp(cx - tw2 / 2, padL, w - tw2 - 8);
            roundRectPath(ctx, tx2, padT - 2, tw2, 16, 4);
            ctx.fillStyle = '#F1F5F9';
            ctx.fill();
            ctx.fillStyle = '#07111C';
            ctx.textAlign = 'center';
            ctx.textBaseline = 'middle';
            ctx.fillText(tag, tx2 + tw2 / 2, padT + 6.5);
        }
    }

    ctx.restore();
    ctx.strokeStyle = 'rgba(41, 64, 82, 0.65)';
    ctx.lineWidth = 1;
    ctx.strokeRect(padL, padT, plotW + padR - 8, plotH);
    ctx.restore();
}

function buildStageDom() {
    stage.replaceChildren();
    dom = null;
    if (!tracks.length) {
        stage.innerHTML = ui('<div class="fm-empty-state">Chọn TX và bắt đầu thu CSI ở tab Wi-Fi Sensing.</div>', '<div class="fm-empty-state">Select a TX and start CSI capture in Wi-Fi Sensing.</div>');
        return;
    }

    if (viewMode === 'single') {
        const wrap = document.createElement('div');
        wrap.className = 'fm-split';
        wrap.innerHTML = `
            <article class="fm-chart-card">
                <div class="fm-card-head">
                    <div class="fm-card-title-wrap">
                        <span class="fm-tx-tag" data-tag>TX</span>
                        <h2 class="fm-card-title" data-title></h2>
                        <span class="fm-card-sub" data-sub></span>
                    </div>
                    <div style="display:inline-flex;align-items:center;gap:6px">
                        <span class="fm-chip-note" data-lag hidden></span>
                        <span class="fm-state-badge" data-badge>${ui('An toàn', 'Safe')}</span>
                    </div>
                </div>
                <div class="fm-subchart-head">
                    <strong>${ui('Biên độ CSI đã lọc (50 Hz · liên tục)', 'Filtered CSI amplitude (continuous, 50 Hz)')}</strong>
                    <span class="mono" data-rms-val>—</span>
                </div>
                <div class="fm-rms-wrap"><canvas class="fm-rms-canvas"></canvas></div>
                <div class="fm-subchart-head">
                    <strong>${ui('Điểm ngã (theo sự kiện suy luận)', 'Fall score by inference event')}</strong>
                    <span class="mono" data-cur></span>
                </div>
                <div class="fm-canvas-wrap"><canvas class="fm-score-canvas"></canvas></div>
                <div class="fm-card-foot">
                    <span>${ui('Đường nét đứt nối từ lần đánh giá gần nhất tới hiện tại · Nhấp hoặc kéo để soi từng giây', 'The dashed line extends the latest score to the present. Click or drag to inspect a time.')}</span>
                </div>
            </article>
            <aside class="fm-inspector">
                <div class="fm-hero-card" data-hero>
                    <div class="fm-card-head">
                        <span class="fm-state-badge" data-hbadge>${ui('An toàn', 'Safe')}</span>
                        <span class="fm-card-sub">${ui('Điểm ngã', 'Fall score')}</span>
                    </div>
                    <div class="fm-hero-score" data-hscore>—</div>
                    <div class="fm-hero-meta" data-hmeta></div>
                </div>
                <div class="fm-kpi-trio">
                    <div class="fm-kpi-tile"><span>${ui('Cửa sổ hợp lệ', 'Valid windows')}</span><strong data-kw>0</strong></div>
                    <div class="fm-kpi-tile"><span>${ui('Suy luận', 'Inferences')}</span><strong data-ki>0</strong></div>
                    <div class="fm-kpi-tile danger"><span>${ui('Cảnh báo', 'Alerts')}</span><strong data-ka>0</strong></div>
                </div>
                <div class="fm-list-card">
                    <div class="fm-list-head"><span>${ui('Lịch sử cảnh báo', 'Alert history')}</span><small>${ui('Nhấp để tua tới', 'Click to seek')}</small></div>
                    <div class="fm-event-list" data-ev></div>
                </div>
            </aside>
        `;
        stage.append(wrap);
        const rmsCanvas = wrap.querySelector('.fm-rms-canvas');
        const canvas = wrap.querySelector('.fm-score-canvas');
        bindCanvasScrub(rmsCanvas);
        bindCanvasScrub(canvas);
        dom = {
            type: 'single',
            card: wrap.querySelector('.fm-chart-card'),
            rmsCanvas,
            rmsVal: wrap.querySelector('[data-rms-val]'),
            lagChip: wrap.querySelector('[data-lag]'),
            canvas,
            tag: wrap.querySelector('[data-tag]'),
            title: wrap.querySelector('[data-title]'),
            sub: wrap.querySelector('[data-sub]'),
            badge: wrap.querySelector('[data-badge]'),
            cursorRead: wrap.querySelector('[data-cur]'),
            hero: wrap.querySelector('[data-hero]'),
            heroBadge: wrap.querySelector('[data-hbadge]'),
            heroScore: wrap.querySelector('[data-hscore]'),
            heroMeta: wrap.querySelector('[data-hmeta]'),
            kWin: wrap.querySelector('[data-kw]'),
            kInf: wrap.querySelector('[data-ki]'),
            kAlm: wrap.querySelector('[data-ka]'),
            events: wrap.querySelector('[data-ev]'),
            lastSig: ''
        };
        return;
    }

    if (viewMode === 'compare') {
        const grid = document.createElement('div');
        grid.className = 'fm-compare-grid';
        const cards = tracks.map(tx => {
            const card = document.createElement('article');
            card.className = 'fm-chart-card';
            card.style.setProperty('--tx', tx.color);
            card.innerHTML = `
                <div class="fm-card-head">
                    <div class="fm-card-title-wrap" style="cursor:pointer" title="${ui('Bấm để soi riêng TX này', 'Inspect this transmitter')}">
                        <span class="fm-tx-tag">TX ${tx.seq + 1}</span>
                        <h2 class="fm-card-title" data-title></h2>
                        <span class="fm-card-sub">${tx.mac.toUpperCase()}</span>
                    </div>
                    <div style="display:inline-flex;align-items:center;gap:5px">
                        <span class="fm-chip-note" data-lag hidden></span>
                        <span class="fm-state-badge" data-badge>${ui('An toàn', 'Safe')}</span>
                    </div>
                </div>
                <div class="fm-subchart-head">
                    <strong>${ui('CSI đã lọc (50 Hz)', 'Filtered CSI (50 Hz)')}</strong>
                    <span class="mono" data-rms-val>—</span>
                </div>
                <div class="fm-rms-wrap"><canvas class="fm-rms-canvas"></canvas></div>
                <div class="fm-canvas-wrap"><canvas class="fm-score-canvas"></canvas></div>
                <div class="fm-card-foot">
                    <span class="mono" data-stats></span>
                    <div class="fm-alarm-chips" data-chips></div>
                </div>
            `;
            card.querySelector('.fm-card-title-wrap').onclick = () => {
                focusMac = tx.mac;
                viewMode = 'single';
                userPickedMode = true;
                structureKey = '';
                sparkDirty = true;
                updateUiAndCharts();
            };
            const rmsCanvas = card.querySelector('.fm-rms-canvas');
            const canvas = card.querySelector('.fm-score-canvas');
            bindCanvasScrub(rmsCanvas);
            bindCanvasScrub(canvas);
            grid.append(card);
            return {
                mac: tx.mac,
                card,
                rmsCanvas,
                rmsVal: card.querySelector('[data-rms-val]'),
                lagChip: card.querySelector('[data-lag]'),
                canvas,
                title: card.querySelector('[data-title]'),
                badge: card.querySelector('[data-badge]'),
                stats: card.querySelector('[data-stats]'),
                chips: card.querySelector('[data-chips]'),
                lastSig: ''
            };
        });
        stage.append(grid);
        dom = { type: 'compare', cards };
        return;
    }

    const wrap = document.createElement('div');
    wrap.className = 'fm-split';
    wrap.innerHTML = `
        <article class="fm-chart-card">
            <div class="fm-card-head">
                <div class="fm-card-title-wrap">
                    <span class="fm-tx-tag">${tracks.length} TX</span>
                    <h2 class="fm-card-title">${ui('Điểm ngã tổng hợp đa thiết bị', 'Fall scores across devices')}</h2>
                </div>
                <span class="fm-state-badge" data-badge>${ui('AN TOÀN', 'SAFE')}</span>
            </div>
            <div class="fm-canvas-wrap"><canvas class="fm-score-canvas"></canvas></div>
            <div class="fm-card-foot">
                <span>${ui('Đường vượt ngưỡng tự sáng đỏ nổi lên trên · Di chuột hoặc bấm TX bên phải để soi cả sóng CSI 50 Hz', 'Scores above the threshold appear in red. Hover over or select a TX to inspect its 50 Hz CSI signal.')}</span>
                <span class="mono" data-cur></span>
            </div>
        </article>
        <aside class="fm-inspector">
            <div class="fm-hero-card" data-hero>
                <div class="fm-card-head">
                    <span class="fm-state-badge" data-hbadge>${ui('AN TOÀN', 'SAFE')}</span>
                    <span class="fm-card-sub" data-hcnt></span>
                </div>
                <div class="fm-hero-score" data-hscore>—</div>
                <div class="fm-hero-meta" data-hmeta></div>
            </div>
            <div class="fm-list-card" style="flex:1.15">
                <div class="fm-list-head"><span>${ui('Điểm ngã từng TX', 'Fall score by TX')}</span><small>${ui('Bấm để soi 1 TX', 'Select a TX')}</small></div>
                <div class="fm-event-list" data-rank></div>
            </div>
            <div class="fm-list-card" style="flex:0.85">
                <div class="fm-list-head"><span>${ui('Cảnh báo gần đây', 'Recent alerts')}</span><small>${ui('Nhấp để tua tới', 'Click to seek')}</small></div>
                <div class="fm-event-list" data-ev></div>
            </div>
        </aside>
    `;
    stage.append(wrap);
    const canvas = wrap.querySelector('.fm-score-canvas');
    bindCanvasScrub(canvas);
    dom = {
        type: 'overlay',
        card: wrap.querySelector('.fm-chart-card'),
        canvas,
        badge: wrap.querySelector('[data-badge]'),
        cursorRead: wrap.querySelector('[data-cur]'),
        hero: wrap.querySelector('[data-hero]'),
        heroBadge: wrap.querySelector('[data-hbadge]'),
        heroCount: wrap.querySelector('[data-hcnt]'),
        heroScore: wrap.querySelector('[data-hscore]'),
        heroMeta: wrap.querySelector('[data-hmeta]'),
        rank: wrap.querySelector('[data-rank]'),
        rankSig: '',
        events: wrap.querySelector('[data-ev]'),
        lastSig: ''
    };
}

function getIsAlarmAt(mark) {
    return tx => {
        const alarms = tx.snap.alarms || [];
        if (!alarms.length || offline) return false;
        if (!frozen) return running && (Date.now() - tx.updated <= 3000) && ((tx.snap.t - alarms.at(-1).t) < 4.0);
        return alarms.some(al => Math.abs(al.t - mark) <= 1.5);
    };
}

function getWindowState() {
    const t = displayEndNow();
    const span = spanSec;
    const mark = cursor ?? t;
    const start = Math.max(origin, Math.min(t - span, mark - span / 2));
    return { t, span, mark, start };
}

function renderChartsOnly() {
    if (!dom || !tracks.length || hiddenTab || document.hidden) return;
    const { t, span, mark, start } = getWindowState();
    const endT = start + span;
    const refSnap = tracks[0]?.snap;
    const logit = isLogitModel(refSnap);
    const tau = typeof refSnap?.tau === 'number' ? refSnap.tau : (logit ? fallbackTau() : 0.4);
    const isAlarmAt = getIsAlarmAt(mark);

    $('right').textContent = clock(t);
    $('tl-hint').textContent = frozen
        ? `⏸ ${ui('Đang xem tại', 'Replay at')} ${clock(mark)} (${ui('cửa sổ', 'window')} ${span}s)`
        : `● ${ui('Trực tiếp', 'Live')} · ${clock(t)}`;

    if (sparkDirty) {
        sparkDirty = false;
        drawSparkline(start, span, mark, rawEnd(), tau, logit);
    }

    if (dom.type === 'single') {
        const tx = tracks.find(x => x.mac === focusMac) || tracks[0];
        if (dom.rmsCanvas) drawRmsCanvas(dom.rmsCanvas, tx, start, span);
        const yBounds = getDampedScoreBounds('single:' + tx.mac, [tx], start, endT, logit, tau);
        drawScoreCanvas(dom.canvas, [tx], start, span, yBounds, { overlay: false, compare: false, tau, logit, isAlarm: isAlarmAt });
        return;
    }

    if (dom.type === 'compare') {
        for (const c of dom.cards) {
            const tx = tracks.find(x => x.mac === c.mac);
            if (!tx) continue;
            if (c.rmsCanvas) drawRmsCanvas(c.rmsCanvas, tx, start, span);
            const s = tx.snap;
            const txLogit = isLogitModel(s);
            const txTau = s.tau ?? tau;
            const yBounds = getDampedScoreBounds('cmp:' + tx.mac, [tx], start, endT, txLogit, txTau);
            drawScoreCanvas(c.canvas, [tx], start, span, yBounds, { overlay: false, compare: true, tau: txTau, logit: txLogit, isAlarm: isAlarmAt });
        }
        return;
    }

    const yBounds = getDampedScoreBounds('overlay', tracks, start, endT, logit, tau);
    drawScoreCanvas(dom.canvas, tracks, start, span, yBounds, { overlay: true, compare: false, tau, logit, isAlarm: isAlarmAt });
}

function updateUiAndCharts() {
    if (tracks.length <= 1) viewMode = 'single';
    else if (!userPickedMode) viewMode = tracks.length === 2 ? 'compare' : 'overlay';

    $('modeSwitch').querySelectorAll('button').forEach(btn => {
        const m = btn.dataset.mode;
        btn.disabled = tracks.length <= 1 && m !== 'single';
        btn.setAttribute('aria-selected', String(m === viewMode));
    });

    const tRaw = rawEnd();
    const { t, span, mark } = getWindowState();

    $('status').textContent = offline ? ui('Mất kết nối · dữ liệu cũ', 'Disconnected · last known data') : running ? (frozen ? ui('⏸ Xem lại · vẫn thu CSI', '⏸ Replay · CSI capture continues') : ui('● Đang thu', '● Capturing')) : ui('Đã dừng · phiên gần nhất', 'Stopped · last session');
    $('status').className = 'fm-status-pill ' + (running && !offline ? (frozen ? 'review' : 'live') : '');

    $('pause').hidden = !running;
    $('pause').textContent = frozen ? ui('Xem trực tiếp', 'Go live') : ui('Tạm dừng', 'Pause');
    $('pause').classList.toggle('paused', frozen);
    $('latest').disabled = !frozen;

    const minSeek = Math.max(0, tRaw - origin - 60);
    const maxSeek = Math.max(minSeek, tRaw - origin);
    $('seek').min = minSeek.toFixed(2);
    $('seek').max = maxSeek.toFixed(2);
    $('seek').value = clamp(mark - origin, minSeek, maxSeek).toFixed(2);
    $('left').textContent = clock(origin + minSeek);
    $('tl-hint').className = 'fm-tl-hint' + (frozen ? ' review' : '');
    $('step-back').disabled = (mark - origin) <= minSeek + 0.1;
    $('step-fwd').disabled = !frozen || mark >= tRaw - 0.1;

    const isAlarmAt = getIsAlarmAt(mark);
    const refSnap = tracks[0]?.snap;
    const logit = isLogitModel(refSnap);
    const tau = typeof refSnap?.tau === 'number' ? refSnap.tau : (logit ? fallbackTau() : 0.4);

    // TX Quick Strip
    const strip = $('tx-strip');
    if (strip.children.length !== tracks.length) {
        strip.replaceChildren();
        for (const tx of tracks) {
            const pill = document.createElement('button');
            pill.type = 'button';
            pill.className = 'fm-tx-pill';
            pill.innerHTML = '<i class="fm-tx-dot"></i><span class="fm-tx-lbl"></span><span class="fm-tx-score"></span>';
            pill.onclick = () => {
                focusMac = pill.dataset.mac;
                viewMode = 'single';
                userPickedMode = true;
                structureKey = '';
                sparkDirty = true;
                updateUiAndCharts();
            };
            pill.onmouseenter = () => { hoveredMac = pill.dataset.mac; };
            pill.onmouseleave = () => { hoveredMac = null; };
            strip.append(pill);
        }
    }
    [...strip.children].forEach((pill, i) => {
        const tx = tracks[i];
        const p = near(tx.pred, mark);
        const alm = isAlarmAt(tx);
        const label = names[tx.mac] || ('TX ' + (i + 1) + ' · ' + tx.mac.slice(-5).toUpperCase());
        pill.dataset.mac = tx.mac;
        pill.style.setProperty('--tx', tx.color);
        pill.classList.toggle('is-alarm', alm);
        pill.classList.toggle('active', viewMode === 'single' && focusMac === tx.mac);
        pill.querySelector('.fm-tx-lbl').textContent = label;
        pill.querySelector('.fm-tx-score').textContent = fmtScore(p ? p[2] : null, isLogitModel(tx.snap));
    });

    const sKey = `${viewMode}:${tracks.map(tx => tx.mac).join(',')}:${viewMode === 'single' ? focusMac : ''}`;
    if (sKey !== structureKey) {
        structureKey = sKey;
        buildStageDom();
    }
    if (!dom || !tracks.length) return;

    const scoreTextFor = (tx, s) => {
        if (running && !frozen && cursor == null && Number.isFinite(s.pending_score))
            return { text: fmtScore(s.pending_score, true), val: s.pending_score, hasScore: true };
        const p = near(tx.pred, mark);
        const txLogit = isLogitModel(s);
        const maxGap = txLogit ? 15.0 : 0.9;
        const hasScore = Boolean(p && Math.abs(p[0] - mark) < maxGap && Number.isFinite(p[2]));
        if (hasScore) return { text: fmtScore(p[2], txLogit), val: p[2], hasScore: true };
        if (p && Math.abs(p[0] - mark) < maxGap) {
            if (p[3] & 2) return { text: ui('Bỏ qua', 'Skipped'), val: null, hasScore: false };
            if (s.last?.reason === 'min_packets' && Math.abs(s.last.t_end - p[0]) < 0.01) return { text: ui('Thiếu gói', 'Too few packets'), val: null, hasScore: false };
            return { text: ui('Chưa đủ dữ liệu', 'Insufficient data'), val: null, hasScore: false };
        }
        return { text: txLogit ? ui('Chờ đỉnh', 'Waiting for peak') : '—', val: null, hasScore: false };
    };

    const setLagBadge = (el, tx) => {
        if (!el) return;
        const lagS = tRaw - (Number.isFinite(tx.snap?.t) ? tx.snap.t : 0);
        if (running && lagS > 2.5) {
            el.hidden = false;
            el.className = 'fm-chip-note warn';
            el.textContent = `${ui('Trễ', 'Lag')} ${lagS.toFixed(1)}s`;
        } else if (!tx.snap.pending && isLogitModel(tx.snap) && !tx.pred.length && tx.rms.length > 0) {
            el.hidden = false;
            el.className = 'fm-chip-note';
            el.textContent = ui('Chờ đỉnh SNR', 'Waiting for SNR peak');
        } else {
            el.hidden = true;
        }
    };

    if (dom.type === 'single') {
        const tx = tracks.find(x => x.mac === focusMac) || tracks[0];
        const s = tx.snap, st = s.stats || {}, alarms = s.alarms || [];
        const stale = running && Date.now() - tx.updated > 3000;
        const alm = isAlarmAt(tx);
        const sc = scoreTextFor(tx, s);
        const badgeText = offline ? ui('Mất kết nối', 'Disconnected') : alm ? ui('CẢNH BÁO NGÃ', 'FALL ALERT') : frozen ? ui('Đang xem lại', 'Replay') : stale ? ui('Chờ CSI', 'Waiting for CSI') : !running ? ui('Xem lại', 'Replay') : s.pending ? ui('Chờ xác nhận sau đỉnh (10 s)', 'Awaiting confirmation (10 s after peak)') : ui('Đang theo dõi', 'Monitoring');
        const badgeCls = offline ? '' : alm ? 'alarm' : frozen ? 'warn' : 'safe';

        dom.card.style.setProperty('--tx', tx.color);
        dom.card.classList.toggle('alarm', alm);
        dom.tag.textContent = 'TX ' + (tx.seq + 1);
        dom.title.textContent = names[tx.mac] || ('…' + tx.mac.slice(-8).toUpperCase());
        dom.sub.textContent = tx.mac.toUpperCase() + (s.rate_hz ? ` · ${s.rate_hz.toFixed(0)} Hz` : '');
        dom.badge.textContent = badgeText;
        dom.badge.className = 'fm-state-badge ' + badgeCls;
        dom.cursorRead.textContent = cursor != null ? `${ui('Tại', 'At')} ${clock(cursor)}: ${sc.text}` : '';
        const lastRms = near(tx.rms, mark);
        dom.rmsVal.textContent = lastRms && Number.isFinite(lastRms[1]) ? `${lastRms[1].toFixed(2)} dB` : '—';
        setLagBadge(dom.lagChip, tx);

        dom.hero.classList.toggle('alarm', alm);
        dom.heroBadge.textContent = badgeText;
        dom.heroBadge.className = 'fm-state-badge ' + badgeCls;
        dom.heroScore.textContent = sc.text;
        dom.heroMeta.textContent = `${ui('Ngưỡng', 'Threshold')}: ${logit ? tau.toFixed(2) : Math.round(tau * 100) + '%'} · ${tx.mac.toUpperCase()}`;
        dom.kWin.textContent = String(st.valid_windows ?? 0);
        dom.kInf.textContent = String(st.inferences ?? 0);
        dom.kAlm.textContent = String(st.alarms ?? alarms.length);

        const revAlarms = alarms.slice().reverse();
        const esig = revAlarms.map(a => a.t.toFixed(2)).join('|') + '@' + (cursor != null ? cursor.toFixed(1) : '');
        if (esig !== dom.lastSig) {
            dom.lastSig = esig;
            dom.events.replaceChildren();
            if (!revAlarms.length) {
                dom.events.innerHTML = ui('<div style="color:#64748B;font-size:11.5px;text-align:center;padding:10px">Chưa ghi nhận cảnh báo ngã</div>', '<div style="color:#64748B;font-size:11.5px;text-align:center;padding:10px">No fall alerts recorded</div>');
            } else {
                for (const al of revAlarms) {
                    const row = document.createElement('button');
                    row.type = 'button';
                    row.className = 'fm-event-row' + (cursor != null && Math.abs(cursor - al.t) <= 1.2 ? ' active-event' : '');
                    row.innerHTML = `<span class="fm-ev-left"><i class="fm-ev-dot"></i>${clock(al.t)} · ${ui('Điểm', 'Score')} <b>${fmtScore(al.score, logit)}</b></span><span class="mono" style="color:#94A3B8">↗</span>`;
                    row.onclick = () => inspect(al.t);
                    dom.events.append(row);
                }
            }
        }
        renderChartsOnly();
        return;
    }

    if (dom.type === 'compare') {
        for (const c of dom.cards) {
            const tx = tracks.find(x => x.mac === c.mac);
            if (!tx) continue;
            const s = tx.snap, st = s.stats || {}, alarms = s.alarms || [];
            const alm = isAlarmAt(tx);
            const sc = scoreTextFor(tx, s);
            c.card.classList.toggle('alarm', alm);
            c.card.style.order = alm ? '-1' : String(tx.seq);
            c.title.textContent = names[tx.mac] || ('…' + tx.mac.slice(-8).toUpperCase());
            c.badge.textContent = `${alm ? ui('CẢNH BÁO NGÃ', 'FALL ALERT') : offline ? ui('Mất kết nối', 'Disconnected') : !running ? ui('Xem lại', 'Replay') : s.pending ? ui('Chờ xác nhận (10 s)', 'Awaiting confirmation (10 s)') : ui('Đang theo dõi', 'Monitoring')} · ${sc.text}`;
            c.badge.className = 'fm-state-badge ' + (alm ? 'alarm' : offline ? '' : 'safe');
            c.stats.innerHTML = `${ui('Hợp lệ', 'Valid')} <b>${st.valid_windows ?? 0}</b> · ${ui('Suy luận', 'Inferences')} <b>${st.inferences ?? 0}</b> · ${ui('Cảnh báo', 'Alerts')} <b>${st.alarms ?? alarms.length}</b>`;
            const lastRms = near(tx.rms, mark);
            c.rmsVal.textContent = lastRms && Number.isFinite(lastRms[1]) ? `${lastRms[1].toFixed(2)} dB` : '—';
            setLagBadge(c.lagChip, tx);

            const alms = alarms.slice(-3).reverse();
            const csig = alms.map(a => a.t.toFixed(2)).join('|');
            if (csig !== c.lastSig) {
                c.lastSig = csig;
                c.chips.replaceChildren();
                if (!alms.length) {
                    c.chips.innerHTML = ui('<span style="color:#64748B;font-size:10.5px">Chưa có cảnh báo</span>', '<span style="color:#64748B;font-size:10.5px">No alerts yet</span>');
                } else {
                    for (const al of alms) {
                        const chip = document.createElement('button');
                        chip.type = 'button';
                        chip.className = 'fm-alarm-chip';
                        chip.textContent = `${clock(al.t)} · ${fmtScore(al.score, isLogitModel(s))}`;
                        chip.onclick = () => inspect(al.t);
                        c.chips.append(chip);
                    }
                }
            }
        }
        renderChartsOnly();
        return;
    }

    // Overlay mode
    const alarmingList = tracks.filter(isAlarmAt);
    const anyAlarm = alarmingList.length > 0;
    let maxVal = null, maxTx = null;
    for (const tx of tracks) {
        const sc = scoreTextFor(tx, tx.snap);
        if (sc.hasScore && (maxVal == null || sc.val > maxVal)) {
            maxVal = sc.val;
            maxTx = tx;
        }
    }
    dom.card.classList.toggle('alarm', anyAlarm);
    const pending = running && tracks.some(tx => tx.snap.pending);
    dom.badge.textContent = anyAlarm ? `${ui('CẢNH BÁO NGÃ', 'FALL ALERT')} · ${alarmingList.map(x => names[x.mac] || ('TX ' + (x.seq + 1))).join(', ')}` : (frozen ? ui('ĐANG XEM LẠI', 'REPLAY') : pending ? ui('CHỜ XÁC NHẬN', 'AWAITING CONFIRMATION') : ui('ĐANG THEO DÕI', 'MONITORING'));
    dom.badge.className = 'fm-state-badge ' + (anyAlarm ? 'alarm' : frozen ? 'warn' : 'safe');
    dom.cursorRead.textContent = cursor != null ? `${ui('Tại', 'At')} ${clock(cursor)} · Max ${fmtScore(maxVal, logit)}` : '';

    dom.hero.classList.toggle('alarm', anyAlarm);
    dom.heroBadge.textContent = anyAlarm ? ui('CẢNH BÁO NGÃ', 'FALL ALERT') : pending ? ui('CHỜ XÁC NHẬN (10 s)', 'AWAITING CONFIRMATION (10 s)') : ui('ĐANG THEO DÕI', 'MONITORING');
    dom.heroBadge.className = 'fm-state-badge ' + (anyAlarm ? 'alarm' : 'safe');
    dom.heroCount.textContent = `${tracks.length} TX`;
    dom.heroScore.textContent = fmtScore(maxVal, logit);
    const totalAlarms = tracks.reduce((sum, x) => sum + (x.snap.alarms?.length || 0), 0);
    dom.heroMeta.textContent = maxTx ? `${ui('Cao nhất', 'Highest')}: ${names[maxTx.mac] || ('TX ' + (maxTx.seq + 1))} · ${totalAlarms} ${ui('cảnh báo', 'alerts')}` : ui('Đang chờ đỉnh SNR…', 'Waiting for SNR peak…');

    const ranked = tracks.map(tx => {
        const sc = scoreTextFor(tx, tx.snap);
        return { tx, val: sc.hasScore ? sc.val : -999, text: sc.text, alm: isAlarmAt(tx) };
    }).sort((a, b) => Number(b.alm) - Number(a.alm) || b.val - a.val);

    const rSig = ranked.map(r => `${r.tx.mac}:${r.alm ? 1 : 0}:${r.text}`).join('|');
    if (rSig !== dom.rankSig) {
        dom.rankSig = rSig;
        dom.rank.replaceChildren();
        for (const { tx, text, alm } of ranked) {
            const row = document.createElement('button');
            row.type = 'button';
            row.className = 'fm-event-row rank-row' + (alm ? ' is-alarm' : '');
            row.style.setProperty('--tx', tx.color);
            const label = names[tx.mac] || ('TX ' + (tx.seq + 1));
            row.innerHTML = `<span class="fm-ev-left"><i class="fm-ev-dot"></i><b>${label}</b></span><span class="mono" style="font-weight:700;color:${alm ? '#FCA5A5' : '#F1F5F9'}">${text}</span>`;
            row.onclick = () => {
                focusMac = tx.mac;
                viewMode = 'single';
                userPickedMode = true;
                structureKey = '';
                sparkDirty = true;
                updateUiAndCharts();
            };
            row.onmouseenter = () => { hoveredMac = tx.mac; };
            row.onmouseleave = () => { hoveredMac = null; };
            dom.rank.append(row);
        }
    }

    const allAlarms = [];
    for (const tx of tracks) {
        for (const al of (tx.snap.alarms || [])) allAlarms.push({ ...al, tx });
    }
    allAlarms.sort((a, b) => b.t - a.t);
    const esig = allAlarms.slice(0, 10).map(a => `${a.tx.mac}:${a.t.toFixed(2)}`).join('|') + '@' + (cursor != null ? cursor.toFixed(1) : '');
    if (esig !== dom.lastSig) {
        dom.lastSig = esig;
        dom.events.replaceChildren();
        if (!allAlarms.length) {
            dom.events.innerHTML = ui('<div style="color:#64748B;font-size:11.5px;text-align:center;padding:10px">Chưa có cảnh báo ngã</div>', '<div style="color:#64748B;font-size:11.5px;text-align:center;padding:10px">No fall alerts yet</div>');
        } else {
            for (const al of allAlarms.slice(0, 10)) {
                const row = document.createElement('button');
                row.type = 'button';
                row.className = 'fm-event-row' + (cursor != null && Math.abs(cursor - al.t) <= 1.2 ? ' active-event' : '');
                const label = names[al.tx.mac] || ('TX ' + (al.tx.seq + 1));
                row.innerHTML = `<span class="fm-ev-left"><i class="fm-ev-dot"></i>${clock(al.t)} · <b>${label}</b> · ${fmtScore(al.score, logit)}</span><span class="mono" style="color:#94A3B8">↗</span>`;
                row.onclick = () => inspect(al.t);
                dom.events.append(row);
            }
        }
    }

    renderChartsOnly();
}

function rafTick(now) {
    rafId = 0;
    if (hiddenTab || document.hidden || frozen || !running || offline || !tracks.length) return;
    const dt = lastFrameWallMs ? Math.min(0.1, (now - lastFrameWallMs) / 1000) : 0.016;
    lastFrameWallMs = now;

    // Advance smoothly at 60 FPS only when live data progressed recently
    const sinceProgress = (Date.now() - lastProgressWallMs) / 1000;
    const lead = sinceProgress < 2.5 ? clamp((now - lastPollWallMs) / 1000, 0, 0.75) : 0;
    const targetEnd = dataEnd + lead;
    if (targetEnd < smoothEnd - 1.5) {
        smoothEnd = targetEnd;
    } else if (targetEnd > smoothEnd) {
        const alpha = 1 - Math.exp(-dt * 12);
        smoothEnd += (targetEnd - smoothEnd) * alpha;
    }

    renderChartsOnly();
    rafId = requestAnimationFrame(rafTick);
}

function ensureRafLoop() {
    if (rafId || hiddenTab || document.hidden || frozen || !running || offline || !tracks.length) return;
    lastFrameWallMs = performance.now();
    rafId = requestAnimationFrame(rafTick);
}

function stopRafLoop() {
    if (rafId) { cancelAnimationFrame(rafId); rafId = 0; }
}

window.onmessage = e => {
    if (e.origin !== host.origin || e.source !== parent) return;
    if (e.data?.lang === 'en' || e.data?.lang === 'vi') {
        if (currentLang === e.data.lang) return;
        currentLang = e.data.lang;
        document.documentElement.lang = currentLang;
        translateLabels(document);
        structureKey = '';
        sparkDirty = true;
        $('session').textContent = ui('Phiên ', 'Session ') + (key || '—');
        updateUiAndCharts();
        syncGates();
        refreshBlynk();
        return;
    }
    if (e.data === 'fall-hide') { hiddenTab = true; stopRafLoop(); return; }
    if (e.data === 'fall-show') {
        hiddenTab = false;
        sparkDirty = true;
        updateUiAndCharts();
        ensureRafLoop();
        schedulePoll(0);
        return;
    }
    if (!running || frozen || e.data?.sid !== key) return;
    for (const a of tracks) {
        const m = e.data.dop?.devices?.[a.mac];
        if (!m?.ready || !m.freqs_hz?.length) continue;
        const base = a.base ??= (e.data.dop.origin_us / 1e6 || a.snap.t - m.end_t);
        a.heat = append(a.heat, m.doppler_t.map((t, i) => [base + t, m.doppler_db[i], m.freqs_hz]), a.snap.t);
    }
};

document.addEventListener('visibilitychange', () => {
    if (document.hidden) {
        stopRafLoop();
    } else if (!hiddenTab) {
        sparkDirty = true;
        updateUiAndCharts();
        ensureRafLoop();
        schedulePoll(0);
    }
});

let hiddenTab = false, gateRequest = 0, modelSwitching = false;
const switches = ['energy'];

function modelLabel(id, fallback) {
    if (id === 'v131t') return ui('Fall 1.3.1 (bản thử C1)', 'Fall 1.3.1 (C1 trial)');
    if (id === 'v13_10s') return ui('Fall 1.3 (giảm báo nhầm 10s)', 'Fall 1.3 (10 s false alarm filter)');
    return fallback || 'Fall 1.3.1';
}

function applyModelState(state) {
    if (!state) return;
    const mid = state.active_model || state.model_id || '';
    if (mid) activeModel = mid;
    const profile = state.available_models?.find(m => m.id === mid);
    const name = modelLabel(mid, profile?.label || state.model);

    $('modelTitle').textContent = name;
    document.title = ui('Phát hiện ngã · ', 'Fall detection · ') + name;
    const tau = state.tau ?? profile?.tau;
    if (Number.isFinite(tau) && $('threshKey')) {
        $('threshKey').textContent = ui('┄ Ngưỡng ', '┄ Threshold ') + (isLogitModel(state) ? tau.toFixed(6) : Math.round(tau * 100) + '%');
    }
    const sel = $('modelSelect');
    if (Array.isArray(state.available_models) && state.available_models.length) {
        sel.replaceChildren();
        for (const m of state.available_models) {
            const opt = document.createElement('option');
            opt.value = m.id;
            opt.textContent = modelLabel(m.id, m.label || m.name) + (m.ready ? '' : ui(' · không khả dụng', ' · unavailable'));
            opt.disabled = !m.ready;
            sel.append(opt);
        }
        sel.disabled = modelSwitching;
        if (mid) sel.value = mid;
    }
    $('footerNote').textContent = name + ui(' · CSI 100 Hz · Xét độ yên từ giây 2 đến giây 10 sau đỉnh', ' · 100 Hz CSI · Stillness assessed 2–10 seconds after the peak') +
        (mid === 'v131' || mid === 'v131t' ? ui(' · Burst 6 dB / 0,5 s', ' · Burst 6 dB / 0.5 s') : '');
}

async function switchModel(val) {
    modelSwitching = true;
    $('modelSelect').disabled = true;
    $('gateStatus').textContent = ui('Đang chuyển model…', 'Switching models…');
    try {
        const res = await fetchWithTimeout('/api/fall/model', {
            method: 'POST',
            headers: { 'X-Fall-Control': '1' },
            body: 'model=' + encodeURIComponent(val),
            cache: 'no-store'
        }, 4000);
        if (!res.ok) throw Error();
        const state = await res.json();
        key = '';
        tracks = [];
        applyModelState(state);
        await syncGates();
        schedulePoll(0);
    } catch {
        $('gateStatus').textContent = ui('Chưa chuyển được model. Đang thử lại…', 'Could not switch models. Retrying…');
    } finally {
        modelSwitching = false;
        $('modelSelect').disabled = false;
    }
}

$('modelSelect').onchange = e => switchModel(e.target.value);

async function syncGates(name) {
    const request = ++gateRequest;
    const controls = switches.map($);
    if (name) {
        controls.forEach(b => b.disabled = true);
        $('gateStatus').textContent = ui('Đang cập nhật…', 'Updating…');
    }
    try {
        const options = { cache: 'no-store' };
        if (name) Object.assign(options, {
            method: 'POST',
            headers: { 'X-Fall-Control': '1' },
            body: name + '=' + ($(name).getAttribute('aria-checked') === 'true' ? '0' : '1')
        });
        const res = await fetchWithTimeout('/api/fall/gates', options, 3000);
        if (!res.ok) throw Error();
        const state = await res.json();
        if (request !== gateRequest) return;
        applyModelState(state);
        for (const b of controls) {
            const enabled = state.energy_gate;
            const db = state.energy_threshold_db;
            b.setAttribute('aria-checked', String(enabled));
            b.querySelector('span').textContent = enabled ? ui('Bật · ', 'On · ') + db.toLocaleString(currentLang) + ' dB' : ui('Tắt', 'Off');
            b.disabled = false;
        }
        $('gateStatus').textContent = state.energy_gate
            ? ui('Tất cả TX · Cần ≥ 10 dB trong ±0,5 s quanh đỉnh của cùng TX. Thiếu năng lượng sẽ chặn cảnh báo.', 'All transmitters · Requires ≥ 10 dB within 0.5 s of the peak on the same TX. Missing energy data blocks alerts.')
            : ui('Energy Gate tắt · Năng lượng chỉ dùng để ghi log. Công tắc áp dụng khi ra quyết định và mặc định tắt khi khởi động lại.', 'Energy gate off · Energy is logged only. The setting applies at decision time and resets to off on restart.');
    } catch {
        if (request !== gateRequest) return;
        controls.forEach(b => b.disabled = true);
        $('gateStatus').textContent = ui('Chưa xác nhận được cấu hình. Đang thử lại…', 'Could not confirm settings. Retrying…');
    } finally {
        if (request === gateRequest) setTimeout(() => { if (request === gateRequest) syncGates(); }, 4000);
    }
}

for (const name of switches) $(name).onclick = () => syncGates(name);
syncGates();

// Test events never enter the detector or its alarm history.
const blynkMessages = {
    get missing() { return ui('Chưa có AuthToken trên router', 'No AuthToken on the router'); },
    get config() { return ui('Kiểm tra cấu hình Blynk trong .env', 'Check Blynk settings in .env'); },
    get transport() { return ui('Thiếu công cụ gửi HTTPS trên router', 'HTTPS client unavailable on the router'); },
    get network() { return ui('Không kết nối được Blynk qua HTTPS', 'Cannot connect to Blynk over HTTPS'); },
    get timeout() { return ui('Blynk phản hồi quá hạn', 'Blynk request timed out'); },
    get limited() { return ui('Blynk giới hạn lượt gửi', 'Blynk rate limit reached'); },
    get token() { return ui('AuthToken không hợp lệ', 'Invalid AuthToken'); },
    get event() { return ui('Không tìm thấy mã sự kiện trên Blynk', 'Event code not found in Blynk'); },
    get region() { return ui('Kiểm tra máy chủ Blynk của thiết bị', 'Check the Blynk server for this device'); },
    get rejected() { return ui('Blynk từ chối yêu cầu', 'Blynk rejected the request'); },
    get overflow() { return ui('Hàng đợi thông báo đầy', 'Notification queue full'); },
    get accepted() { return ui('Blynk đã tiếp nhận', 'Accepted by Blynk'); }
};
let blynkTimer, blynkVersion = 0;
async function refreshBlynk(action = 'status') {
    const revision = ++blynkVersion;
    clearTimeout(blynkTimer);
    const toggle = $('blynkSwitch'), test = $('blynkTest'), state = $('blynkState');
    let interval = 5000;
    try {
        const options = {cache: 'no-store'};
        if (action !== 'status') {
            test.disabled = toggle.disabled = true;
            state.textContent = action === 'test' ? ui('Đang gửi thử…', 'Sending test…') : ui('Đang cập nhật…', 'Updating…');
            options.method = 'POST';
            options.headers = {'X-Fall-Control': '1'};
            options.body = action === 'test'
                ? new URLSearchParams({mac: focusMac || '', lang: currentLang})
                : 'enabled=' + (toggle.getAttribute('aria-checked') === 'true' ? '0' : '1');
        }
        const res = await fetchWithTimeout('/api/blynk/' + action, options, 3500);
        if (!res.ok && res.status !== 409) throw Error();
        const data = await res.json();
        if (revision !== blynkVersion) return;
        toggle.setAttribute('aria-checked', String(data.enabled));
        toggle.querySelector('span').textContent = data.enabled ? ui('Bật', 'On') : ui('Tắt', 'Off');
        toggle.disabled = Boolean(data.error);
        test.disabled = Boolean(data.error || data.busy || data.wait_ms > 0);
        test.textContent = data.wait_ms > 0 ? ui('Gửi lại sau ', 'Retry in ') + Math.ceil(data.wait_ms / 1000) + ' s' : ui('Gửi thông báo thử', 'Send test notification');
        state.textContent = data.error ? blynkMessages[data.error] : data.busy ? ui('Đang gửi…', 'Sending…') :
            data.enabled ? ui('Đã cấu hình', 'Configured') : ui('Đã tắt gửi tự động', 'Automatic alerts off');
        const differentLanguage = data.language && data.language !== currentLang;
        if (differentLanguage && !data.error && !data.busy) {
            state.textContent += ui(' · Ngôn ngữ cảnh báo: ', ' · Alert language: ') + data.language.toUpperCase();
        }
        state.classList.toggle('warn', Boolean(data.error || differentLanguage));
        const last = $('blynkLast');
        last.textContent = data.last
            ? (data.kind === 'test' ? ui('Gửi thử', 'Test') : ui('Cảnh báo', 'Alert')) + ' · ' +
              new Date(data.last * 1000).toLocaleString(ui('vi-VN', 'en-GB')) + ' · ' + (blynkMessages[data.result] || ui('Lỗi gửi', 'Send failed'))
            : ui('Chưa gửi thông báo', 'No notifications sent yet');
        last.style.color = data.last && data.result !== 'accepted' ? 'var(--status-motion)' : '';
        if (data.wait_ms || data.busy) interval = 600;
    } catch {
        if (revision !== blynkVersion) return;
        test.disabled = toggle.disabled = true;
        state.classList.add('warn');
        state.textContent = ui('Không đọc được trạng thái Blynk từ router', 'Cannot read Blynk status from the router');
    } finally {
        if (revision === blynkVersion) blynkTimer = setTimeout(() => refreshBlynk(), interval);
    }
}
$('blynkSwitch').onclick = () => refreshBlynk('config');
$('blynkTest').onclick = () => refreshBlynk('test');
refreshBlynk();

function schedulePoll(delayMs) {
    if (pollTimer) { clearTimeout(pollTimer); pollTimer = 0; }
    pollTimer = setTimeout(poll, delayMs);
}

async function poll() {
    pollTimer = 0;
    if (pollInFlight) { schedulePoll(150); return; }
    try {
        if (document.hidden || hiddenTab) { schedulePoll(500); return; }
        pollInFlight = true;
        const res = await fetchWithTimeout('/api/fall/trace', { cache: 'no-store' }, 3000);
        if (!res.ok) throw Error();
        const d = await res.json();
        offline = false;
        running = Boolean(d.running);
        const modelChanged = Boolean(d.active_model && d.active_model !== activeModel);
        if (d.available_models || d.active_model) applyModelState(d);

        const incomingMacs = (d.links || []).map(l => l.mac.toLowerCase()).join();
        if (modelChanged || key !== d.session_id || tracks.map(a => a.mac).join() !== incomingMacs) {
            key = d.session_id;
            create(d.links || []);
            $('session').textContent = ui('Phiên ', 'Session ') + (key || '—');
            fetchWithTimeout('/api/prober', { cache: 'no-store' }, 2500).then(r => r.json()).then(pd => {
                names = Object.fromEntries((pd.clients || []).map(c => [c.mac.toLowerCase(), c.hostname || c.ip]));
                updateUiAndCharts();
            }).catch(() => {});
        }

        if (!frozen) {
            // Keep origin locked per session; include t0 === 0 and never jump forward when one TX reconnects
            const finiteT0 = (d.links || []).map(l => l.snapshot?.t0).filter(v => Number.isFinite(v) && v >= 0);
            if (finiteT0.length) {
                const minT0 = Math.min(...finiteT0);
                if (!originLocked || minT0 < origin) {
                    origin = minT0;
                    originLocked = true;
                }
            }

            const trackMap = new Map(tracks.map(a => [a.mac, a]));
            const globalT = Math.max(origin, ...(d.links || []).map(l => Number.isFinite(l.snapshot?.t) ? l.snapshot.t : origin));
            let anyAdvanced = false;
            for (const { mac, snapshot: s } of (d.links || [])) {
                const a = trackMap.get(mac.toLowerCase());
                if (!a) continue;
                const pkts = s.stats?.packets ?? 0;
                if (pkts && a.count !== pkts) { a.updated = Date.now(); anyAdvanced = true; }
                a.count = pkts;
                if (Number.isFinite(s.t) && s.t > a.lastT + 1e-4) { a.lastT = s.t; anyAdvanced = true; }
                a.snap = s;
                a.rms = append(a.rms, s.filtered, globalT);
                a.pred = append(a.pred, s.predictions, globalT);
            }

            const nowPerf = performance.now();
            if (globalT > dataEnd + 1e-4 || dataEnd === 0) {
                dataEnd = globalT;
                lastPollWallMs = nowPerf;
                if (anyAdvanced) lastProgressWallMs = Date.now();
                if (smoothEnd === 0 || Math.abs(globalT - smoothEnd) > 2.5) smoothEnd = globalT;
            }
            sparkDirty = true;
            if (running) send('fall-doppler');
        }
    } catch {
        offline = true;
        stopRafLoop();
    } finally {
        pollInFlight = false;
        if (!hiddenTab && !document.hidden) {
            updateUiAndCharts();
            ensureRafLoop();
        }
        schedulePoll(running ? 250 : 1500);
    }
}
poll();
