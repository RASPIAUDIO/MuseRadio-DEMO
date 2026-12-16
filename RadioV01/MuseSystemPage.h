#pragma once

inline constexpr char museSystemPage[] = R"HTML(<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>System | Muse Radio</title>
<style>
:root{color-scheme:dark;font:16px/1.5 system-ui,sans-serif;background:#101722;color:#edf4ff;accent-color:#58baff}
body{max-width:780px;margin:0 auto;padding:24px} h1{margin:0 0 16px} h2{margin:0 0 12px;font-size:1.15rem}
section{padding:18px;margin-bottom:14px;background:#1a2535;border:1px solid #334661;border-radius:12px}
label{display:block;margin:7px 0} button,input{font:inherit} button{padding:6px 12px;border:1px solid #547395;border-radius:6px;color:#edf4ff;background:#263a54;cursor:pointer}
button.primary{color:#092139;background:#79cfff;border-color:#79cfff;font-weight:650} input[type=text]{min-width:0;width:min(22rem,95%);padding:5px}
dl{display:grid;grid-template-columns:max-content 1fr;gap:4px 16px;margin:0} dd{margin:0;overflow-wrap:anywhere} dt,p{color:#b9c9de}
.actions,.bands{display:flex;flex-wrap:wrap;gap:8px;margin-top:12px}.bands label{width:63px;font-size:.85rem}.bands input{width:100%;box-sizing:border-box}
output{display:block;min-height:1.4em;margin:8px 0;color:#a6d9ff;overflow-wrap:anywhere} [hidden]{display:none} .error{color:#ffb6a8}
#radioSettings .quickSlots{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:8px;margin:12px 0}
#radioSettings .slotKey{overflow-wrap:anywhere;text-align:left;padding:10px}
.slotKey b{display:block;color:#89d4ff;font-size:1.2rem}
.slotKey[aria-pressed=true]{outline:2px solid #89d4ff;background:#213e59}
#radioSettings section{padding:14px;background:#111c2c;margin:12px 0 0}
#radioSettings input,#radioSettings select{box-sizing:border-box;width:100%;font:inherit;background:#101722;color:inherit;border:1px solid #547395;border-radius:6px;padding:7px}
#radioSettings .row{display:flex;gap:12px}#radioSettings .row>div{min-width:0;flex:1}
#radioSettings table{width:100%;border-collapse:collapse}#radioSettings td,#radioSettings th{text-align:left;padding:7px 4px;border-bottom:1px solid #334661;overflow-wrap:anywhere}
#radioSettings .actions{display:table-cell;width:64px}#radioSettings .url{font-size:.77rem;word-break:break-all;color:#9eb4c9}
#radioSettings form>button{margin-top:10px}#radioSettings .danger{color:#ffb6a8}#radioSettings summary{cursor:pointer;font-weight:600}
</style>
<header><small>Muse Radio</small><h1>System</h1></header>
<section><h2>Services</h2>
<form id="airplay"><label><input id="apEnabled" type="checkbox"> Enable AirPlay 2</label>
<button class="primary">Save AirPlay settings</button></form>
<form id="sendspin"><label><input id="ssEnabled" type="checkbox"> Enable Sendspin</label>
<label for="name">Sendspin player name</label><input id="name" name="name" type="text" autocomplete="off" required maxlength="63">
<div class="actions"><button class="primary">Save Sendspin settings</button><button type="button" id="token">Show pairing token</button><button type="button" id="forget">Forget pairings</button></div>
<output id="pairing" hidden></output></form>
<p>Restart to apply service changes.</p><button id="restart">Restart radio</button>
<output id="serviceResult" aria-live="polite"></output></section>
<section id="radioSettings"><h2>Radio Settings</h2>
<p>Press 1, 2 or 3 on the radio to play a preset, even during USB playback. Tap CHECK to switch back. Hold CHECK for 5 seconds to open setup.</p>
<p>Select a button below to edit its station.</p>
<output id="presetResult" aria-live="polite"></output><div id="presets"></div>
<button id="reloadPresets" type="button" hidden>Retry</button></section>
<section><h2>Sendspin status</h2><dl><dt>Connection</dt><dd id="connection">Connecting…</dd><dt>Server</dt><dd id="server">—</dd><dt>Pairings</dt><dd id="pairs">—</dd><dt>Stream</dt><dd id="stream">—</dd><dt>Track</dt><dd id="track">—</dd></dl></section>
<section><h2>Audio diagnostics</h2><dl><dt>Source</dt><dd id="source">—</dd><dt>Codec</dt><dd id="codec">—</dd><dt>Input / I²S</dt><dd id="rates">—</dd><dt>Sync</dt><dd id="sync">—</dd><dt>I²S short writes</dt><dd id="shortWrites">—</dd><dt>Buffer events</dt><dd id="buffer">—</dd></dl></section>
<section><h2>Sound</h2><form id="sound"><label><input id="eq" type="checkbox"> Enable 10-band equalizer</label>
<label><input id="loudness" type="checkbox"> Loudness compensation</label><div class="bands" id="bands"></div>
<p>Gain in dB at 44.1 and 48 kHz. Boosts reserve headroom to reduce clipping.</p><div class="actions"><button class="primary">Save sound settings</button><button id="flat" type="button">Reset bands</button></div>
<output id="soundResult" aria-live="polite"></output></form></section>
<script>
const by=id=>document.getElementById(id);
const centers=[31,62,125,250,500,1000,2000,4000,8000,16000];
const bands=centers.map(hz=>{const label=document.createElement('label');label.textContent=hz>=1000?`${hz/1000} kHz`:`${hz} Hz`;const input=document.createElement('input');Object.assign(input,{type:'number',min:'-12',max:'12',step:'1',value:'0',required:true});label.append(input);by('bands').append(label);return input;});
const hz=n=>n?`${n/1000} kHz`:'—';
function value(id,text){by(id).textContent=text??'—';}
function note(id,text,error=false){value(id,text);by(id).classList.toggle('error',error);}
async function request(path,data){const options=data===undefined?{cache:'no-store'}:{method:'POST',headers:{'X-Muse-Settings':'1'},body:new URLSearchParams(data)};const response=await fetch(path,options);if(!response.ok)throw Error(await response.text()||`HTTP ${response.status}`);return response.json();}
let loaded=false;
async function refresh(){try{const d=await request('/api/system'); const s=d.sendspin,a=d.audio;
 if(!loaded){by('apEnabled').checked=d.airplay2_enabled;by('ssEnabled').checked=s.enabled;by('name').value=s.name;by('eq').checked=d.dsp.enabled;by('loudness').checked=d.dsp.loudness;bands.forEach((v,i)=>v.value=d.dsp.bands[i]);loaded=true;}
 value('connection',s.identity_error?'Pairing storage error':s.connected?(s.paired_connection?'Paired and connected':'Connected'):s.running?'Waiting for server':s.enabled?'Starting':'Disabled');
 value('server',s.server||'—');value('pairs',s.pairings??0);value('stream',s.playing?`${s.codec||'—'} · ${hz(s.sample_rate)} · ${s.bit_depth} bit · ${s.channels} channels`:'Idle');
 value('track',s.title||'—');value('source',a.source);value('codec',a.codec);value('rates',`${hz(a.input_rate)} / ${hz(a.output_rate)}`);value('sync',a.sync);value('shortWrites',a.short_writes);value('buffer',a.buffer_label?`${a.buffer_label}: ${a.buffer_events}`:'—');
 }catch(e){value('connection','Status unavailable');}}
function action(id,fn,output='serviceResult'){const element=by(id);element.addEventListener(element.tagName==='FORM'?'submit':'click',async event=>{event.preventDefault();try{await fn();}catch(e){note(output,e.message,true);}});}
action('airplay',async()=>{await request('/api/airplay',{enabled:+by('apEnabled').checked});note('serviceResult','Saved. Restart to apply.');});
action('sendspin',async()=>{await request('/api/sendspin',{enabled:+by('ssEnabled').checked,name:by('name').value});note('serviceResult','Saved. Restart to apply.');});
action('token',async()=>{const result=await request('/api/sendspin/token',{});by('pairing').hidden=false;value('pairing',result.token);});
action('forget',async()=>{if(!confirm('Forget all Sendspin pairings when the radio restarts?'))return;await request('/api/sendspin/forget',{});by('pairing').hidden=true;value('pairing','');note('serviceResult','Pairings will be removed on restart.');});
action('restart',async()=>{await request('/api/restart',{});by('pairing').hidden=true;value('pairing','');note('serviceResult','Restarting…');});
action('flat',()=>bands.forEach(b=>b.value=0),'soundResult');
action('sound',async()=>{const d={enabled:+by('eq').checked,loudness:+by('loudness').checked};bands.forEach((b,i)=>d[`b${i}`]=b.value);await request('/api/sound',d);note('soundResult','Sound settings applied.');},'soundResult');
const presets=by('presets');
function selectSlot(n){
  by('slot_pick').value=by('slot_manual').value=n;
  presets.querySelectorAll('.slotKey').forEach(b=>b.setAttribute('aria-pressed',String(b.dataset.slot===String(n))));
}
async function loadPresets(message='',slot=''){
  by('reloadPresets').hidden=true;
  try {
    const reply=await fetch('/system?presets=1',{cache:'no-store'});
    if(!reply.ok)throw Error();
    const doc=new DOMParser().parseFromString(await reply.text(),'text/html');
    if(!doc.querySelector('#catalog')||!doc.querySelector('#slot_pick')||!doc.querySelector('.wide form[action="/radio/defaults"]'))throw Error();
    presets.replaceChildren(...doc.body.children);
    const filter=()=>{
      const q=by('search').value.toLowerCase(),cat=by('cat').value;
      for(const opt of by('catalog').options){
        opt.hidden=!!((cat&&opt.dataset.cat!==cat)||(q&&!opt.text.toLowerCase().includes(q)));
        if(opt.hidden)opt.selected=false;
      }
    };
    by('search').oninput=by('cat').onchange=filter;
    by('catalog').required=true;
    by('radio_name').required=by('radio_url').required=true;
    by('slot_pick').oninput=by('slot_manual').oninput=e=>selectSlot(e.target.value);
    presets.querySelectorAll('.slotKey').forEach(b=>b.onclick=()=>selectSlot(b.dataset.slot));
    const list=presets.querySelector('.panel.wide');
    const details=document.createElement('details');
    details.innerHTML='<summary>All presets</summary>';
    list.replaceWith(details);details.append(list);
    selectSlot(slot||by('slot_pick').value);
    note('presetResult',message);
  }catch(e){note('presetResult','Cannot load radio presets. Try again.',true);by('reloadPresets').hidden=false}
}
by('reloadPresets').onclick=()=>loadPresets();
presets.addEventListener('submit',async e=>{
  e.preventDefault();
  const form=e.target,path=form.getAttribute('action');
  if(!['/radio/pick','/radio/save','/radio/clear','/radio/defaults'].includes(path)||presets.inert)return;
  if(path==='/radio/defaults'&&!confirm('Replace all saved stations with the default list?'))return;
  const params=new URLSearchParams(new FormData(form));params.set('panel','system');
  presets.inert=true;
  try{
    const reply=await fetch(path,{method:'POST',headers:{'X-Muse-Settings':'1'},body:params});
    if(!reply.ok)throw Error();
    await loadPresets('Radio presets saved.',params.get('slot'));
  }catch(e){note('presetResult','Could not save. Check the station and stream URL.',true)}
  finally{presets.inert=false}
});
loadPresets();
refresh();setInterval(()=>{if(!document.hidden)refresh();},2000);
</script></html>)HTML";
