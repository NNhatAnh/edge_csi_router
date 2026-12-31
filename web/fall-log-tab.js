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
    const seenAlarms = new Set();
    let seededEvents = false;
    let lastTrace = null;
    let lastPollError = false;
    let logVisible = false;
    let lastSampleSec = -1;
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
                    ? { model: p.outside.model || 0, final: p.outside.final || 0 }
                    : { model: 0, final: 0 },
                logs: Array.isArray(p.logs) ? p.logs : []
            };
        } catch {
            return { trials: [], outside: { model: 0, final: 0 }, logs: [] };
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
        { id: 'fall', get label() { return ui('Ngã', 'Fall'); }, expectFall: true },
        { id: 'walk_fall', get label() { return ui('Đang đi rồi ngã', 'Walk then fall'); }, expectFall: true },
        { id: 'stand_up', get label() { return ui('Đứng lên', 'Stand up'); }, expectFall: false },
        { id: 'sit_down', get label() { return ui('Ngồi xuống', 'Sit down'); }, expectFall: false },
        { id: 'lie_down', get label() { return ui('Nằm xuống', 'Lie down'); }, expectFall: false },
        { id: 'walk', get label() { return ui('Đi lại', 'Walk'); }, expectFall: false },
        { id: 'walk_stop', get label() { return ui('Đi rồi dừng', 'Walk then stop'); }, expectFall: false },
        { id: 'stay_still', get label() { return ui('Ở yên', 'Stay still'); }, expectFall: false }
    ];
    const ACTION_MAP = Object.fromEntries(ACTIONS.map(a => [a.id, a]));

    function gtLabel(type) {
        if (ACTION_MAP[type]) return ACTION_MAP[type].label;
        if (type === 'non_fall') return ui('Không ngã', 'No fall');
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
        return new Date(ms || Date.now()).toLocaleTimeString(ui('vi-VN', 'en-GB'), { hour12: false });
    }

    function fmtEnergy(event) {
        if (!Number.isFinite(event?.energy_db)) return '—';
        const db = event.energy_db;
        // Do not display a rounded-up value as meeting the threshold.
        if (event.energy_pass === false && Number(db.toFixed(2)) >= event.energy_threshold_db)
            return '<' + event.energy_threshold_db.toFixed(2);
        return db.toFixed(2);
    }

    function energyResult(event) {
        if (event?.energy_gate === false) return ui('Tắt', 'Off');
        if (event?.energy_gate && !Number.isFinite(event.energy_db)) return ui('Thiếu dữ liệu', 'Missing data');
        return event?.energy_pass === true ? ui('Đạt', 'Passed') : event?.energy_pass === false ? ui('Dưới ngưỡng', 'Below threshold') : '—';
    }

    function reasonLabel(event) {
        return ({
            NGA: ui('Báo ngã', 'Fall alert'), im_lang: ui('Trong 10 s sau báo ngã', 'Within 10 s of previous alert'), luat_nhe_bo: ui('Yên dưới 50%', 'Still for less than 50%'),
            bung_yeu: ui('Burst yếu', 'Weak burst'), thieu_tin_hieu: ui('Thiếu CSI', 'Missing CSI'),
            energy_missing: ui('Thiếu năng lượng', 'Missing energy'), energy_low: ui('Dưới 10 dB', 'Below 10 dB')
        })[event.reason] || '—';
    }

    function profileLabel(id) {
        if (id === 'v131t') return ui('1.3.1 (bản thử C1)', '1.3.1 (C1 trial)');
        return id === 'v131' ? '1.3.1' : id === 'v13_10s' ? '1.3 (10s)' : '—';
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
            grid-template-columns: repeat(2, minmax(0, 1fr));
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
        .fl-hero-lbl { font-size: 11.5px; font-weight: 700; color: #94A3B8; }
        .fl-hero-val { font-size: 23px; font-weight: 800; color: #F1F5F9; line-height: 1.2; }
        .fl-hero-card.is-fall .fl-hero-val { color: #FCA5A5; }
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
    button.textContent = ui('Log kiểm thử', 'Test log');
    nav.appendChild(button);

    const panel = document.createElement('section');
    panel.id = 'fall-log-panel';
    panel.className = 'panel';
    panel.hidden = true;
    panel.innerHTML = `
        <div class="fl-top-head">
            <div class="fl-top-title">
                <h2 data-en="Model output and final decision">Đối chiếu Model · Kết quả cuối</h2>
                <span class="fl-status-txt" id="fl-conn-status" data-en="Waiting for signal">Đang chờ tín hiệu</span>
                <span class="fl-meta-txt" id="fl-conn-meta">—</span>
            </div>
            <div class="fl-toolbar">
                <button type="button" class="fl-btn" id="fl-btn-export" data-en="Export CSV">Xuất CSV</button>
                <button type="button" class="fl-btn" id="fl-btn-clear" data-en="Clear log">Xóa log</button>
            </div>
        </div>

        <div class="fl-hero-grid">
            <article class="fl-hero-card" id="fl-card-model">
                <div class="fl-hero-lbl" data-en="Primary model">Model (chính)</div>
                <div class="fl-hero-val" id="fl-live-model">—</div>
                <div class="fl-hero-sub" id="fl-live-model-meta" data-en="Threshold — · latest score —">Ngưỡng — · điểm gần nhất —</div>
            </article>
            <article class="fl-hero-card" id="fl-card-final">
                <div class="fl-hero-lbl" data-en="Final decision">Kết quả cuối cùng</div>
                <div class="fl-hero-val" id="fl-live-final">—</div>
                <div class="fl-hero-sub" id="fl-live-final-meta" data-en="Based on the fall detector alert">Theo cảnh báo của bộ phát hiện ngã</div>
            </article>
        </div>

        <section class="fl-section-card">
            <div class="fl-section-title" data-en="Press a button when the action starts">Bấm đúng lúc bắt đầu động tác</div>
            <div class="fl-press-row" id="fl-press-row">
                ${ACTIONS.map(a => `<button type="button" class="fl-press-btn" data-gt="${a.id}" data-expect="${a.expectFall ? 'fall' : 'non_fall'}">${a.label}</button>`).join('')}
            </div>
            <div class="fl-undo-row">
                <button type="button" class="fl-btn" id="fl-btn-undo" data-en="Undo last press">Bỏ lần bấm cuối</button>
                <span id="fl-last-press" data-en="No action recorded">Chưa bấm động tác nào</span>
            </div>
        </section>

        <section class="fl-section-card">
            <div class="fl-section-head">
                <div class="fl-section-title" data-en="Motion in the last 30 seconds">Mức chuyển động, 30 giây gần nhất</div>
                <div style="display:flex;align-items:center;gap:8px">
                    <span class="fl-meta-txt" id="fl-motion-span">—</span>
                    <select class="fl-tx-select" id="fl-tx-select" aria-label="Chọn TX hiển thị chuyển động" data-en-aria-label="Choose TX for the motion chart"></select>
                </div>
            </div>
            <canvas class="fl-motion-canvas" id="fl-motion-canvas"></canvas>
        </section>

        <section class="fl-section-card">
            <div class="fl-section-title" data-en="Results by action">Đếm theo lần bấm</div>
            <div class="fl-table-wrap">
                <table class="fl-table">
                    <thead>
                        <tr>
                            <th data-en="Action">Động tác</th>
                            <th data-en="Expected">Cần</th>
                            <th data-en="Model detections">Model báo ngã</th>
                            <th data-en="Final alerts">Kết quả cuối báo ngã</th>
                        </tr>
                    </thead>
                    <tbody id="fl-count-tbody"></tbody>
                </table>
            </div>
        </section>

        <section class="fl-section-card">
            <div class="fl-section-title" data-en="Event log for suspected falls and completed trials">Nhật ký sự kiện (khi Model báo ngã hoặc kết thúc lượt bấm động tác)</div>
            <div class="fl-table-wrap fl-recent-scroll">
                <table class="fl-table">
                    <thead>
                        <tr>
                            <th data-en="Time">Lúc</th>
                            <th>TX</th><th data-en="Version">Phiên bản</th>
                            <th>Model</th>
                            <th data-en="Score">Điểm</th>
                            <th data-en="Energy (dB)">Năng lượng (dB)</th>
                            <th data-en="Energy gate">Lọc năng lượng</th>
                            <th data-en="Still (%)">Yên (%)</th><th>Burst (s)</th><th data-en="Reason">Lý do</th>
                            <th data-en="Final decision">Kết quả cuối</th>
                            <th data-en="Actual action">Thực tế</th>
                        </tr>
                    </thead>
                    <tbody id="fall-log-tbody"></tbody>
                </table>
            </div>
        </section>
    `;
    main.insertBefore(panel, main.querySelector('footer'));
    translateLabels(panel);
    window.addEventListener('csi-language', () => {
        button.textContent = ui('Log kiểm thử', 'Test log');
        if (logVisible) document.getElementById('page-title').textContent = button.textContent;
        panel.querySelectorAll('[data-gt]').forEach(el => { el.textContent = gtLabel(el.dataset.gt); });
        renderAll();
    });

    // ------------------------------------------------------------------------
    // 3. Action Press & Export Controls
    // ------------------------------------------------------------------------
    function finalizeUnloggedTrials() {
        const now = Date.now();
        const cur = getCurrentLinkSnapshot();
        let changed = false;
        for (let i = 0; i < state.trials.length; i++) {
            const tr = state.trials[i];
            if (tr.logged) continue;
            // Allow the full action window plus confirmation time and polling latency.
            if (now - tr.pressWallMs > TRIAL_WINDOW_MS + 11500) {
                tr.logged = true;
                changed = true;
                state.logs.unshift({
                    wall_ms: now,
                    model_alarm: false,
                    model_score_str: cur ? fmtScore(cur.score, cur.logit) : '—',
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
        finalizeUnloggedTrials();
        const cur = getCurrentLinkSnapshot();
        const sessionSec = cur ? Math.max(0, (cur.t || 0) - (cur.t0 || 0)) : 0;
        state.trials.push({
            id: Date.now() + '_' + Math.random().toString(36).slice(2, 6),
            type,
            pressWallMs: Date.now(),
            session: lastTrace?.session_id || '',
            pressSessionSec: sessionSec,
            modelHit: false,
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
        state = { trials: [], outside: { model: 0, final: 0 }, logs: [] };
        saveState();
        updatePressUI();
        renderCountTable();
        renderLogTable();
    };

    document.getElementById('fl-btn-export').onclick = () => {
        const header = currentLang === 'en'
            ? ['Time','TX','Version','Model','Model_score','Energy_dB','Energy_gate','Still_pct','Burst_s','Reason','Final_decision','Actual_action']
            : ['Luc','TX','Phien_ban','Model','Diem_Model','Nang_luong_dB','Loc_nang_luong','Yen_pct','Burst_s','Ly_do','Ket_qua_cuoi','Thuc_te'];
        const rows = state.logs.map(item => [
            fmtTime(item.wall_ms),
            item.mac || '', profileLabel(item.profile),
            item.model_alarm ? ui('Nghi nga', 'Suspected fall') : ui('Khong phai nga', 'No fall'),
            item.model_score_str || '',
            Number.isFinite(item.energy_db) ? item.energy_db : '',
            energyResult(item),
            Number.isFinite(item.still_share) ? item.still_share * 100 : '', item.burst_s ?? '', reasonLabel(item),
            item.final_alarm ? ui('Bao nga', 'Fall alert') : (item.blocked ? ui('Khong bao nga (Bi chan)', 'Blocked') : ui('Khong bao nga', 'No alert')),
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
                ? `${ui('Lần bấm cuối:', 'Last action:')} ${gtLabel(last.type)}, ${ui('giây ', 'at ')}${last.pressSessionSec.toFixed(1)}${ui("", " s")}`
                : ui('Chưa bấm động tác nào', 'No action recorded');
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

        button.textContent = ui('Log kiểm thử', 'Test log');
        document.getElementById('page-title').textContent = ui('Log kiểm thử', 'Test log');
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
        const logit = true;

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
            const last = snap.last || {};
            const score = snap.pending_score ?? last.score ?? null;
            const modelAlarm = Boolean(snap.pending || last.model_hit || last.alarm);
            const finalAlarm = Boolean(last.alarm);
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
                finalAlarm,
                pending: lastTrace.running && snap.pending, gate: snap.energy_gate,
                energyThreshold: snap.energy_threshold_db,
                energyRadius: snap.energy_radius_s,
                lastEvent: snap.energy_events?.at(-1),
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
            if (spanEl) spanEl.textContent = ui('Đang tích lũy dữ liệu…', 'Collecting data…');
            ctx.fillStyle = '#64748B';
            ctx.font = '11px "Inter", sans-serif';
            ctx.textAlign = 'center';
            ctx.fillText(ui('Chờ dữ liệu chuyển động…', 'Waiting for motion data…'), w / 2, h / 2 - 4);
            ctx.restore();
            return;
        }

        const tEnd = rows[rows.length - 1][0];
        const tStart = tEnd - 30.0;
        const actualSpan = Math.min(30.0, Math.max(0, tEnd - Math.max(tStart, rows[0][0])));
        if (spanEl) {
            spanEl.textContent = `${ui('Đang vẽ', 'Showing')} ${actualSpan.toFixed(1)}/30.0 ${ui('giây', 'seconds')}`;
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
            ctx.fillText(rel === 0 ? ui('Hiện tại', 'Now') : `${rel}s`, x, padT + ph + 3);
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
            stEl.textContent = lastPollError ? ui('Mất kết nối', 'Disconnected') : (cur?.running ? ui('Đang nhận tín hiệu', 'Receiving signal') : ui('Đã dừng', 'Stopped'));
            stEl.className = 'fl-status-txt' + (!lastPollError && cur?.running ? ' live' : '');
        }
        if (metaEl) {
            const sec = cur ? Math.max(0, cur.t - cur.t0).toFixed(0) : '0';
            metaEl.textContent = cur
                ? `${cur.mac} · ${cur.rateHz ? cur.rateHz.toFixed(0) + ui(' gói/giây', ' packets/s') : '—'} · ${ui('phiên', 'session')} ${sec} ${ui('giây', 'seconds')}`
                : '—';
        }

        const cModel = document.getElementById('fl-card-model');
        const cFinal = document.getElementById('fl-card-final');
        if (!cModel || !cFinal) return;

        if (!cur || lastPollError) {
            cModel.className = 'fl-hero-card';
            cFinal.className = 'fl-hero-card';
            document.getElementById('fl-live-model').textContent = '—';
            document.getElementById('fl-live-final').textContent = '—';
            document.getElementById('fl-live-final-meta').textContent = '—';
            return;
        }

        cModel.className = 'fl-hero-card ' + (cur.modelAlarm ? 'is-fall' : '');
        document.getElementById('fl-live-model').textContent = cur.modelAlarm ? ui('Nghi ngã', 'Suspected fall') : cur.score == null ? ui('Chờ đỉnh', 'Waiting for peak') : ui('Không phải ngã', 'No fall');
        document.getElementById('fl-live-model-meta').textContent =
            `${ui('Ngưỡng', 'Threshold')} ${fmtScore(cur.tau, cur.logit)} · ${ui('điểm gần nhất', 'latest score')} ${fmtScore(cur.score, cur.logit)}`;

        cFinal.className = 'fl-hero-card ' + (cur.finalAlarm ? 'is-fall' : '');
        document.getElementById('fl-live-final').textContent = cur.finalAlarm ? ui('Báo ngã', 'Fall alert') : cur.pending ? ui('Chờ xác nhận (10 s)', 'Awaiting confirmation (10 s)') : ui('Không báo ngã', 'No alert');
        const meta = document.getElementById('fl-live-final-meta');
        if (Number.isFinite(cur.energyThreshold)) {
            const ev = cur.lastEvent;
            const value = ev ? fmtEnergy({ ...ev, energy_threshold_db: cur.energyThreshold }) : '—';
            meta.textContent = `Energy Gate ${cur.gate ? ui('bật', 'on') : ui('tắt', 'off')} · ≥ ${cur.energyThreshold} dB (±${cur.energyRadius} s)` +
                (ev ? ` · ${ui('Lần nghi ngã gần nhất:', 'Last suspected fall:')} ${value} dB · ${energyResult(ev)}` : '');
        } else {
            meta.textContent = ui('Theo cảnh báo của bộ phát hiện ngã', 'Based on the fall detector alert');
        }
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
                    <td>${a.expectFall ? ui('báo', 'Alert') : ui('không báo', 'No alert')}</td>
                    <td class="mono">${sum(list, 'modelHit')}/${list.length}</td>
                    <td class="mono">${sum(list, 'finalHit')}/${list.length}</td>
                </tr>
            `;
        }).join('');

        tbody.innerHTML = rowsHtml + `
            <tr>
                <td><strong>${ui('Báo ngoài các lần bấm', 'Alerts outside trials')}</strong></td>
                <td>${ui('không báo', 'No alert')}</td>
                <td class="mono">${state.outside.model}</td>
                <td class="mono">${state.outside.final}</td>
            </tr>
        `;
    }

    function renderLogTable() {
        const tbody = document.getElementById('fall-log-tbody');
        if (!tbody) return;
        if (!state.logs.length) {
            tbody.innerHTML = ui('<tr><td colspan="12" style="text-align:center;color:#64748B;padding:20px">Chưa có dữ liệu chuyển động.</td></tr>', '<tr><td colspan="12" style="text-align:center;color:#64748B;padding:20px">No motion data yet.</td></tr>');
            return;
        }
        tbody.innerHTML = state.logs.map(item => `
            <tr>
                <td class="mono">${fmtTime(item.wall_ms)}</td>
                <td class="mono">${/^[0-9A-F:]{17}$/.test(item.mac) ? item.mac : '—'}</td>
                <td>${profileLabel(item.profile)}</td>
                <td class="${item.model_alarm ? 'fl-txt-fall' : 'fl-txt-muted'}">${item.model_alarm ? ui('Nghi ngã', 'Suspected fall') : ui('Không phải ngã', 'No fall')}</td>
                <td class="mono">${item.model_score_str || '—'}</td>
                <td class="mono">${fmtEnergy(item)}</td>
                <td class="${item.energy_gate && item.energy_pass === false ? 'fl-txt-warn' : ''}">${energyResult(item)}</td>
                <td>${Number.isFinite(item.still_share) ? (100 * item.still_share).toFixed(1) : '—'}</td>
                <td>${Number.isFinite(item.burst_s) ? item.burst_s.toFixed(1) : '—'}</td>
                <td>${reasonLabel(item)}</td>
                <td class="${item.final_alarm ? 'fl-txt-fall' : (item.blocked ? 'fl-txt-warn' : 'fl-txt-muted')}">${item.final_alarm ? ui('Báo ngã', 'Fall alert') : (item.blocked ? ui('Không (Bị chặn)', 'Blocked') : ui('Không báo ngã', 'No alert'))}</td>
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

    function attributeHit(kind, act) {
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
            const tr = await fetchJson(traceUrl);
            lastTrace = tr;
            lastPollError = false;
            forceBackfill = false;
            ingestTraceMotion(tr);

            const sid = tr.session_id || '';
        const logit = true;
            const links = Array.isArray(tr.links) ? tr.links : [];

            // Trace snapshots repeat recent alarms. Seed once without logging past events.
            for (const link of links) {
                const mac = (link.mac || '').toUpperCase();
                const alarms = link.snapshot?.energy_events ?? link.snapshot?.alarms;
                if (!Array.isArray(alarms)) continue;
                for (const alarm of alarms) {
                    const key = `${sid}:${mac}:${alarm.wall_ms}:${alarm.peak_t ?? alarm.t}`;
                    if (seenAlarms.has(key)) continue;
                    seenAlarms.add(key);
                    if (!seededEvents || !tr.running) continue;

                    // Convert peak age using this TX's clock, independent of router wall-clock offset.
                    const peakMs = Date.now() - 1000 * (link.snapshot.t - alarm.peak_t);
                    const act = [...state.trials].reverse().find(trial => trial.session === sid &&
                        peakMs >= trial.pressWallMs && peakMs - trial.pressWallMs <= TRIAL_WINDOW_MS);
                    attributeHit('model', act);
                    const accepted = alarm.alarm ?? true;
                    if (accepted) attributeHit('final', act);
                    if (act) act.logged = true;
                    state.logs.unshift({
                        wall_ms: alarm.wall_ms || Date.now(),
                        model_alarm: true,
                        mac, profile: tr.active_model, energy_gate: alarm.energy_gate,
                        still_share: alarm.still_share, burst_s: alarm.burst_s,
                        model_score_str: fmtScore(alarm.score, logit),
                        energy_db: alarm.energy_db,
                        energy_threshold_db: link.snapshot.energy_threshold_db,
                        energy_pass: alarm.energy_pass,
                        reason: alarm.reason,
                        blocked: !accepted,
                        final_alarm: accepted,
                        actual: act ? act.type : ''
                    });
                }
            }
            seededEvents = true;

            finalizeUnloggedTrials();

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
