(() => {
    const nav = document.querySelector('nav.tabs');
    const main = document.querySelector('main.main-content');
    if (!nav || !main || document.getElementById('fall-detection-panel')) return;
    const button = document.createElement('button');
    button.className = 'tab-btn';
    button.dataset.view = 'fall_detection';
    button.textContent = ui('Phát hiện ngã', 'Fall detection');
    nav.appendChild(button);
    const panel = document.createElement('section');
    panel.id = 'fall-detection-panel';
    panel.className = 'panel';
    panel.hidden = true;
    panel.style.cssText = 'padding:0;overflow:hidden';
    const frame = document.createElement('iframe');
    frame.title = ui('Kiểm thử phát hiện ngã', 'Fall detection test');
    frame.style.cssText = 'display:block;width:100%;height:calc(100vh - 150px);min-height:600px;border:0;background:#070b13';
    panel.appendChild(frame);
    main.insertBefore(panel, main.querySelector('footer'));
    const service = new URL('/', location.href);
    service.port = '5245';
    // Existing browser names seed missing entries only. An explicit rename can replace one.
    let aliasSync = Promise.resolve();
    function syncAlias(mac, name, initial) {
        if (!/^([a-f0-9]{2}:){5}[a-f0-9]{2}$/i.test(mac) || typeof name !== 'string') return;
        aliasSync = aliasSync.then(async () => {
            const res = await fetchWithTimeout(service.origin + '/api/blynk/alias', {
                method: 'POST', headers: {'X-Fall-Control': '1'},
                body: new URLSearchParams({mac, name, initial: initial ? '1' : '0'})
            }, 3500);
            if (!res.ok) throw new Error();
        }).catch(() => console.warn(ui('Chưa đồng bộ được tên thiết bị với dịch vụ cảnh báo.', 'Unable to sync device name with the alert service.')));
    }
    window.addEventListener('csi-alias-change', e => syncAlias(e.detail.mac, e.detail.name, false));
    // Keep the fall tab usable even if dashboard assets were cached separately.
    if (typeof deviceAliases !== 'undefined' && deviceAliases) {
        for (const [mac, name] of Object.entries(deviceAliases)) syncAlias(mac, name, true);
    }
    async function fetchWithTimeout(input, options, timeoutMs) {
        if (typeof AbortSignal !== 'undefined' && typeof AbortSignal.timeout === 'function')
            return fetch(input, { ...options, signal: AbortSignal.timeout(timeoutMs) });
        if (typeof AbortController === 'undefined')
            throw new Error('Request timeouts are not supported by this browser');
        const controller = new AbortController();
        const timer = setTimeout(() => controller.abort(), timeoutMs);
        try {
            return await fetch(input, { ...options, signal: controller.signal });
        } finally {
            clearTimeout(timer);
        }
    }
    window.addEventListener('message', async event => {
        if (event.source !== frame.contentWindow || event.origin !== service.origin || !fallVisible) return;
        if (event.data === 'fall-config') {
            await setView('overview');
            document.getElementById('cfr-panel')?.scrollIntoView({behavior:'smooth'});
        } else if (event.data === 'fall-doppler') {
            try {
                const get = path => fetchWithTimeout(path, {cache:'no-store'}, 2500).then(r=>r.json());
                const [cap,dop] = await Promise.all([get('/api/cfr'),get('/api/doppler?all=1&compact=1')]);
                if (cap.running && fallVisible) frame.contentWindow.postMessage({sid:cap.session_id,dop},service.origin);
            } catch { /* CSI and scores remain available without Doppler. */ }
        }
    });
    const originalSetView = setView;
    let savedVisibility = [];
    let fallVisible = false;
    let navigation = 0;
    setView = async function (view) {
        const request = ++navigation;
        if (fallVisible) {
            for (const [element, hidden, display] of savedVisibility) {
                element.hidden = hidden;
                element.style.display = display;
            }
            frame.contentWindow.postMessage('fall-hide',service.origin);
            panel.hidden = true;
            fallVisible = false;
        }
        if (view !== 'fall_detection') return originalSetView(view);
        await originalSetView('overview');
        if (request !== navigation) return;
        activeView = 'fall_detection';
        savedVisibility = Array.from(main.children)
            .filter(element => element !== panel && !element.matches('header'))
            .map(element => [element, element.hidden, element.style.display]);
        for (const [element] of savedVisibility) {
            element.hidden = true;
            element.style.display = 'none';
        }
        panel.hidden = false;
        fallVisible = true;
        const english = currentLang === 'en';
        button.firstChild.nodeValue = english ? 'Fall detection' : 'Phát hiện ngã';
        document.getElementById('page-title').textContent = button.firstChild.nodeValue;
        document.querySelectorAll('.tab-btn').forEach(tab => {
            tab.classList.toggle('active', tab === button);
        });
        if (!frame.getAttribute('src')) {
            const url = new URL(window.location.href);
            url.port = '5245';
            url.pathname = '/';
            url.search = '?lang=' + currentLang;
            url.hash = '';
            frame.src = url.href;
        } else frame.contentWindow.postMessage('fall-show',service.origin);
    };
    button.addEventListener('click', () => {
        badge.hidden = true;
        setView('fall_detection');
    });

    // Global fall alert monitor: runs in parallel while the user is on any tab (e.g. motion detection).
    const badge = document.createElement('span');
    badge.textContent = '!';
    badge.hidden = true;
    badge.style.cssText = 'display:inline-block;margin-left:6px;padding:0 6px;border-radius:999px;background:#ff4d67;color:#fff;font-size:11px;font-weight:700;line-height:16px';
    button.appendChild(badge);

    const toast = document.createElement('div');
    toast.id = 'fall-alert-toast';
    toast.hidden = true;
    toast.setAttribute('role', 'alert');
    toast.style.cssText = 'position:fixed;top:16px;right:16px;z-index:9999;max-width:360px;background:#2b0d14;border:1px solid #ff4d67;color:#fff;padding:12px 14px;border-radius:10px;box-shadow:0 10px 30px rgba(0,0,0,.45);font:13px/1.45 "Segoe UI",system-ui,sans-serif';
    toast.innerHTML = '<div style="display:flex;align-items:center;justify-content:space-between;gap:8px"><strong style="color:#ff7b8e">CẢNH BÁO PHÁT HIỆN NGÃ</strong><button type="button" data-close style="background:none;border:0;color:#ffd0d7;cursor:pointer;font-size:16px;line-height:1">×</button></div><div data-msg style="margin:6px 0 8px"></div><div style="display:flex;gap:8px"><button type="button" data-view style="background:#ff4d67;border:0;color:#fff;padding:5px 10px;border-radius:6px;cursor:pointer;font-weight:600">Mở tab Phát hiện ngã</button></div>';
    document.body.appendChild(toast);
    let lastAlert = null;
    function renderAlert() {
        if (!lastAlert) return;
        const {mac, score, time} = lastAlert;
        toast.querySelector('[data-msg]').textContent =
            `TX ${mac} · ${ui('Điểm', 'Score')} ${score} · ${ui('Lúc', 'Time')} ${time.toLocaleTimeString(ui('vi-VN', 'en-GB'))}`;
    }
    function syncLanguage() {
        const label = ui('Phát hiện ngã', 'Fall detection');
        button.firstChild.nodeValue = label;
        frame.title = ui('Kiểm thử phát hiện ngã', 'Fall detection test');
        if (fallVisible) document.getElementById('page-title').textContent = label;
        toast.querySelector('strong').textContent = ui('CẢNH BÁO PHÁT HIỆN NGÃ', 'FALL ALERT');
        toast.querySelector('[data-view]').textContent = ui('Mở tab Phát hiện ngã', 'Open fall detection');
        toast.querySelector('[data-close]').setAttribute('aria-label', ui('Đóng', 'Close'));
        renderAlert();
        if (frame.hasAttribute('src')) frame.contentWindow.postMessage({lang: currentLang}, service.origin);
    }
    // The notifier keeps running even when the fall iframe has never been opened.
    let languageSync = Promise.resolve();
    function saveNotificationLanguage() {
        const lang = currentLang;
        languageSync = languageSync.then(async () => {
            for (let attempt = 0; attempt < 3 && lang === currentLang; attempt++) {
                try {
                    const res = await fetchWithTimeout(service.origin + '/api/blynk/language', {
                        method: 'POST', headers: {'X-Fall-Control': '1'},
                        body: new URLSearchParams({lang})
                    }, 3500);
                    if (res.ok) return;
                    if (res.status < 500) break;
                } catch { /* The fall service may still be starting. */ }
                if (attempt < 2) await new Promise(resolve => setTimeout(resolve, 1000));
            }
            if (lang === currentLang) console.warn(ui('Chưa lưu được ngôn ngữ Blynk.', 'Could not save the Blynk language.'));
        });
    }
    window.addEventListener('csi-language', () => {
        syncLanguage();
        saveNotificationLanguage();
    });
    frame.addEventListener('load', syncLanguage);
    syncLanguage();
    saveNotificationLanguage();
    let hideTimer = 0;
    toast.querySelector('[data-close]').onclick = () => { toast.hidden = true; };
    toast.querySelector('[data-view]').onclick = () => {
        toast.hidden = true;
        badge.hidden = true;
        setView('fall_detection');
    };

    function beepAlert() {
        try {
            const Ctx = window.AudioContext || window.webkitAudioContext;
            if (!Ctx) return;
            const ctx = new Ctx();
            const osc = ctx.createOscillator();
            const gain = ctx.createGain();
            osc.type = 'sine';
            osc.frequency.value = 880;
            gain.gain.setValueAtTime(0.08, ctx.currentTime);
            gain.gain.exponentialRampToValueAtTime(0.001, ctx.currentTime + 0.35);
            osc.connect(gain);
            gain.connect(ctx.destination);
            osc.start();
            osc.stop(ctx.currentTime + 0.36);
        } catch {}
    }

    window.__fallModelAlarms = new Set();
    const seenAlarms = new Set();
    let seeded = false;
    async function pollFallAlerts() {
        try {
            const res = await fetchWithTimeout(service.origin + '/api/fall/trace', {
                cache: 'no-store'
            }, 2500);
            if (res.ok) {
                const d = await res.json();
                const sid = d.session_id || '';
                const links = Array.isArray(d.links) ? d.links : [];
                const activeAlarms = new Set();
                let newest = null;
                for (const l of links) {
                    const mac = (l.mac || '').toUpperCase();
                    const snap = l.snapshot || {};
                    const logit = snap.score_unit === 'logit';
                    const alarms = Array.isArray(snap.alarms) ? snap.alarms : [];
                    if (d.running && alarms.length && typeof snap.t === 'number') {
                        const lastA = alarms[alarms.length - 1];
                        if (typeof lastA.t === 'number' && (snap.t - lastA.t) >= -1 && (snap.t - lastA.t) < 10) {
                            activeAlarms.add(mac.toLowerCase());
                        }
                    }
                    for (const a of alarms) {
                        const key = `${sid}:${mac}:${a.wall_ms ?? a.t}`;
                        if (!seenAlarms.has(key)) {
                            seenAlarms.add(key);
                            if (seeded && d.running) newest = { mac, a, logit };
                        }
                    }
                }
                window.__fallModelAlarms = activeAlarms;
                seeded = true;
                if (newest) {
                    const scoreStr = newest.logit ? newest.a.score.toFixed(2) : (newest.a.score * 100).toFixed(1) + '%';
                    lastAlert = {mac: newest.mac, score: scoreStr, time: new Date(newest.a.wall_ms || Date.now())};
                    renderAlert();
                    toast.hidden = false;
                    if (!fallVisible) badge.hidden = false;
                    clearTimeout(hideTimer);
                    hideTimer = setTimeout(() => { toast.hidden = true; }, 12000);
                    beepAlert();
                }
            }
        } catch { /* fall service may be starting */ }
        finally {
            setTimeout(pollFallAlerts, 1200);
        }
    }
    pollFallAlerts();
})();
