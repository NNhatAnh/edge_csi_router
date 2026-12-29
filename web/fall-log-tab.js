(() => {
    const nav = document.querySelector('nav.tabs');
    const main = document.querySelector('main.main-content');
    if (!nav || !main || document.getElementById('fall-log-panel')) return;

    const service = new URL('/', location.href);
    service.port = '5245';

    const LS_STATE_KEY = 'edge_csi_fall_eval_state_v2';
    const MAX_LOGS = 200;
    const TRIAL_WINDOW_MS = 8500;

    let state = loadState();
    const seenShadowEvents = new Set();
    let seededEvents = false;
    let lastTrace = null;
    let lastShadow = null;
    let lastPollError = false;
    let logVisible = false;
    let lastSampleSec = -1;
    let prevShadowPass = false;
    const motionByMac = new Map();
    let selectedLogMac = '';
    let forceBackfill = true;

    function loadState() {
        try {
            const raw = localStorage.getItem(LS_STATE_KEY);
            const p = raw ? JSON.parse(raw) : {};
            return {
                trials: Array.isArray(p.trials) ? p.trials : [],
                outside: p.outside && typeof p.outside === 'object'
                    ? { model: p.outside.model || 0, shadow: p.outside.shadow || 0, final: p.outside.final || 0 }
                    : { model: 0, shadow: 0, final: 0 },
                logs: Array.isArray(p.logs) ? p.logs : []
            };
        } catch {
            return { trials: [], outside: { model: 0, shadow: 0, final: 0 }, logs: [] };
        }
    }

    function saveState() {
        try {
            localStorage.setItem(LS_STATE_KEY, JSON.stringify({
                trials: state.trials.slice(-200),
                outside: state.outside,
                logs: state.logs.slice(0, MAX_LOGS)
            }));
        } catch {}
    }

    function activeTrial(nowMs = Date.now()) {
        const last = state.trials[state.trials.length - 1];
        if (!last) return null;
        return (nowMs - last.pressWallMs) <= TRIAL_WINDOW_MS ? last : null;
    }

    const ACTIONS = [
        { id: 'fall', label: 'Ngã', expectFall: true },
        { id: 'walk_fall', label: 'Đang đi rồi ngã', expectFall: true },
        { id: 'stand_up', label: 'Đứng lên', expectFall: false },
        { id: 'sit_down', label: 'Ngồi xuống', expectFall: false },
        { id: 'lie_down', label: 'Nằm xuống', expectFall: false },
        { id: 'walk', label: 'Đi lại', expectFall: false },
        { id: 'walk_stop', label: 'Đi rồi dừng', expectFall: false },
        { id: 'stay_still', label: 'Ở yên', expectFall: false }
    ];
    const ACTION_MAP = Object.fromEntries(ACTIONS.map(a => [a.id, a]));

    function gtLabel(type) {
        if (ACTION_MAP[type]) return ACTION_MAP[type].label;
        if (type === 'non_fall') return 'Không ngã';
        return '—';
    }

    function isFallAction(type) {
        return Boolean(ACTION_MAP[type]?.expectFall);
    }

    function fmtScore(score, logit) {
        if (typeof score !== 'number' || !Number.isFinite(score)) return '—';
        return logit ? score.toFixed(2) : (score * 100).toFixed(1) + '%';
    }

    function fmtTime(ms) {
        return new Date(ms || Date.now()).toLocaleTimeString('vi-VN', { hour12: false });
    }

    // ------------------------------------------------------------------------
    // 1. Styles
    // ------------------------------------------------------------------------
    const style = document.createElement('style');
    style.textContent = `
        #fall-log-panel {
            padding: 14px 16px;
            display: flex;
            flex-direction: column;
            gap: 12px;
            background: #07111C;
            border: 1px solid #294052;
            border-radius: 10px;
        }
        .fl-top-head {
            display: flex;
            align-items: baseline;
            justify-content: space-between;
            gap: 10px;
            flex-wrap: wrap;
        }
        .fl-top-title {
            display: flex;
            align-items: baseline;
            gap: 10px;
            flex-wrap: wrap;
        }
        .fl-top-title h2 { margin: 0; font-size: 16px; color: #F1F5F9; }
        .fl-status-txt { font-size: 12.5px; font-weight: 700; color: #64748B; }
        .fl-status-txt.live { color: #22C55E; }
        .fl-meta-txt { font-family: "JetBrains Mono", Consolas, monospace; font-size: 11px; color: #94A3B8; }
        .fl-toolbar { display: flex; gap: 7px; flex-wrap: wrap; }
        .fl-btn {
            height: 29px;
            padding: 0 11px;
            border-radius: 6px;
            border: 1px solid #294052;
            background: #101D2B;
            color: #CBD5E1;
            font-size: 11.5px;
            font-weight: 600;
            cursor: pointer;
        }
        .fl-btn:hover { border-color: rgba(34, 211, 238, 0.55); color: #F1F5F9; background: #142436; }

        .fl-hero-grid {
            display: grid;
            grid-template-columns: repeat(3, minmax(0, 1fr));
            gap: 10px;
        }
        .fl-hero-card {
            background: #0C1825;
            border: 1px solid rgba(41, 64, 82, 0.7);
            border-radius: 9px;
            padding: 12px 14px;
            display: flex;
            flex-direction: column;
            gap: 4px;
        }
        .fl-hero-card.is-fall {
            border-color: rgba(239, 68, 68, 0.8);
            background: linear-gradient(160deg, rgba(239, 68, 68, 0.16), #0C1825 70%);
        }
        .fl-hero-card.is-pass {
            border-color: rgba(34, 197, 94, 0.55);
            background: linear-gradient(160deg, rgba(34, 197, 94, 0.10), #0C1825 70%);
        }
        .fl-hero-lbl { font-size: 11.5px; font-weight: 700; color: #94A3B8; }
        .fl-hero-val { font-size: 23px; font-weight: 800; color: #F1F5F9; line-height: 1.2; }
        .fl-hero-card.is-fall .fl-hero-val { color: #FCA5A5; }
        .fl-hero-card.is-pass .fl-hero-val { color: #86EFAC; }
        .fl-hero-sub { font-family: "JetBrains Mono", Consolas, monospace; font-size: 11px; color: #94A3B8; }

        .fl-section-card {
            background: #0C1825;
            border: 1px solid rgba(41, 64, 82, 0.65);
            border-radius: 9px;
            padding: 11px 14px;
            display: flex;
            flex-direction: column;
            gap: 9px;
        }
        .fl-section-title { font-size: 13px; font-weight: 700; color: #F1F5F9; }
        .fl-press-row {
            display: flex;
            align-items: center;
            gap: 8px;
            flex-wrap: wrap;
        }
        .fl-press-btn {
            min-width: 118px;
            height: 34px;
            padding: 0 14px;
            border-radius: 7px;
            border: 1px solid #294052;
            background: #101D2B;
            color: #E2E8F0;
            font-size: 12.5px;
            font-weight: 700;
            cursor: pointer;
            transition: all 140ms ease;
        }
        .fl-press-btn[data-expect="fall"]:hover,
        .fl-press-btn[data-expect="fall"].active {
            border-color: #EF4444;
            background: rgba(239, 68, 68, 0.22);
            color: #FECACA;
        }
        .fl-press-btn[data-expect="non_fall"]:hover,
        .fl-press-btn[data-expect="non_fall"].active {
            border-color: #22D3EE;
            background: rgba(34, 211, 238, 0.18);
            color: #A5F3FC;
        }
        .fl-undo-row {
            display: flex;
            align-items: center;
            gap: 10px;
            flex-wrap: wrap;
            font-size: 12px;
            color: #94A3B8;
        }
        .fl-motion-canvas {
            width: 100%;
            height: 76px;
            display: block;
            border-radius: 6px;
            background: #07111C;
        }
        .fl-section-head {
            display: flex;
            align-items: center;
            justify-content: space-between;
            gap: 10px;
            flex-wrap: wrap;
        }
        .fl-tx-select {
            height: 26px;
            padding: 0 8px;
            border-radius: 6px;
            border: 1px solid #294052;
            background: #101D2B;
            color: #E2E8F0;
            font-family: "JetBrains Mono", Consolas, monospace;
            font-size: 11px;
        }

        .fl-table-wrap { overflow-x: auto; }
        .fl-table {
            width: 100%;
            border-collapse: collapse;
            font-size: 12px;
        }
        .fl-table th {
            text-align: left;
            padding: 7px 10px;
            font-size: 11px;
            font-weight: 700;
            color: #94A3B8;
            border-bottom: 1px solid #294052;
            white-space: nowrap;
        }
        .fl-table td {
            padding: 7px 10px;
            border-bottom: 1px solid rgba(41, 64, 82, 0.35);
            color: #E2E8F0;
            white-space: nowrap;
        }
        .fl-table tbody tr:hover { background: rgba(34, 211, 238, 0.04); }
        .fl-txt-fall { color: #FCA5A5; font-weight: 700; }
        .fl-txt-pass { color: #86EFAC; font-weight: 700; }
        .fl-txt-warn { color: #FCD34D; font-weight: 600; }
        .fl-txt-muted { color: #94A3B8; }
        .fl-recent-scroll { max-height: 360px; overflow-y: auto; }
        .fl-recent-scroll th { position: sticky; top: 0; background: #0C1825; }

        @media (max-width: 860px) {
            .fl-hero-grid { grid-template-columns: 1fr; }
        }
    `;
    document.head.appendChild(style);

    // ------------------------------------------------------------------------
    // 2. Sidebar Tab & Panel
    // ------------------------------------------------------------------------
    const button = document.createElement('button');
    button.className = 'tab-btn';
    button.dataset.view = 'fall_log';
    button.textContent = 'Log kiểm thử';
    nav.appendChild(button);

    const panel = document.createElement('section');
    panel.id = 'fall-log-panel';
    panel.className = 'panel';
    panel.hidden = true;
    panel.innerHTML = `
        <div class="fl-top-head">
            <div class="fl-top-title">
                <h2>Đối chiếu Model · Độ phủ bóng · Kết quả cuối</h2>
                <span class="fl-status-txt" id="fl-conn-status">Đang chờ tín hiệu</span>
                <span class="fl-meta-txt" id="fl-conn-meta">—</span>
            </div>
            <div class="fl-toolbar">
                <button type="button" class="fl-btn" id="fl-btn-export">Xuất CSV</button>
                <button type="button" class="fl-btn" id="fl-btn-clear">Xóa log</button>
            </div>
        </div>

        <div class="fl-hero-grid">
            <article class="fl-hero-card" id="fl-card-model">
                <div class="fl-hero-lbl">Model (chính)</div>
                <div class="fl-hero-val" id="fl-live-model">—</div>
                <div class="fl-hero-sub" id="fl-live-model-meta">Ngưỡng — · điểm gần nhất —</div>
            </article>
            <article class="fl-hero-card" id="fl-card-shadow">
                <div class="fl-hero-lbl">Độ phủ bóng (Shadow)</div>
                <div class="fl-hero-val" id="fl-live-shadow">—</div>
                <div class="fl-hero-sub" id="fl-live-shadow-meta">Ngưỡng — · điểm —</div>
            </article>
            <article class="fl-hero-card" id="fl-card-final">
                <div class="fl-hero-lbl">Kết quả cuối cùng</div>
                <div class="fl-hero-val" id="fl-live-final">—</div>
                <div class="fl-hero-sub" id="fl-live-final-meta">Kết hợp Model + Độ phủ bóng</div>
            </article>
        </div>

        <section class="fl-section-card">
            <div class="fl-section-title">Bấm đúng lúc bắt đầu động tác</div>
            <div class="fl-press-row" id="fl-press-row">
                ${ACTIONS.map(a => `<button type="button" class="fl-press-btn" data-gt="${a.id}" data-expect="${a.expectFall ? 'fall' : 'non_fall'}">${a.label}</button>`).join('')}
            </div>
            <div class="fl-undo-row">
                <button type="button" class="fl-btn" id="fl-btn-undo">Bỏ lần bấm cuối</button>
                <span id="fl-last-press">Chưa bấm động tác nào</span>
            </div>
        </section>

        <section class="fl-section-card">
            <div class="fl-section-head">
                <div class="fl-section-title">Mức chuyển động, 30 giây gần nhất</div>
                <div style="display:flex;align-items:center;gap:8px">
                    <span class="fl-meta-txt" id="fl-motion-span">—</span>
                    <select class="fl-tx-select" id="fl-tx-select" aria-label="Chọn TX hiển thị chuyển động"></select>
                </div>
            </div>
            <canvas class="fl-motion-canvas" id="fl-motion-canvas"></canvas>
        </section>

        <section class="fl-section-card">
            <div class="fl-section-title">Đếm theo lần bấm</div>
            <div class="fl-table-wrap">
                <table class="fl-table">
                    <thead>
                        <tr>
                            <th>Động tác</th>
                            <th>Cần</th>
                            <th>Model báo ngã</th>
                            <th>Độ phủ bóng báo</th>
                            <th>Kết quả cuối báo ngã</th>
                        </tr>
                    </thead>
                    <tbody id="fl-count-tbody"></tbody>
                </table>
            </div>
        </section>

        <section class="fl-section-card">
            <div class="fl-section-title">Nhật ký sự kiện (khi Model báo ngã hoặc kết thúc lượt bấm động tác)</div>
            <div class="fl-table-wrap fl-recent-scroll">
                <table class="fl-table">
                    <thead>
                        <tr>
                            <th>Lúc</th>
                            <th>Model</th>
                            <th>Điểm</th>
                            <th>Độ phủ bóng</th>
                            <th>Điểm (dRSSI · dLoS · tone)</th>
                            <th>Kết quả cuối</th>
                            <th>Thực tế</th>
                        </tr>
                    </thead>
                    <tbody id="fall-log-tbody"></tbody>
                </table>
            </div>
        </section>
    `;
    main.insertBefore(panel, main.querySelector('footer'));

    // ------------------------------------------------------------------------
    // 3. Action Press & Export Controls
    // ------------------------------------------------------------------------
    function fmtShadowDetail(insp) {
        if (!insp || !insp.ready) return '—';
        const s = typeof insp.score === 'number' ? insp.score.toFixed(2) : '—';
        const rd = typeof insp.rssi_drop_db === 'number' ? insp.rssi_drop_db.toFixed(2) : '—';
        const ld = typeof insp.los_drop === 'number' ? insp.los_drop.toFixed(3) : '—';
        const ts = typeof insp.tone_shift === 'number' ? Math.round(insp.tone_shift * 100) + '%' : '—';
        return `${s} (${rd}dB · ${ld} · ${ts})`;
    }

    function finalizeUnloggedTrials(forceLast = false) {
        const now = Date.now();
        const cur = getCurrentLinkSnapshot();
        let changed = false;
        for (let i = 0; i < state.trials.length; i++) {
            const tr = state.trials[i];
            if (tr.logged) continue;
            const isLast = i === state.trials.length - 1;
            const expired = (now - tr.pressWallMs) > TRIAL_WINDOW_MS;
            if (!isLast || forceLast || expired) {
                tr.logged = true;
                changed = true;
                state.logs.unshift({
                    wall_ms: now,
                    model_alarm: false,
                    model_score_str: cur ? fmtScore(cur.score, cur.logit) : '—',
                    shadow_ready: cur ? cur.shadowReady : false,
                    shadow_pass: cur ? (cur.shadowPass || tr.shadowHit) : tr.shadowHit,
                    shadow_score_str: cur && cur.shadowScore != null ? cur.shadowScore.toFixed(2) : '—',
                    shadow_detail: cur ? fmtShadowDetail({
                        ready: cur.shadowReady,
                        score: cur.shadowScore,
                        rssi_drop_db: cur.rssiDrop,
                        los_drop: cur.toneShift != null ? cur.losDrop : null,
                        tone_shift: cur.toneShift
                    }) : '—',
                    blocked: false,
                    final_alarm: false,
                    actual: tr.type
                });
            }
        }
        if (changed) {
            if (state.logs.length > MAX_LOGS) state.logs.length = MAX_LOGS;
            saveState();
        }
    }

    function triggerActionPress(type) {
        finalizeUnloggedTrials(true);
        const cur = getCurrentLinkSnapshot();
        const sessionSec = cur ? Math.max(0, (cur.t || 0) - (cur.t0 || 0)) : 0;
        state.trials.push({
            id: Date.now() + '_' + Math.random().toString(36).slice(2, 6),
            type,
            pressWallMs: Date.now(),
            pressSessionSec: sessionSec,
            modelHit: false,
            shadowHit: false,
            finalHit: false,
            logged: false
        });
        saveState();
        updatePressUI();
        renderCountTable();
        renderLogTable();
    }

    panel.querySelectorAll('.fl-press-btn').forEach(btn => {
        btn.onclick = () => triggerActionPress(btn.dataset.gt);
    });

    document.getElementById('fl-btn-undo').onclick = () => {
        if (!state.trials.length) return;
        state.trials.pop();
        saveState();
        updatePressUI();
        renderCountTable();
    };

    document.getElementById('fl-btn-clear').onclick = () => {
        state = { trials: [], outside: { model: 0, shadow: 0, final: 0 }, logs: [] };
        saveState();
        updatePressUI();
        renderCountTable();
        renderLogTable();
    };

    document.getElementById('fl-btn-export').onclick = () => {
        const header = ['Luc', 'Model', 'Diem_Model', 'Do_phu_bong', 'Chi_tiet_Phu_bong', 'Ket_qua_cuoi', 'Thuc_te'];
        const rows = state.logs.map(item => [
            fmtTime(item.wall_ms),
            item.model_alarm ? 'Nghi nga' : 'Khong phai nga',
            item.model_score_str || '',
            item.shadow_ready ? (item.shadow_pass ? 'Co phu bong' : 'Khong phu bong') : 'Chua du mau',
            item.shadow_detail || item.shadow_score_str || '',
            item.final_alarm ? 'Bao nga' : (item.blocked ? 'Khong bao nga (Bi chan)' : 'Khong bao nga'),
            gtLabel(item.actual)
        ]);
        const csv = [header, ...rows].map(r => r.map(v => `"${String(v).replace(/"/g, '""')}"`).join(',')).join('\n');
        const blob = new Blob(['\uFEFF' + csv], { type: 'text/csv;charset=utf-8;' });
        const a = document.createElement('a');
        a.href = URL.createObjectURL(blob);
        a.download = `fall_log_${Date.now()}.csv`;
        a.click();
        URL.revokeObjectURL(a.href);
    };

    function updatePressUI() {
        const act = activeTrial();
        const last = state.trials[state.trials.length - 1];
        panel.querySelectorAll('.fl-press-btn').forEach(btn => {
            btn.classList.toggle('active', Boolean(act && act.type === btn.dataset.gt));
        });
        const info = document.getElementById('fl-last-press');
        if (info) {
            info.textContent = last
                ? `Lần bấm cuối: ${gtLabel(last.type)}, giây ${last.pressSessionSec.toFixed(1)}`
                : 'Chưa bấm động tác nào';
        }
    }

    // ------------------------------------------------------------------------
    // 4. Tab Switching
    // ------------------------------------------------------------------------
    const originalSetView = setView;
    let savedVisibility = [];
    let navigation = 0;

    setView = async function (view) {
        const request = ++navigation;
        if (logVisible) {
            for (const [element, hidden, display] of savedVisibility) {
                element.hidden = hidden;
                element.style.display = display;
            }
            panel.hidden = true;
            logVisible = false;
        }
        if (view !== 'fall_log') return originalSetView(view);
        await originalSetView('overview');
        if (request !== navigation) return;

        activeView = 'fall_log';
        savedVisibility = Array.from(main.children)
            .filter(element => element !== panel && !element.matches('header'))
            .map(element => [element, element.hidden, element.style.display]);
        for (const [element] of savedVisibility) {
            element.hidden = true;
            element.style.display = 'none';
        }
        panel.hidden = false;
        logVisible = true;

        button.textContent = 'Log kiểm thử';
        document.getElementById('page-title').textContent = 'Log kiểm thử';
        document.querySelectorAll('.tab-btn').forEach(tab => {
            tab.classList.toggle('active', tab === button);
        });
        renderAll();
    };

    button.addEventListener('click', () => setView('fall_log'));

    // ------------------------------------------------------------------------
    // 5. Data Polling & Rendering
    // ------------------------------------------------------------------------
    async function fetchJson(path) {
        const controller = new AbortController();
        const timer = setTimeout(() => controller.abort(), 2500);
        try {
            const res = await fetch(service.origin + path, { cache: 'no-store', signal: controller.signal });
            if (!res.ok) throw new Error('HTTP ' + res.status);
            return await res.json();
        } finally {
            clearTimeout(timer);
        }
    }

    function ingestTraceMotion(tr) {
        const traceLinks = Array.isArray(tr?.links) ? tr.links : [];
        for (const tl of traceLinks) {
            const mac = (tl.mac || '').toUpperCase();
            const snap = tl.snapshot || {};
            const incoming = Array.isArray(snap.filtered) ? snap.filtered : [];
            const sess = typeof snap.session === 'number' ? snap.session : -1;
            let entry = motionByMac.get(mac);
            if (!entry) {
                entry = { session: sess, rows: [] };
                motionByMac.set(mac, entry);
            }
            if (sess !== entry.session) {
                entry.session = sess;
                entry.rows = [];
            }
            if (!incoming.length) continue;
            if (entry.rows.length && incoming[0][0] < entry.rows[entry.rows.length - 1][0] - 1.0 &&
                incoming[incoming.length - 1][0] < entry.rows[entry.rows.length - 1][0] - 1.0) {
                entry.rows = [];
            }
            let lastT = entry.rows.length ? entry.rows[entry.rows.length - 1][0] : -1e30;
            for (const pt of incoming) {
                if (!Array.isArray(pt) || pt.length < 2) continue;
                if (pt[0] > lastT + 1e-6) {
                    entry.rows.push([pt[0], pt[1]]);
                    lastT = pt[0];
                }
            }
            if (entry.rows.length) {
                const cutoff = entry.rows[entry.rows.length - 1][0] - 35.0;
                while (entry.rows.length && entry.rows[0][0] < cutoff) {
                    entry.rows.shift();
                }
            }
        }
    }

    function needsMotionBackfill() {
        if (forceBackfill) return true;
        const traceLinks = Array.isArray(lastTrace?.links) ? lastTrace.links : [];
        if (!lastTrace?.running || !traceLinks.length) return false;
        const mac = selectedLogMac || (traceLinks[0].mac || '').toUpperCase();
        const entry = motionByMac.get(mac);
        const tl = traceLinks.find(x => (x.mac || '').toUpperCase() === mac) || traceLinks[0];
        const snap = tl?.snapshot || {};
        const sessionDur = Math.max(0, (snap.t || 0) - (snap.t0 || 0));
        if (!entry || entry.rows.length < 2) return sessionDur > 13.0;
        const span = entry.rows[entry.rows.length - 1][0] - entry.rows[0][0];
        return sessionDur > 14.0 && span < 27.5;
    }

    function getCurrentLinkSnapshot() {
        const traceLinks = Array.isArray(lastTrace?.links) ? lastTrace.links : [];
        const shadowLinks = Array.isArray(lastShadow?.links) ? lastShadow.links : [];
        const logit = lastTrace?.active_model === 'v121';
        const shadowGate = Boolean(lastShadow?.shadow_gate);
        const shadowThresh = typeof lastShadow?.threshold === 'number' ? lastShadow.threshold : 0.45;

        const macs = traceLinks.map(tl => (tl.mac || '').toUpperCase()).filter(Boolean);
        if (!selectedLogMac || !macs.includes(selectedLogMac)) {
            selectedLogMac = macs[0] || '';
        }
        const txSel = document.getElementById('fl-tx-select');
        if (txSel) {
            const curOpts = Array.from(txSel.options).map(o => o.value);
            if (curOpts.join(',') !== macs.join(',')) {
                txSel.replaceChildren();
                macs.forEach((m, idx) => {
                    const opt = document.createElement('option');
                    opt.value = m;
                    opt.textContent = `TX ${idx + 1} · ${m}`;
                    txSel.appendChild(opt);
                });
            }
            if (selectedLogMac && txSel.value !== selectedLogMac) txSel.value = selectedLogMac;
            txSel.hidden = macs.length <= 1;
        }

        let chosen = null;
        for (const tl of traceLinks) {
            const mac = (tl.mac || '').toUpperCase();
            const snap = tl.snapshot || {};
            const sl = shadowLinks.find(x => (x.mac || '').toUpperCase() === mac) || {};
            const insp = sl.inspect || {};
            const last = snap.last || {};
            const score = typeof last.score === 'number' ? last.score : null;
            const modelAlarm = Boolean(last.alarm);
            const shadowReady = Boolean(insp.ready);
            const shadowPass = Boolean(insp.pass);
            const blocked = shadowGate && shadowReady && !shadowPass;
            const finalAlarm = modelAlarm && !blocked;
            const buffered = motionByMac.get(mac)?.rows || (Array.isArray(snap.filtered) ? snap.filtered : []);

            const item = {
                mac,
                logit,
                tau: snap.tau,
                t: snap.t || 0,
                t0: snap.t0 || 0,
                rateHz: snap.rate_hz || 0,
                filtered: buffered,
                score,
                modelAlarm,
                shadowGate,
                shadowThresh,
                shadowReady,
                shadowPass,
                shadowScore: typeof insp.score === 'number' ? insp.score : null,
                rssiDrop: typeof insp.rssi_drop_db === 'number' ? insp.rssi_drop_db : null,
                losDrop: typeof insp.los_drop === 'number' ? insp.los_drop : null,
                toneShift: typeof insp.tone_shift === 'number' ? insp.tone_shift : null,
                blocked,
                finalAlarm,
                running: Boolean(lastTrace?.running)
            };
            if (mac === selectedLogMac) {
                chosen = item;
                break;
            }
            if (!chosen) chosen = item;
        }
        return chosen;
    }

    const txSelectEl = document.getElementById('fl-tx-select');
    if (txSelectEl) {
        txSelectEl.onchange = () => {
            selectedLogMac = (txSelectEl.value || '').toUpperCase();
            renderAll();
        };
    }

    function drawMotionChart(cur) {
        const canvas = document.getElementById('fl-motion-canvas');
        const spanEl = document.getElementById('fl-motion-span');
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

        const padL = 8, padR = 8, padT = 6, padB = 18;
        const pw = Math.max(20, w - padL - padR);
        const ph = Math.max(14, h - padT - padB);

        const rows = cur?.filtered || [];
        if (rows.length < 2) {
            if (spanEl) spanEl.textContent = 'Đang tích lũy dữ liệu…';
            ctx.fillStyle = '#64748B';
            ctx.font = '11px "Inter", sans-serif';
            ctx.textAlign = 'center';
            ctx.fillText('Chờ dữ liệu chuyển động…', w / 2, h / 2 - 4);
            ctx.restore();
            return;
        }

        const tEnd = rows[rows.length - 1][0];
        const tStart = tEnd - 30.0;
        const actualSpan = Math.min(30.0, Math.max(0, tEnd - Math.max(tStart, rows[0][0])));
        if (spanEl) {
            spanEl.textContent = `Đang vẽ ${actualSpan.toFixed(1)}/30.0 giây`;
        }

        const xOf = t => padL + ((Math.max(tStart, Math.min(tEnd, t)) - tStart) / 30.0) * pw;
        ctx.strokeStyle = 'rgba(41, 64, 82, 0.45)';
        ctx.lineWidth = 1;
        ctx.font = '10px "JetBrains Mono", monospace';
        ctx.fillStyle = '#64748B';
        ctx.textBaseline = 'top';
        for (const rel of [-30, -15, 0]) {
            const x = xOf(tEnd + rel);
            ctx.beginPath();
            ctx.moveTo(x, padT);
            ctx.lineTo(x, padT + ph);
            ctx.stroke();
            ctx.textAlign = rel === -30 ? 'left' : (rel === 0 ? 'right' : 'center');
            ctx.fillText(rel === 0 ? 'Hiện tại' : `${rel}s`, x, padT + ph + 3);
        }

        let maxV = 0.05;
        for (const r of rows) if (r[0] >= tStart && r[1] > maxV) maxV = r[1];

        ctx.strokeStyle = '#38BDF8';
        ctx.lineWidth = 1.8;
        ctx.beginPath();
        let firstX = null, lastX = null;
        for (const r of rows) {
            if (r[0] < tStart) continue;
            const x = xOf(r[0]);
            const y = padT + ph - (r[1] / maxV) * (ph - 2);
            if (firstX == null) { ctx.moveTo(x, y); firstX = x; }
            else ctx.lineTo(x, y);
            lastX = x;
        }
        ctx.stroke();
        if (firstX != null && lastX != null) {
            ctx.lineTo(lastX, padT + ph);
            ctx.lineTo(firstX, padT + ph);
            ctx.closePath();
            ctx.fillStyle = 'rgba(56, 189, 248, 0.12)';
            ctx.fill();
        }
        ctx.restore();
    }

    function renderLiveCards(cur) {
        const stEl = document.getElementById('fl-conn-status');
        const metaEl = document.getElementById('fl-conn-meta');
        if (stEl) {
            stEl.textContent = lastPollError ? 'Mất kết nối' : (cur?.running ? 'Đang nhận tín hiệu' : 'Đã dừng');
            stEl.className = 'fl-status-txt' + (!lastPollError && cur?.running ? ' live' : '');
        }
        if (metaEl) {
            const sec = cur ? Math.max(0, cur.t - cur.t0).toFixed(0) : '0';
            metaEl.textContent = cur
                ? `${cur.mac} · ${cur.rateHz ? cur.rateHz.toFixed(0) + ' gói/giây' : '—'} · phiên ${sec} giây`
                : '—';
        }

        const cModel = document.getElementById('fl-card-model');
        const cShadow = document.getElementById('fl-card-shadow');
        const cFinal = document.getElementById('fl-card-final');
        if (!cModel || !cShadow || !cFinal) return;

        if (!cur || lastPollError) {
            cModel.className = 'fl-hero-card';
            cShadow.className = 'fl-hero-card';
            cFinal.className = 'fl-hero-card';
            document.getElementById('fl-live-model').textContent = '—';
            document.getElementById('fl-live-shadow').textContent = '—';
            document.getElementById('fl-live-final').textContent = '—';
            return;
        }

        cModel.className = 'fl-hero-card ' + (cur.modelAlarm ? 'is-fall' : '');
        document.getElementById('fl-live-model').textContent = cur.modelAlarm ? 'Nghi ngã' : 'Không phải ngã';
        document.getElementById('fl-live-model-meta').textContent =
            `Ngưỡng ${fmtScore(cur.tau, cur.logit)} · điểm gần nhất ${fmtScore(cur.score, cur.logit)}`;

        cShadow.className = 'fl-hero-card ' + (cur.shadowReady && cur.shadowPass ? 'is-pass' : '');
        document.getElementById('fl-live-shadow').textContent = !cur.shadowReady
            ? 'Chưa đủ mẫu'
            : (cur.shadowPass ? 'Có phủ bóng' : 'Không phủ bóng');
        document.getElementById('fl-live-shadow-meta').textContent =
            `Ngưỡng ${cur.shadowThresh.toFixed(2)} · điểm ${cur.shadowScore != null ? cur.shadowScore.toFixed(2) : '—'} · Cổng ${cur.shadowGate ? 'Bật' : 'Tắt'}`;

        cFinal.className = 'fl-hero-card ' + (cur.finalAlarm ? 'is-fall' : '');
        document.getElementById('fl-live-final').textContent = cur.finalAlarm ? 'Báo ngã' : 'Không báo ngã';
        document.getElementById('fl-live-final-meta').textContent = cur.blocked
            ? 'Model báo ngã nhưng bị Độ phủ bóng chặn'
            : (!cur.shadowGate ? 'Cổng Shadow đang Tắt (theo Model)' : 'Kết hợp Model + Độ phủ bóng');
    }

    function renderCountTable() {
        const tbody = document.getElementById('fl-count-tbody');
        if (!tbody) return;
        const sum = (arr, k) => arr.filter(x => x[k]).length;
        const rowsHtml = ACTIONS.map(a => {
            const list = state.trials.filter(t => t.type === a.id);
            if (!list.length && a.id !== 'fall' && a.id !== 'stand_up' && a.id !== 'sit_down') return '';
            return `
                <tr>
                    <td><strong>${a.label}</strong></td>
                    <td>${a.expectFall ? 'báo' : 'không báo'}</td>
                    <td class="mono">${sum(list, 'modelHit')}/${list.length}</td>
                    <td class="mono">${sum(list, 'shadowHit')}/${list.length}</td>
                    <td class="mono">${sum(list, 'finalHit')}/${list.length}</td>
                </tr>
            `;
        }).join('');

        tbody.innerHTML = rowsHtml + `
            <tr>
                <td><strong>Báo ngoài các lần bấm</strong></td>
                <td>không báo</td>
                <td class="mono">${state.outside.model}</td>
                <td class="mono">${state.outside.shadow}</td>
                <td class="mono">${state.outside.final}</td>
            </tr>
        `;
    }

    function renderLogTable() {
        const tbody = document.getElementById('fall-log-tbody');
        if (!tbody) return;
        if (!state.logs.length) {
            tbody.innerHTML = '<tr><td colspan="7" style="text-align:center;color:#64748B;padding:20px">Chưa có dữ liệu chuyển động.</td></tr>';
            return;
        }
        tbody.innerHTML = state.logs.map(item => `
            <tr>
                <td class="mono">${fmtTime(item.wall_ms)}</td>
                <td class="${item.model_alarm ? 'fl-txt-fall' : 'fl-txt-muted'}">${item.model_alarm ? 'Nghi ngã' : 'Không phải ngã'}</td>
                <td class="mono">${item.model_score_str || '—'}</td>
                <td class="${item.shadow_ready ? (item.shadow_pass ? 'fl-txt-pass' : 'fl-txt-warn') : 'fl-txt-muted'}">${!item.shadow_ready ? 'Chưa đủ mẫu' : (item.shadow_pass ? 'Có phủ bóng' : 'Không phủ bóng')}</td>
                <td class="mono">${item.shadow_detail || item.shadow_score_str || '—'}</td>
                <td class="${item.final_alarm ? 'fl-txt-fall' : (item.blocked ? 'fl-txt-warn' : 'fl-txt-muted')}">${item.final_alarm ? 'Báo ngã' : (item.blocked ? 'Không (Bị chặn)' : 'Không báo ngã')}</td>
                <td class="${item.actual ? (isFallAction(item.actual) ? 'fl-txt-fall' : 'fl-txt-pass') : 'fl-txt-muted'}">${gtLabel(item.actual)}</td>
            </tr>
        `).join('');
    }

    function renderAll() {
        const cur = getCurrentLinkSnapshot();
        updatePressUI();
        renderLiveCards(cur);
        drawMotionChart(cur);
        renderCountTable();
        renderLogTable();
    }

    function attributeHit(kind) {
        const act = activeTrial();
        if (act) {
            if (!act[kind + 'Hit']) {
                act[kind + 'Hit'] = true;
                saveState();
            }
        } else {
            state.outside[kind] = (state.outside[kind] || 0) + 1;
            saveState();
        }
    }

    async function pollEvaluation() {
        try {
            const traceUrl = needsMotionBackfill() ? '/api/fall/trace?trace_s=32' : '/api/fall/trace';
            const [tr, sh] = await Promise.all([
                fetchJson(traceUrl),
                fetchJson('/api/fall/shadow')
            ]);
            lastTrace = tr;
            lastShadow = sh;
            lastPollError = false;
            forceBackfill = false;
            ingestTraceMotion(tr);

            const sid = sh.session_id || tr.session_id || '';
            const logit = (sh.active_model || tr.active_model) === 'v121';
            const links = Array.isArray(sh.links) ? sh.links : [];
            const cur = getCurrentLinkSnapshot();
            const act = activeTrial();

            // 1. Attribute model & final alarm events from /api/fall/shadow
            for (const l of links) {
                const mac = (l.mac || '').toUpperCase();
                for (const ev of (Array.isArray(l.events) ? l.events : [])) {
                    const key = `${sid}:${mac}:${ev.wall_ms}`;
                    if (!seenShadowEvents.has(key)) {
                        seenShadowEvents.add(key);
                        if (seededEvents && sh.running) {
                            const insp = ev.inspect || {};
                            attributeHit('model');
                            if (!ev.blocked) attributeHit('final');
                            if (act) act.logged = true;
                            state.logs.unshift({
                                wall_ms: ev.wall_ms || Date.now(),
                                model_alarm: true,
                                model_score_str: fmtScore(ev.fall_score, logit),
                                shadow_ready: Boolean(insp.ready),
                                shadow_pass: Boolean(insp.pass),
                                shadow_score_str: typeof insp.score === 'number' ? insp.score.toFixed(2) : '—',
                                shadow_detail: fmtShadowDetail(insp),
                                blocked: Boolean(ev.blocked),
                                final_alarm: !ev.blocked,
                                actual: act ? act.type : ''
                            });
                        }
                    }
                }
            }
            seededEvents = true;

            // 2. Attribute shadow rising edge & finalize expired trials that had no model alarm
            if (cur && cur.running) {
                if (cur.shadowReady && cur.shadowPass && !prevShadowPass) {
                    attributeHit('shadow');
                }
                prevShadowPass = Boolean(cur.shadowReady && cur.shadowPass);
            } else {
                prevShadowPass = false;
            }
            finalizeUnloggedTrials(false);

            if (state.logs.length > MAX_LOGS) state.logs.length = MAX_LOGS;
            saveState();
        } catch {
            lastPollError = true;
        } finally {
            updatePressUI();
            if (logVisible) renderAll();
            setTimeout(pollEvaluation, 900);
        }
    }

    updatePressUI();
    pollEvaluation();
})();
