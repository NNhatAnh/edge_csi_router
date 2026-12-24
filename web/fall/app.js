'use strict';
const $=id=>document.getElementById(id), main=document.querySelector('main');
const host=new URL('/',location.href);
host.port='5243';
$('config').href=host.href;
function send(type){if(parent!==window) parent.postMessage(type,host.origin)}
$('config').onclick=e=>{if(parent!==window){e.preventDefault();send('fall-config')}};
let tracks=[], names={}, key='', activeModel='', running=false, frozen=false, focus=-1, cursor=null, origin=0, offline=false;
const clock=t=>Math.max(0,t-origin).toFixed(1)+' s';
const isLogitModel=s=>s?.score_unit==='logit'||activeModel==='v121';
const fmtScore=(v,logit)=>v==null?'—':(logit?v.toFixed(2):(v*100).toFixed(1)+'%');
const end=()=>Math.max(origin,...tracks.map(a=>a.snap.t));
const near=(rows,t)=>rows.reduce((best,p)=>!best||Math.abs(p[0]-t)<Math.abs(best[0]-t)?p:best,null);
function append(rows,points,t){
    for(const p of points) if(!rows.length||p[0]>rows.at(-1)[0]) rows.push(p);
    return rows.filter(p=>p[0]>=t-60);
}
function create(links){
    focus=-1; cursor=null; frozen=false;
    main.replaceChildren(); $('views').replaceChildren();
    for(let i=-1;i<links.length;i++){
        const btn=document.createElement('button');
        btn.textContent=i<0?'So sánh':'TX '+(i+1);
        btn.onclick=()=>{focus=i;render()};
        $('views').append(btn);
    }
    tracks=links.map(({mac,snapshot},i)=>{
        const el=document.querySelector('template').content.firstElementChild.cloneNode(true);
        const color=i?'#49e1bd':'#58bcff';
        el.style.setProperty('--tx',color);
        el.querySelector('b').textContent='TX '+(i+1);
        main.append(el);
        for(const c of el.querySelectorAll('canvas')) c.onclick=e=>{
            const ratio=Math.max(0,Math.min(1,(e.offsetX-39)/(c.clientWidth-51)));
            inspect(c.start+ratio*Number($('span').value));
        };
        return {el,mac:mac.toLowerCase(),color,snap:snapshot,rms:[],pred:[],heat:[],updated:0};
    });
}
function inspect(t){frozen=true;cursor=Math.min(end(),Math.max(origin,t));render()}
$('seek').oninput=e=>inspect(origin+Number(e.target.value));
$('latest').onclick=()=>{cursor=null;frozen=false;render()};
$('pause').onclick=()=>frozen?$('latest').click():inspect(end());
$('span').onchange=()=>render();
window.onresize=()=>render();
function plot(c,rows,start,span,max,color,threshold,minVal=0,logit=false){
    const w=c.clientWidth,h=c.clientHeight;
    if(w<60)return;
    const scale=window.devicePixelRatio||1;
    c.width=w*scale;c.height=h*scale;c.start=start;
    const g=c.getContext('2d');g.scale(scale,scale);
    const heat=c.className==='heat', score=c.className==='score';
    const range=Math.max(1e-6,max-minVal);
    const x=t=>39+(t-start)*(w-51)/span, y=v=>h-23-(v-minVal)/range*(h-36);
    g.font='11px Segoe UI';g.fillStyle='#a7bad0';
    for(let j=0;j<=4;j++){
        const t=start+span*j/4;
        g.textAlign=j===4?'right':'center';g.fillText(clock(t),x(t),h-6);
        g.fillRect(x(t),12,.25,h-35);
    }
    for(let j=0;j<=2;j++){
        const v=minVal+range*j/2;
        g.textAlign='right';g.fillText(heat?Math.round(rows[0][2][Math.round((rows[0][2].length-1)*j/2)]):score?(logit?v.toFixed(1):Math.round(v*100)+'%'):v.toFixed(2),34,y(v)+3);
        g.fillRect(39,y(v),w-51,.3);
    }
    g.save();g.beginPath();g.rect(39,6,w-50,h-27);g.clip();
    if(score){
        g.strokeStyle='#ffbb61';g.setLineDash([5,4]);g.beginPath();g.moveTo(39,y(threshold));g.lineTo(w,y(threshold));g.stroke();g.setLineDash([]);
    }
    let prev=null;
    for(const row of rows){
        const [t,v,s,flags]=row;
        if(t<start||t>start+span)continue;
        if(heat){
            for(let j=0;j<v.length;j++){
                const u=Math.max(0,Math.min(1,v[j]/30));
                g.fillStyle='hsl('+(220-170*u)+' 85% '+(10+58*u)+'%)';
                g.fillRect(x(t),y((j+1)/v.length),Math.ceil((w-51)*.08/span),Math.ceil((h-36)/v.length));
            }
        }else if(score){
            if(flags&4){g.fillStyle='#ff6176';g.fillText('▲',x(t)+5,16)}
            if(Number.isFinite(s)){
                // Predictions normally arrive every 0.5 s. Leave missing windows blank.
                if(prev && t-prev[0]<=.75){
                    g.strokeStyle=color;g.lineWidth=2;
                    g.beginPath();g.moveTo(x(prev[0]),y(prev[2]));g.lineTo(x(t),y(s));g.stroke();
                }
                g.fillStyle=color;g.beginPath();g.arc(x(t),y(s),span>10?1.8:3,0,Math.PI*2);g.fill();
                prev=row;
            }else{
                prev=null;
                g.textAlign='center';
                g.fillStyle=flags&2?'#a7bad0':'#ffc36e';
                g.fillText(flags&2?'×':'–',x(t),y(minVal)-3);
            }
        }else{
            if(prev&&t-prev[0]<.1){g.strokeStyle=color;g.lineWidth=1.5;g.beginPath();g.moveTo(x(prev[0]),y(prev[1]));g.lineTo(x(t),y(v));g.stroke()}
            prev=row;
        }
    }
    if(cursor!=null){g.fillStyle='#fff';g.fillRect(x(cursor)-1,6,1.5,h-28)}
    g.restore();
}
function render(){
    const t=end(), span=Number($('span').value), mark=cursor??t;
    const start=Math.max(origin,Math.min(t-span,mark-span/2));
    $('status').textContent=offline?'Mất kết nối · dữ liệu cũ':running?(frozen?'Đang xem lại · vẫn thu CSI':'● Đang thu'):'Đã dừng · phiên gần nhất';
    $('status').className=running&&!offline&&!frozen?'live':'';
    $('pause').hidden=!running;$('pause').textContent=frozen?'Xem trực tiếp':'Tạm dừng xem';
    $('latest').disabled=!frozen;
    $('seek').max=Math.max(0,t-origin);$('seek').min=Math.max(0,t-origin-60);$('seek').value=mark-origin;
    $('left').textContent=clock(mark);$('right').textContent=clock(t);
    [...$('views').children].forEach((b,i)=>b.setAttribute('aria-pressed',i-1===focus));
    if(!tracks.length){main.textContent='Chọn TX và bắt đầu thu CSI ở tab Wi-Fi Sensing.';return}
    let peak=.1;
    for(const a of (focus<0?tracks:[tracks[focus]]))for(const [time,v] of a.rms)if(time>=start&&time<=start+span)peak=Math.max(peak,v);
    for(const [i,a] of tracks.entries()){
        const {el,snap:s,mac,color}=a, q=sel=>el.querySelector(sel);
        el.hidden=focus>=0&&focus!==i;if(el.hidden)continue;
        const p=near(a.pred,mark), r=near(a.rms,mark), alarms=s.alarms||[];
        const stale=running&&Date.now()-a.updated>3000;
        const alarm=!frozen&&running&&!offline&&!stale&&s.t-alarms.at(-1)?.t<3;
        el.classList.toggle('alarm',!!alarm);
        q('h2').textContent=names[mac]||'…'+mac.slice(-8).toUpperCase();
        q('.meta').textContent=mac.toUpperCase()+' · '+s.rate_hz+' Hz · '+s.stats.packets.toLocaleString('vi')+' gói';
        q('.head strong').textContent=offline?'Mất kết nối':alarm?'CẢNH BÁO NGÃ':frozen?'Xem lại':stale?'Chờ CSI':!running?'Xem lại':!s.last?.valid?'Chờ cửa sổ':s.last.gated?'Yên tĩnh':'Đang đánh giá';
        const outputs=el.querySelectorAll('output');
        outputs[0].textContent=r&&Math.abs(r[0]-mark)<(cursor == null ? 0.6 : 0.15)?r[1].toFixed(3)+' dB':'—';
        const logit=isLogitModel(s);
        let label='Chưa có điểm';
        if(p&&Math.abs(p[0]-mark)<(logit?3.0:.9)){
            if(Number.isFinite(p[2]))label=logit?(fmtScore(p[2],true)+' (ngưỡng '+s.tau.toFixed(2)+')'):(fmtScore(p[2],false)+' · '+p[4]+'/3 phiếu');
            else if(p[3]&2)label='Doppler thấp · bỏ qua';
            else if(s.last?.reason==='min_packets'&&Math.abs(s.last.t_end-p[0])<.01)
                label='Thiếu gói · '+s.last.packets+'/200 trong 5 giây';
            else label=logit?'Chưa đủ dữ liệu':'Cửa sổ không hợp lệ';
        }
        outputs[1].textContent=label;
        plot(q('.signal'),a.rms,start,span,Math.ceil(peak*10)/10,color);
        if(logit){
            let lo=-2,hi=3;
            for(const row of a.pred)if(Number.isFinite(row[2])){lo=Math.min(lo,Math.floor(row[2]));hi=Math.max(hi,Math.ceil(row[2]+0.5))}
            plot(q('.score'),a.pred,start,span,hi,color,s.tau,lo,true);
        }else{
            plot(q('.score'),a.pred,start,span,1,color,s.tau,0,false);
        }
        q('section').hidden=!a.heat.length;
        if(a.heat.length)plot(q('.heat'),a.heat,start,span,1,color);
        q('.stats').innerHTML=['Cửa sổ hợp lệ','Suy luận','Cảnh báo'].map((label,j)=>'<div>'+label+'<b>'+Number([s.stats.valid_windows,s.stats.inferences,s.stats.alarms][j])+'</b></div>').join('');
        q('summary').textContent='Lịch sử cảnh báo · '+alarms.length;
        q('.events').textContent=alarms.slice().reverse().map(b=>clock(b.t)+' · '+fmtScore(b.score,logit)).join('  |  ')||'Chưa có cảnh báo';
    }
}
window.onmessage=e=>{
    if(e.origin!==host.origin||e.source!==parent)return;
    if(e.data==='fall-hide'){hiddenTab=true;return}
    if(e.data==='fall-show'){hiddenTab=false;render();return}
    if(!running||frozen||e.data?.sid!==key)return;
    for(const a of tracks){
        const m=e.data.dop?.devices?.[a.mac];if(!m?.ready||!m.freqs_hz?.length)continue;
        const base=a.base??=(e.data.dop.origin_us/1e6||a.snap.t-m.end_t);
        a.heat=append(a.heat,m.doppler_t.map((t,i)=>[base+t,m.doppler_db[i],m.freqs_hz]),a.snap.t);
    }
};
let hiddenTab=false, gateRequest=0, modelSwitching=false;
const switches=['doppler','coherence'];
function applyModelState(state){
    if(!state)return;
    const mid=state.active_model||state.model_id||'';
    if(mid)activeModel=mid;
    const name=state.model||(mid==='v121'?'Fall 1.2.1':'DeFallNet V1.0');
    $('modelTitle').textContent=name;
    document.title='Phát hiện ngã · '+name;
    if(typeof state.tau==='number'){
        $('threshKey').textContent=isLogitModel(state)?('┄ Ngưỡng '+state.tau.toFixed(2)):('┄ Ngưỡng '+Math.round(state.tau*100)+'%');
    }
    const sel=$('modelSelect');
    if(Array.isArray(state.available_models)&&state.available_models.length){
        sel.replaceChildren();
        for(const m of state.available_models){
            const opt=document.createElement('option');
            opt.value=m.id;
            opt.textContent=m.label||m.name;
            opt.disabled=!m.ready;
            sel.append(opt);
        }
        sel.disabled=modelSwitching;
        if(mid)sel.value=mid;
    }
    $('footerNote').textContent=mid==='v121'
        ?'Đang chạy Fall 1.2.1 (2.4 GHz BW20 · ngưỡng logit 1.31 · đầu vào shared_100hz_).'
        :'Đang chạy DeFallNet V1.0 (5 GHz / 80 MHz · ngưỡng 40% · đầu vào 2.4 GHz / 20 MHz chỉ thử nghiệm).';
}
async function switchModel(val){
    modelSwitching=true;
    $('modelSelect').disabled=true;
    $('gateStatus').textContent='Đang chuyển sang '+(val==='v121'?'Fall 1.2.1':'DeFallNet V1.0')+'…';
    try{
        const res=await fetch('/api/fall/model',{method:'POST',headers:{'X-Fall-Control':'1'},
            body:'model='+encodeURIComponent(val),cache:'no-store',signal:AbortSignal.timeout(4000)});
        if(!res.ok)throw Error();
        const state=await res.json();
        key='';
        tracks=[];
        applyModelState(state);
        await syncGates();
    }catch{
        $('gateStatus').textContent='Chưa chuyển được model. Đang thử lại…';
    }finally{
        modelSwitching=false;
        $('modelSelect').disabled=false;
    }
}
$('modelSelect').onchange=e=>switchModel(e.target.value);
async function syncGates(name){
    const request=++gateRequest;
    const controls=switches.map($);
    if(name){
        controls.forEach(b=>b.disabled=true);
        $('gateStatus').textContent='Đang cập nhật…';
    }
    try{
        const options={cache:'no-store',signal:AbortSignal.timeout(3000)};
        if(name)Object.assign(options,{method:'POST',headers:{'X-Fall-Control':'1'},
            body:name+'='+($(name).getAttribute('aria-checked')==='true'?'0':'1')});
        const res=await fetch('/api/fall/gates',options);
        if(!res.ok)throw Error();
        const state=await res.json();
        if(request!==gateRequest)return;
        applyModelState(state);
        const cohOk=state.coherence_supported!==false;
        const dopOk=state.doppler_supported!==false;
        for(const b of controls){
            if(b.id==='coherence'&&!cohOk){
                b.setAttribute('aria-checked','false');
                b.querySelector('span').textContent='Tắt theo 1.2.1';
                b.disabled=true;
                continue;
            }
            if(b.id==='doppler'&&!dopOk){
                b.setAttribute('aria-checked','false');
                b.querySelector('span').textContent='SNR nội bộ';
                b.disabled=true;
                continue;
            }
            const enabled=state[b.id+'_gate'];
            const db=b.id==='doppler'?state.doppler_gate_db:state.gate_coh_db;
            b.setAttribute('aria-checked',String(enabled));
            b.querySelector('span').textContent=enabled?'Bật · '+db.toLocaleString('vi')+' dB':'Tắt';
            b.disabled=false;
        }
        $('gateStatus').textContent=cohOk
            ?'Tất cả TX · Áp dụng từ cửa sổ tiếp theo. Khởi động lại dịch vụ sẽ khôi phục mặc định.'
            :'Đang dùng Fall 1.2.1 (tự phát hiện đỉnh SNR >= 3.0). Đổi model áp dụng ngay không ngắt thu CSI.';
    }catch{
        if(request!==gateRequest)return;
        controls.forEach(b=>b.disabled=true);
        $('gateStatus').textContent='Chưa xác nhận được cấu hình. Đang thử lại…';
    }finally{
        if(request===gateRequest)setTimeout(()=>{if(request===gateRequest)syncGates()},4000);
    }
}
for(const name of switches)$(name).onclick=()=>syncGates(name);
syncGates();
async function poll(){
    try{
        if(document.hidden||hiddenTab)return;
        const res=await fetch('/api/fall/trace',{cache:'no-store',signal:AbortSignal.timeout(4000)});
        if(!res.ok)throw Error();
        const d=await res.json();
        offline=false;running=d.running;
        const modelChanged=Boolean(d.active_model&&d.active_model!==activeModel);
        if(d.available_models||d.active_model)applyModelState(d);
        if(modelChanged||key!==d.session_id||tracks.map(a=>a.mac).join()!==d.links.map(l=>l.mac.toLowerCase()).join()){
            key=d.session_id;create(d.links);
            $('session').textContent='Phiên '+(key||'—');
            fetch('/api/prober').then(r=>r.json()).then(d=>{names=Object.fromEntries(d.clients.map(c=>[c.mac.toLowerCase(),c.hostname||c.ip]));render()}).catch(()=>{});
        }
        if(!frozen){
            const times=d.links.map(l=>l.snapshot.t0).filter(t=>t>0);
            origin=times.length?Math.min(...times):0;
            d.links.forEach(({snapshot:s},i)=>{
                const a=tracks[i];
                if(s.stats.packets&&a.count!==s.stats.packets)a.updated=Date.now();
                a.count=s.stats.packets;a.snap=s;
                a.rms=append(a.rms,s.filtered,s.t);
                a.pred=append(a.pred,s.predictions,s.t);
            });
            if(running)send('fall-doppler');
        }
    }catch{offline=true}
    finally{setTimeout(poll,running?650:2000);if(!hiddenTab)render()}
}
poll();
