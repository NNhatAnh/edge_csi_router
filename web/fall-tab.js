(() => {
    const nav = document.querySelector('nav.tabs');
    const main = document.querySelector('main.main-content');
    if (!nav || !main || document.getElementById('fall-detection-panel')) return;
    const button = document.createElement('button');
    button.className = 'tab-btn';
    button.dataset.view = 'fall_detection';
    button.textContent = 'Phát hiện ngã';
    nav.appendChild(button);
    const panel = document.createElement('section');
    panel.id = 'fall-detection-panel';
    panel.className = 'panel';
    panel.hidden = true;
    panel.style.cssText = 'padding:0;overflow:hidden';
    const frame = document.createElement('iframe');
    frame.title = 'Kiểm thử phát hiện ngã';
    frame.style.cssText = 'display:block;width:100%;height:calc(100vh - 150px);min-height:600px;border:0;background:#070b13';
    panel.appendChild(frame);
    main.insertBefore(panel, main.querySelector('footer'));
    const service = new URL('/', location.href);
    service.port = '5245';
    window.addEventListener('message', async event => {
        if (event.source !== frame.contentWindow || event.origin !== service.origin || !fallVisible) return;
        if (event.data === 'fall-config') {
            await setView('overview');
            document.getElementById('cfr-panel')?.scrollIntoView({behavior:'smooth'});
        } else if (event.data === 'fall-doppler') {
            try {
                const get = path => fetch(path, {cache:'no-store',signal:AbortSignal.timeout(2500)}).then(r=>r.json());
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
        button.textContent = english ? 'Fall detection' : 'Phát hiện ngã';
        document.getElementById('page-title').textContent = button.textContent;
        document.querySelectorAll('.tab-btn').forEach(tab => {
            tab.classList.toggle('active', tab === button);
        });
        if (!frame.getAttribute('src')) {
            const url = new URL(window.location.href);
            url.port = '5245';
            url.pathname = '/';
            url.search = '';
            url.hash = '';
            frame.src = url.href;
        } else frame.contentWindow.postMessage('fall-show',service.origin);
    };
    button.addEventListener('click', () => setView('fall_detection'));
})();
