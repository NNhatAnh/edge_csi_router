(() => {
    const nav = document.querySelector('nav.tabs');
    const main = document.querySelector('main.main-content');
    if (!nav || !main || document.getElementById('shadow-monitor-panel')) return;

    const button = document.createElement('button');
    button.className = 'tab-btn';
    button.dataset.view = 'shadow_monitor';
    button.textContent = 'Phủ bóng';
    nav.appendChild(button);

    const panel = document.createElement('section');
    panel.id = 'shadow-monitor-panel';
    panel.className = 'panel';
    panel.hidden = true;
    panel.style.cssText = 'padding:0;overflow:hidden';

    const frame = document.createElement('iframe');
    frame.title = 'Quan sát Phủ bóng (Shadow Filter)';
    frame.style.cssText = 'display:block;width:100%;height:calc(100vh - 150px);min-height:600px;border:0;background:#070b13';
    panel.appendChild(frame);
    main.insertBefore(panel, main.querySelector('footer'));

    const service = new URL('/', location.href);
    service.port = '5245';

    window.addEventListener('message', async event => {
        if (event.source !== frame.contentWindow || event.origin !== service.origin || !shadowVisible) return;
        if (event.data === 'shadow-config') {
            await setView('overview');
            document.getElementById('cfr-panel')?.scrollIntoView({ behavior: 'smooth' });
        } else if (event.data === 'shadow-fall') {
            await setView('fall_detection');
        }
    });

    const originalSetView = setView;
    let savedVisibility = [];
    let shadowVisible = false;
    let navigation = 0;

    setView = async function (view) {
        const request = ++navigation;
        if (shadowVisible) {
            for (const [element, hidden, display] of savedVisibility) {
                element.hidden = hidden;
                element.style.display = display;
            }
            frame.contentWindow?.postMessage('shadow-hide', service.origin);
            panel.hidden = true;
            shadowVisible = false;
        }
        if (view !== 'shadow_monitor') return originalSetView(view);
        await originalSetView('overview');
        if (request !== navigation) return;

        activeView = 'shadow_monitor';
        savedVisibility = Array.from(main.children)
            .filter(element => element !== panel && !element.matches('header'))
            .map(element => [element, element.hidden, element.style.display]);
        for (const [element] of savedVisibility) {
            element.hidden = true;
            element.style.display = 'none';
        }
        panel.hidden = false;
        shadowVisible = true;

        const english = typeof currentLang !== 'undefined' && currentLang === 'en';
        button.textContent = english ? 'Shadow Filter' : 'Phủ bóng';
        document.getElementById('page-title').textContent = button.textContent;
        document.querySelectorAll('.tab-btn').forEach(tab => {
            tab.classList.toggle('active', tab === button);
        });

        if (!frame.getAttribute('src')) {
            const url = new URL(window.location.href);
            url.port = '5245';
            url.pathname = '/shadow.html';
            url.search = '';
            url.hash = '';
            frame.src = url.href;
        } else {
            frame.contentWindow?.postMessage('shadow-show', service.origin);
        }
    };

    button.addEventListener('click', () => {
        setView('shadow_monitor');
    });
})();
