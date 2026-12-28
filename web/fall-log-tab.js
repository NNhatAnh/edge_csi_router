(() => {
    const nav = document.querySelector('nav.tabs');
    const main = document.querySelector('main.main-content');
    if (!nav || !main || document.getElementById('fall-log-panel')) return;

    const service = new URL('/', location.href);
    service.port = '5245';

    const LS_GT_KEY = 'edge_csi_ground_truth_v1';
    const LS_LOGS_KEY = 'edge_csi_fall_eval_logs_v1';
    const MAX_LOGS = 200;

    let groundTruth = loadGroundTruth();
    let logs = loadLogs();
    const seenShadowEvents = new Set();
    let seededEvents = false;
    let lastTrace = null;
    let lastShadow = null;
    let lastPollError = false;
    let logVisible = false;

    function loadGroundTruth() {
        try {
            const raw = localStorage.getItem(LS_GT_KEY);
            return raw === 'fall' || raw === 'non_fall' ? raw : '';
        } catch {
            return '';
        }
    }

    function saveGroundTruth(val) {
        groundTruth = val;
        try {
            if (val) localStorage.setItem(LS_GT_KEY, val);
            else localStorage.removeItem(LS_GT_KEY);
        } catch {}
        updateFloatUI();
        renderLiveCards();
    }

    function loadLogs() {
        try {
            const raw = localStorage.getItem(LS_LOGS_KEY);
            const parsed = raw ? JSON.parse(raw) : [];
            return Array.isArray(parsed) ? parsed : [];
        } catch {
            return [];
        }
    }

    function saveLogs() {
        try {
            localStorage.setItem(LS_LOGS_KEY, JSON.stringify(logs.slice(0, MAX_LOGS)));
        } catch {}
    }

    function gtLabel(gt) {
        if (gt === 'fall') return 'Ngã';
        if (gt === 'non_fall') return 'Không ngã';
        return 'Chưa chọn';
    }

    function fmtFallScore(score, logit) {
        if (typeof score !== 'number' || !Number.isFinite(score)) return '—';
        return logit ? score.toFixed(2) : (score * 100).toFixed(1) + '%';
    }

    function fmtTime(ms) {
        return new Date(ms || Date.now()).toLocaleTimeString('vi-VN', { hour12: false });
    }

    function compareResult(finalFall, gt) {
        if (!gt) return { text: 'Chưa gán thực tế', cls: 'muted' };
        const actualFall = gt === 'fall';
        if (finalFall === actualFall) return { text: 'Đúng', cls: 'ok' };
        return finalFall ? { text: 'Báo nhầm (FP)', cls: 'fp' } : { text: 'Bỏ sót (FN)', cls: 'fn' };
    }

    // ------------------------------------------------------------------------
    // 1. Styles (Navy/Slate aligned with radar_ui_sim)
    // ------------------------------------------------------------------------
    const style = document.createElement('style');
    style.textContent = `
        #gt-float-widget {
            position: fixed;
            right: 18px;
            bottom: 18px;
            z-index: 9998;
            display: flex;
            flex-direction: column;
            gap: 7px;
            padding: 10px 12px;
            border-radius: 10px;
            background: rgba(12, 24, 37, 0.96);
            border: 1px solid #294052;
            box-shadow: 0 12px 32px rgba(0, 0, 0, 0.55);
            backdrop-filter: blur(10px);
            font: 12.5px/1.35 "Inter", "Segoe UI", system-ui, sans-serif;
            color: #F1F5F9;
            min-width: 225px;
        }
        #gt-float-widget .gt-head {
            display: flex;
            align-items: center;
            justify-content: space-between;
            gap: 8px;
            font-size: 11px;
            color: #94A3B8;
        }
        #gt-float-widget .gt-pill {
            font-family: "JetBrains Mono", Consolas, monospace;
            font-size: 10.5px;
            font-weight: 700;
            padding: 2px 7px;
            border-radius: 999px;
            border: 1px solid rgba(100, 116, 139, 0.5);
            background: rgba(100, 116, 139, 0.16);
            color: #CBD5E1;
        }
        #gt-float-widget .gt-pill.fall {
            border-color: rgba(239, 68, 68, 0.65);
            background: rgba(239, 68, 68, 0.18);
            color: #FCA5A5;
        }
        #gt-float-widget .gt-pill.non_fall {
            border-color: rgba(34, 211, 238, 0.6);
            background: rgba(34, 211, 238, 0.16);
            color: #67E8F9;
        }
        #gt-float-widget .gt-actions {
            display: grid;
            grid-template-columns: 1fr 1fr;
            gap: 6px;
        }
        #gt-float-widget .gt-btn {
            height: 32px;
            border-radius: 7px;
            border: 1px solid #294052;
            background: #101D2B;
            color: #CBD5E1;
            font-weight: 700;
            font-size: 12px;
            cursor: pointer;
            transition: all 140ms ease;
        }
        #gt-float-widget .gt-btn[data-gt="fall"]:hover,
        #gt-float-widget .gt-btn[data-gt="fall"].active {
            border-color: #EF4444;
            background: rgba(239, 68, 68, 0.24);
            color: #FECACA;
        }
        #gt-float-widget .gt-btn[data-gt="non_fall"]:hover,
        #gt-float-widget .gt-btn[data-gt="non_fall"].active {
            border-color: #22D3EE;
            background: rgba(34, 211, 238, 0.20);
            color: #A5F3FC;
        }
        #gt-float-widget .gt-foot {
            display: flex;
            align-items: center;
            justify-content: space-between;
            gap: 6px;
        }
        #gt-float-widget .gt-snap-btn {
            flex: 1;
            height: 26px;
            border-radius: 6px;
            border: 1px solid rgba(34, 197, 94, 0.45);
            background: rgba(34, 197, 94, 0.14);
            color: #86EFAC;
            font-size: 11px;
            font-weight: 600;
            cursor: pointer;
        }
        #gt-float-widget .gt-snap-btn:hover {
            background: rgba(34, 197, 94, 0.26);
        }
        #gt-float-widget .gt-clear-btn {
            height: 26px;
            padding: 0 8px;
            border-radius: 6px;
            border: 1px solid #294052;
            background: #07111C;
            color: #94A3B8;
            font-size: 11px;
            cursor: pointer;
        }
        #gt-float-widget .gt-clear-btn:hover {
            color: #F1F5F9;
        }

        /* Log Tab Panel */
        #fall-log-panel {
            padding: 14px 16px;
            display: flex;
            flex-direction: column;
            gap: 12px;
            background: #07111C;
            border: 1px solid #294052;
            border-radius: 10px;
            min-height: calc(100vh - 165px);
        }
        .fl-header {
            display: flex;
            align-items: center;
            justify-content: space-between;
            gap: 10px;
            flex-wrap: wrap;
        }
        .fl-header h2 {
            margin: 0;
            font-size: 15px;
            color: #F1F5F9;
        }
        .fl-header-sub {
            font-size: 11.5px;
            color: #94A3B8;
        }
        .fl-toolbar {
            display: flex;
            align-items: center;
            gap: 8px;
            flex-wrap: wrap;
        }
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
        .fl-btn:hover {
            border-color: rgba(34, 211, 238, 0.55);
            color: #F1F5F9;
            background: #142436;
        }
        .fl-btn.primary {
            border-color: rgba(34, 197, 94, 0.45);
            background: rgba(34, 197, 94, 0.14);
            color: #86EFAC;
        }
        .fl-live-grid {
            display: grid;
            grid-template-columns: repeat(4, minmax(0, 1fr));
            gap: 10px;
        }
        .fl-card {
            background: #0C1825;
            border: 1px solid rgba(41, 64, 82, 0.65);
            border-radius: 9px;
            padding: 11px 13px;
            display: flex;
            flex-direction: column;
            gap: 5px;
        }
        .fl-card.is-fall {
            border-color: rgba(239, 68, 68, 0.72);
            background: linear-gradient(160deg, rgba(239, 68, 68, 0.14), #0C1825 65%);
        }
        .fl-card.is-pass {
            border-color: rgba(34, 197, 94, 0.55);
        }
        .fl-card-lbl {
            font-family: "JetBrains Mono", Consolas, monospace;
            font-size: 10px;
            font-weight: 700;
            color: #94A3B8;
            letter-spacing: 0.06em;
            text-transform: uppercase;
        }
        .fl-card-val {
            font-size: 17px;
            font-weight: 750;
            color: #F1F5F9;
        }
        .fl-card.is-fall .fl-card-val { color: #FCA5A5; }
        .fl-card.is-pass .fl-card-val { color: #86EFAC; }
        .fl-card-meta {
            font-family: "JetBrains Mono", Consolas, monospace;
            font-size: 10.5px;
            color: #94A3B8;
        }
        .fl-table-wrap {
            flex: 1;
            min-height: 260px;
            max-height: calc(100vh - 370px);
            overflow: auto;
            background: #0C1825;
            border: 1px solid rgba(41, 64, 82, 0.65);
            border-radius: 9px;
        }
        .fl-table {
            width: 100%;
            border-collapse: collapse;
            font-size: 12px;
        }
        .fl-table th {
            position: sticky;
            top: 0;
            background: #101D2B;
            text-align: left;
            padding: 9px 11px;
            font-family: "JetBrains Mono", Consolas, monospace;
            font-size: 10.5px;
            color: #94A3B8;
            border-bottom: 1px solid #294052;
            white-space: nowrap;
        }
        .fl-table td {
            padding: 8px 11px;
            border-bottom: 1px solid rgba(41, 64, 82, 0.32);
            color: #F1F5F9;
            white-space: nowrap;
        }
        .fl-table tbody tr:hover {
            background: rgba(34, 211, 238, 0.05);
        }
        .fl-badge {
            display: inline-flex;
            align-items: center;
            padding: 2px 8px;
            border-radius: 999px;
            font-size: 11px;
            font-weight: 700;
            border: 1px solid rgba(100, 116, 139, 0.45);
            background: rgba(100, 116, 139, 0.14);
            color: #CBD5E1;
        }
        .fl-badge.fall, .fl-badge.fp {
            border-color: rgba(239, 68, 68, 0.65);
            background: rgba(239, 68, 68, 0.18);
            color: #FCA5A5;
        }
        .fl-badge.ok, .fl-badge.pass {
            border-color: rgba(34, 197, 94, 0.55);
            background: rgba(34, 197, 94, 0.14);
            color: #86EFAC;
        }
        .fl-badge.fn, .fl-badge.blocked {
            border-color: rgba(245, 158, 11, 0.6);
            background: rgba(245, 158, 11, 0.16);
            color: #FCD34D;
        }
        .fl-badge.non_fall {
            border-color: rgba(34, 211, 238, 0.5);
            background: rgba(34, 211, 238, 0.14);
            color: #67E8F9;
        }
        @media (max-width: 960px) {
            .fl-live-grid { grid-template-columns: repeat(2, minmax(0, 1fr)); }
        }
        @media (max-width: 560px) {
            .fl-live-grid { grid-template-columns: 1fr; }
            #gt-float-widget { right: 10px; bottom: 10px; }
        }
    `;
    document.head.appendChild(style);

    // ------------------------------------------------------------------------
    // 2. Sidebar Tab Button & Panel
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
        <div class="fl-header">
            <div>
                <h2>Log đối chiếu Model · Độ phủ bóng · Kết quả cuối &amp; Thực tế</h2>
                <div class="fl-header-sub">Theo dõi trực tiếp quyết định của từng thành phần và đối chiếu với nhãn thực tế (Ngã / Không ngã)</div>
            </div>
            <div class="fl-toolbar">
                <button type="button" class="fl-btn primary" id="fl-btn-snapshot">Ghi 1 dòng trạng thái hiện tại</button>
                <button type="button" class="fl-btn" id="fl-btn-export">Xuất CSV</button>
                <button type="button" class="fl-btn" id="fl-btn-clear">Xóa log</button>
            </div>
        </div>
        <div class="fl-live-grid">
            <article class="fl-card" id="fl-card-model">
                <div class="fl-card-lbl">1. Model báo</div>
                <div class="fl-card-val" id="fl-live-model">—</div>
                <div class="fl-card-meta" id="fl-live-model-meta">Đang chờ dữ liệu...</div>
            </article>
            <article class="fl-card" id="fl-card-shadow">
                <div class="fl-card-lbl">2. Độ phủ bóng báo</div>
                <div class="fl-card-val" id="fl-live-shadow">—</div>
                <div class="fl-card-meta" id="fl-live-shadow-meta">Đang chờ dữ liệu...</div>
            </article>
            <article class="fl-card" id="fl-card-final">
                <div class="fl-card-lbl">3. Kết quả cuối cùng</div>
                <div class="fl-card-val" id="fl-live-final">—</div>
                <div class="fl-card-meta" id="fl-live-final-meta">Đang chờ dữ liệu...</div>
            </article>
            <article class="fl-card" id="fl-card-actual">
                <div class="fl-card-lbl">4. Kết quả thực tế</div>
                <div class="fl-card-val" id="fl-live-actual">Chưa chọn</div>
                <div class="fl-card-meta" id="fl-live-actual-meta">Chọn ở nút góc dưới bên phải</div>
            </article>
        </div>
        <div class="fl-table-wrap">
            <table class="fl-table">
                <thead>
                    <tr>
                        <th>Thời gian</th>
                        <th>TX (MAC)</th>
                        <th>Model báo</th>
                        <th>Độ phủ bóng báo</th>
                        <th>Kết quả cuối cùng</th>
                        <th>Kết quả thực tế</th>
                        <th>Đối chiếu</th>
                    </tr>
                </thead>
                <tbody id="fall-log-tbody"></tbody>
            </table>
        </div>
    `;
    main.insertBefore(panel, main.querySelector('footer'));

    // ------------------------------------------------------------------------
    // 3. Floating Ground-Truth Widget (Bottom-Right)
    // ------------------------------------------------------------------------
    const floatWidget = document.createElement('div');
    floatWidget.id = 'gt-float-widget';
    floatWidget.innerHTML = `
        <div class="gt-head">
            <span>Hành động tiếp theo:</span>
            <span class="gt-pill" id="gt-current-pill">Chưa chọn</span>
        </div>
        <div class="gt-actions">
            <button type="button" class="gt-btn" data-gt="fall">Ngã</button>
            <button type="button" class="gt-btn" data-gt="non_fall">Không ngã</button>
        </div>
        <div class="gt-foot">
            <button type="button" class="gt-snap-btn" id="gt-snap-btn">Chốt kết quả vào Log</button>
            <button type="button" class="gt-clear-btn" id="gt-clear-btn" title="Bỏ chọn thực tế">Bỏ</button>
        </div>
    `;
    document.body.appendChild(floatWidget);

    function updateFloatUI() {
        const pill = document.getElementById('gt-current-pill');
        if (pill) {
            pill.textContent = gtLabel(groundTruth);
            pill.className = 'gt-pill ' + (groundTruth || '');
        }
        floatWidget.querySelectorAll('.gt-btn').forEach(btn => {
            btn.classList.toggle('active', btn.dataset.gt === groundTruth);
        });
    }

    floatWidget.querySelectorAll('.gt-btn').forEach(btn => {
        btn.onclick = () => saveGroundTruth(btn.dataset.gt);
    });
    document.getElementById('gt-clear-btn').onclick = () => saveGroundTruth('');
    document.getElementById('gt-snap-btn').onclick = () => recordManualSnapshot();
    document.getElementById('fl-btn-snapshot').onclick = () => recordManualSnapshot();

    document.getElementById('fl-btn-clear').onclick = () => {
        logs = [];
        saveLogs();
        renderLogTable();
    };

    document.getElementById('fl-btn-export').onclick = () => {
        const header = ['Thoi_gian', 'TX_MAC', 'Model_bao', 'Model_diem', 'Phu_bong_bao', 'Phu_bong_diem', 'Ket_qua_cuoi', 'Thuc_te', 'Doi_chieu'];
        const rows = logs.map(item => [
            fmtTime(item.wall_ms),
            item.mac || '',
            item.model_alarm ? 'Co nga' : 'Khong nga',
            item.model_score_str || '',
            item.shadow_ready ? (item.shadow_pass ? 'Co' : 'Khong') : 'Chua du mau',
            item.shadow_score_str || '',
            item.final_alarm ? 'BAO NGA' : (item.blocked ? 'Khong bao nga (Bi chan)' : 'Khong bao nga'),
            gtLabel(item.actual),
            compareResult(item.final_alarm, item.actual).text
        ]);
        const csv = [header, ...rows].map(r => r.map(v => `"${String(v).replace(/"/g, '""')}"`).join(',')).join('\n');
        const blob = new Blob(['\uFEFF' + csv], { type: 'text/csv;charset=utf-8;' });
        const a = document.createElement('a');
        a.href = URL.createObjectURL(blob);
        a.download = `fall_eval_log_${Date.now()}.csv`;
        a.click();
        URL.revokeObjectURL(a.href);
    };

    // ------------------------------------------------------------------------
    // 4. Tab Switching (chained with fall-tab.js & shadow-tab.js)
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
        renderLiveCards();
        renderLogTable();
    };

    button.addEventListener('click', () => setView('fall_log'));

    // ------------------------------------------------------------------------
    // 5. Data Polling & Evaluation Log Recording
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

    function getCurrentLinkSnapshot() {
        const traceLinks = Array.isArray(lastTrace?.links) ? lastTrace.links : [];
        const shadowLinks = Array.isArray(lastShadow?.links) ? lastShadow.links : [];
        const logit = lastTrace?.active_model === 'v121';
        const shadowGate = Boolean(lastShadow?.shadow_gate);
        const shadowThresh = typeof lastShadow?.threshold === 'number' ? lastShadow.threshold : 0.45;

        // Pick the link with active alarm or highest fall score
        let best = null;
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

            if (!best || (finalAlarm && !best.finalAlarm) || ((score ?? -999) > (best.score ?? -999))) {
                best = {
                    mac,
                    logit,
                    tau: snap.tau,
                    score,
                    modelAlarm,
                    shadowGate,
                    shadowThresh,
                    shadowReady,
                    shadowPass,
                    shadowScore: typeof insp.score === 'number' ? insp.score : null,
                    rssiDrop: typeof insp.rssi_drop_db === 'number' ? insp.rssi_drop_db : null,
                    toneShift: typeof insp.tone_shift === 'number' ? insp.tone_shift : null,
                    blocked,
                    finalAlarm,
                    running: Boolean(lastTrace?.running)
                };
            }
        }
        return best;
    }

    function recordManualSnapshot() {
        const cur = getCurrentLinkSnapshot();
        const entry = {
            wall_ms: Date.now(),
            mac: cur?.mac || '—',
            model_alarm: cur ? cur.modelAlarm : false,
            model_score_str: cur ? fmtFallScore(cur.score, cur.logit) : '—',
            shadow_ready: cur ? cur.shadowReady : false,
            shadow_pass: cur ? cur.shadowPass : false,
            shadow_score_str: cur && cur.shadowScore != null ? cur.shadowScore.toFixed(2) : '—',
            blocked: cur ? cur.blocked : false,
            shadow_gate: cur ? cur.shadowGate : false,
            final_alarm: cur ? cur.finalAlarm : false,
            actual: groundTruth,
            source: 'manual'
        };
        logs.unshift(entry);
        if (logs.length > MAX_LOGS) logs.length = MAX_LOGS;
        saveLogs();
        renderLogTable();
    }

    function renderLiveCards() {
        const cur = getCurrentLinkSnapshot();
        const cModel = document.getElementById('fl-card-model');
        const cShadow = document.getElementById('fl-card-shadow');
        const cFinal = document.getElementById('fl-card-final');
        const cActual = document.getElementById('fl-card-actual');
        if (!cModel || !cShadow || !cFinal || !cActual) return;

        // Actual card
        cActual.className = 'fl-card ' + (groundTruth === 'fall' ? 'is-fall' : groundTruth === 'non_fall' ? 'is-pass' : '');
        document.getElementById('fl-live-actual').textContent = gtLabel(groundTruth);
        document.getElementById('fl-live-actual-meta').textContent = groundTruth
            ? 'Đang gán cho lượt kiểm thử hiện tại'
            : 'Bấm Ngã / Không ngã ở góc dưới bên phải';

        if (!cur || lastPollError) {
            document.getElementById('fl-live-model').textContent = lastPollError ? 'Mất kết nối' : 'Chờ dữ liệu';
            document.getElementById('fl-live-model-meta').textContent = 'Chưa có TX đang thu CSI';
            document.getElementById('fl-live-shadow').textContent = '—';
            document.getElementById('fl-live-shadow-meta').textContent = '—';
            document.getElementById('fl-live-final').textContent = '—';
            document.getElementById('fl-live-final-meta').textContent = '—';
            return;
        }

        cModel.className = 'fl-card ' + (cur.modelAlarm ? 'is-fall' : '');
        document.getElementById('fl-live-model').textContent = cur.modelAlarm ? 'BÁO NGÃ' : 'Không ngã';
        document.getElementById('fl-live-model-meta').textContent =
            `${cur.mac} · Điểm ${fmtFallScore(cur.score, cur.logit)} · Ngưỡng ${fmtFallScore(cur.tau, cur.logit)}`;

        cShadow.className = 'fl-card ' + (cur.shadowReady && cur.shadowPass ? 'is-pass' : '');
        document.getElementById('fl-live-shadow').textContent = !cur.shadowReady
            ? 'Chưa đủ mẫu'
            : (cur.shadowPass ? 'CÓ phủ bóng (Pass)' : 'KHÔNG phủ bóng (Chặn)');
        document.getElementById('fl-live-shadow-meta').textContent =
            `Điểm ${cur.shadowScore != null ? cur.shadowScore.toFixed(2) : '—'} / ${cur.shadowThresh.toFixed(2)} · Cổng Shadow: ${cur.shadowGate ? 'BẬT' : 'TẮT'}`;

        cFinal.className = 'fl-card ' + (cur.finalAlarm ? 'is-fall' : 'is-pass');
        document.getElementById('fl-live-final').textContent = cur.finalAlarm ? 'BÁO NGÃ' : 'Không báo ngã';
        document.getElementById('fl-live-final-meta').textContent = cur.blocked
            ? 'Model báo ngã nhưng bị Độ phủ bóng chặn'
            : (!cur.shadowGate ? 'Đang chạy theo Model (cổng Shadow TẮT)' : 'Kết hợp Model + Độ phủ bóng');
    }

    function renderLogTable() {
        const tbody = document.getElementById('fall-log-tbody');
        if (!tbody) return;
        if (!logs.length) {
            tbody.innerHTML = '<tr><td colspan="7" style="text-align:center;color:#64748B;padding:24px">Chưa có bản ghi log. Chọn Ngã / Không ngã ở góc dưới phải rồi thực hiện hành động hoặc bấm "Ghi 1 dòng trạng thái hiện tại".</td></tr>';
            return;
        }
        tbody.innerHTML = logs.map(item => {
            const cmp = compareResult(item.final_alarm, item.actual);
            const modelBadge = item.model_alarm
                ? `<span class="fl-badge fall">Có ngã (${item.model_score_str})</span>`
                : `<span class="fl-badge">Không ngã (${item.model_score_str})</span>`;
            const shadowBadge = !item.shadow_ready
                ? `<span class="fl-badge">Chưa đủ mẫu</span>`
                : item.shadow_pass
                    ? `<span class="fl-badge pass">Có (${item.shadow_score_str})</span>`
                    : `<span class="fl-badge blocked">Không (${item.shadow_score_str})</span>`;
            const finalBadge = item.final_alarm
                ? `<span class="fl-badge fall">BÁO NGÃ</span>`
                : item.blocked
                    ? `<span class="fl-badge blocked">Không (Shadow chặn)</span>`
                    : `<span class="fl-badge">Không báo ngã</span>`;
            const actualBadge = item.actual
                ? `<span class="fl-badge ${item.actual}">${gtLabel(item.actual)}</span>`
                : `<span class="fl-badge">Chưa chọn</span>`;
            const cmpBadge = `<span class="fl-badge ${cmp.cls}">${cmp.text}</span>`;

            return `
                <tr>
                    <td class="mono">${fmtTime(item.wall_ms)}</td>
                    <td class="mono">${item.mac || '—'}</td>
                    <td>${modelBadge}</td>
                    <td>${shadowBadge}</td>
                    <td>${finalBadge}</td>
                    <td>${actualBadge}</td>
                    <td>${cmpBadge}</td>
                </tr>
            `;
        }).join('');
    }

    async function pollEvaluation() {
        try {
            const [tr, sh] = await Promise.all([
                fetchJson('/api/fall/trace'),
                fetchJson('/api/fall/shadow')
            ]);
            lastTrace = tr;
            lastShadow = sh;
            lastPollError = false;

            const sid = sh.session_id || tr.session_id || '';
            const logit = (sh.active_model || tr.active_model) === 'v121';
            const shadowGate = Boolean(sh.shadow_gate);
            const links = Array.isArray(sh.links) ? sh.links : [];

            let added = false;
            for (const l of links) {
                const mac = (l.mac || '').toUpperCase();
                const evs = Array.isArray(l.events) ? l.events : [];
                for (const ev of evs) {
                    const key = `${sid}:${mac}:${ev.wall_ms}`;
                    if (!seenShadowEvents.has(key)) {
                        seenShadowEvents.add(key);
                        if (seededEvents && sh.running) {
                            const insp = ev.inspect || {};
                            logs.unshift({
                                wall_ms: ev.wall_ms || Date.now(),
                                mac,
                                model_alarm: true,
                                model_score_str: fmtFallScore(ev.fall_score, logit),
                                shadow_ready: Boolean(insp.ready),
                                shadow_pass: Boolean(insp.pass),
                                shadow_score_str: typeof insp.score === 'number' ? insp.score.toFixed(2) : '—',
                                blocked: Boolean(ev.blocked),
                                shadow_gate: shadowGate,
                                final_alarm: !ev.blocked,
                                actual: groundTruth,
                                source: 'event'
                            });
                            added = true;
                        }
                    }
                }
            }
            seededEvents = true;
            if (added) {
                if (logs.length > MAX_LOGS) logs.length = MAX_LOGS;
                saveLogs();
                if (logVisible) renderLogTable();
            }
        } catch {
            lastPollError = true;
        } finally {
            if (logVisible) renderLiveCards();
            setTimeout(pollEvaluation, 1000);
        }
    }

    updateFloatUI();
    renderLiveCards();
    renderLogTable();
    pollEvaluation();
})();
