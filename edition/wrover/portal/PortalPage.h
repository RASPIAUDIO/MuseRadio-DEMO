#pragma once

// No CDN, external fonts, remote images or redirects. Loaded unchanged by
// the serial configurator, which forwards fetch calls through the UART.
static const char settingsPage[] = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Muse settings</title>
<style>
[hidden]{display:none!important}
*{box-sizing:border-box}body{margin:0 auto;padding:24px 16px;max-width:820px;color:#20303f;background:#eef3f6;font:16px/1.45 system-ui,sans-serif}
main{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,315px),1fr));gap:16px}
section{padding:18px;border:1px solid #d5e0e7;border-radius:16px;background:white;min-width:0}
h1,h2,p{margin:0 0 8px}h2{font-size:1.2rem}small,footer{color:#506477}label{display:block;margin:10px 0}
input,select,button{background:#fff;font:inherit;color:#102e47;padding:9px;border:1px solid #b1c2ce;border-radius:8px;max-width:100%}
input:not([type=checkbox]),select{display:block;width:100%;margin-top:4px}button{background:#0668b2;color:white;border:0;cursor:pointer;padding:10px 14px}
button:disabled{opacity:.55}input{accent-color:#0668b2}footer{margin-top:14px;font-size:.88rem}
#now,#note{overflow-wrap:anywhere}#note{min-height:1.5em;color:#075b9c}#note.bad{color:#a12727}
#updateState{overflow-wrap:anywhere}#cancelUpdate{background:#ddebf5;color:#102e47}
#current{background:#102e47;color:white}#current button{background:#b4e1ff;color:#102e47}
#current input[type=range]{accent-color:#70ceff;padding:0;cursor:pointer}
summary{cursor:pointer;font-size:1.2rem;font-weight:bold}#scan,#stop{margin-right:8px}#state{margin-top:8px}
</style></head>
<body>
<h1 id="model">Radio settings</h1>
<small id="network">Checking the radio…</small><small id="battery"></small>
<p role="status" id="note"></p>
<main>
<section id="current"><h2>Now playing</h2><p id="now">Loading…</p>
<button type="button" id="play" disabled>Play</button>
<label>Volume · <output id="vol"></output>
<input id="volume" type="range" min="0" max="100" disabled></label>
<label>Sound profile<select id="profile" disabled><option value="0">Flat</option>
<option value="1">Balanced</option><option value="2">Warm</option><option value="3">Speech</option></select></label>
<div id="output" hidden>
<label>Audio output<select id="optical" aria-describedby="outState"><option value="0">Analog (DAC)</option>
<option value="1">Optical (S/PDIF)</option></select></label>
<p id="outState" role="status"></p>
</div>
<div id="light" hidden>
<label>Status LED · <output id="brightness" for="led"></output>
<input id="led" type="range" min="0" max="100" step="1" aria-describedby="ledHelp"></label>
<div id="ledHelp">Slide to 0 to turn off. Saved on the player.</div>
<details><summary>LED colors</summary>
Green · Radio<br>Blue · AirPlay<br>Purple · Sendspin<br>Cyan · LMS<br>
<span id="btLed" hidden>Sky blue · Bluetooth (flashing while pairing)<br></span>
Blinking orange · Wi-Fi setup<br>Red · Playback error<br>Pulsing white · Update check or restart
</details></div>
<label>Radio presets<select id="preset"></select></label>
<button type="button" id="tune" disabled>Play station</button>
</section>
<section><h2>Edit preset</h2>
<form id="edit" method="post">
<label>Station name<input required id="name" maxlength="48"></label>
<label>Stream URL<input required id="url" type="url" pattern="https?://.+" placeholder="https://…" maxlength="256"></label>
<small>Choose a preset first, then replace its station and stream address.</small>
<p></p><button id="save" disabled>Save preset</button>
</form></section>
<section><h2>Wi-Fi</h2>
<form id="wifi" method="post">
<label>Network name<input id="ssid" autocomplete="off" maxlength="32" required></label>
<label>Password<input id="pass" autocomplete="new-password" type="password" maxlength="64"></label>
<label><input id="show" type="checkbox"> Show password</label>
<button>Connect</button>
</form></section>
<section><h2>Lyrion Music Server</h2>
<form id="lms" method="post">
<label><input type="checkbox" id="enabled"> Enable Squeezelite</label>
<label>Server address (optional)<input id="server" maxlength="63" placeholder="Auto-discover"></label>
<p id="lstate"></p><button id="apply" disabled>Save LMS settings</button>
</form></section>
<section id="bt" hidden><h2>Bluetooth audio</h2>
<p id="btHelp" hidden>Hold + and − together for 2 seconds or use the button below. Choose the name shown here on your phone, then play audio. Repeat the gesture to disconnect.</p>
<p id="btState" role="status"></p>
<button id="btPair">Pair for 2 minutes</button>
<button id="btClose">Disconnect</button>
<div id="btKeys"><button data-bt="prev">Previous</button>
<button data-bt="play">Play</button><button data-bt="pause">Pause</button>
<button data-bt="next">Next</button></div></section>
<section id="group" hidden>
<details><summary>Multiroom</summary>
<p id="state"></p>
<label><input id="discover" type="checkbox"> Allow nearby Muse players to find me</label>
<label>Speaker output<select id="route"><option value="0">Both channels</option>
<option value="1">Left</option><option value="2">Right</option></select></label>
<button id="scan" type="button">Find players</button><button id="stop" type="button">Stop sharing</button>
<label id="player">Nearby player<select id="peer"></select></label>
<button type="button" id="share">Share audio</button>
</details></section>
<section id="assist" hidden><h2>Home Assistant</h2>
<p id="astate"></p>
<div id="ausb" hidden>
<label>Microphone<select id="amode"><option value="0">Off</option><option value="1">Hold Play to talk</option><option value="2">Hold Play + local Hey Jarvis</option></select></label>
<button id="aapply" type="button">Apply</button>
<button id="akey" type="button">Show pairing key</button>
<p id="asecret" style="overflow-wrap:anywhere;user-select:all"></p>
<p>Connect Wi-Fi, enable a mode, then add ESPHome in Home Assistant using the speaker IP and this key. Select an Assist pipeline with speech recognition and speech output.</p>
</div>
<p id="awifi">Open USB settings to enable the microphone or see the key.</p>
<p>Hold Play until cyan, speak and release. Or say “Hey Jarvis” and wait for cyan. Wake detection runs locally. Only the question goes to your configured Assist pipeline.</p>
</section>
<section id="pairing" hidden><h2>Sendspin</h2>
<p>Start pairing in Music Assistant, then request the code here.</p>
<button id="request" type="button">Show code</button>
<output id="code"></output></section>
<section id="updates" hidden><h2>Firmware update</h2>
<p id="installed"></p><p id="updateState" role="status"></p>
<button id="checkUpdate" type="button">Check GitHub</button>
<button id="reviewUpdate" type="button" hidden>Review</button>
<div id="confirmUpdate" hidden>
<p>Playback will stop and the player will restart. Keep power connected.</p>
<button id="cancelUpdate" type="button">Cancel</button>
<button id="installUpdate" type="button">Install</button></div></section>
</main><footer id="firmware"></footer>
<script>
const el = id => document.getElementById(id);
let presets=[], playing=false, busy=false, first=true, hideCode, scanning=false;
el('pairing').hidden=!window.serialSettingsContext;
let hideKey,seenMode=-1;
function hideSecret(){el('asecret').textContent=''}
window.addEventListener('pagehide',hideSecret);
el('aapply').onclick=()=>{hideSecret();post('assist',{mode:el('amode').value})};
el('akey').onclick=()=>post('assist',{mode:3});
function note(msg,bad=false){el('note').textContent=msg;el('note').className=bad?'bad':''}
function fill(){
 const p=presets[+el('preset').value]||{};
 el('name').value=p.name||''; el('url').value=p.url||'';
}
function options(idx){
 el('preset').replaceChildren(...presets.map((p,i)=>new Option((i+1)+' · '+(p.name||'Empty'),i)));
 el('preset').value=idx; fill();
}
function group(g){
 scanning=!!g?.scanning;
 el('group').hidden=!g;
 if(!g)return;
 el('state').textContent=g.scanning?'Looking for nearby players…':g.state;
 el('discover').checked=g.enabled;
 if(document.activeElement!==el('route'))el('route').value=g.route;
 el('scan').textContent=g.scanning?'Cancel search':'Find players';
 el('scan').dataset.command=g.scanning?'cancel':'scan';
 el('route').closest('label').hidden=!!g.guest_only;
 if(g.guest_only&&!g.receiving)el('state').textContent='Receiver only · Start sharing on another player.';
 el('scan').hidden=!!(g.guest_only||g.sharing||g.receiving);
 el('stop').hidden=!(g.sharing||g.receiving);
 el('stop').textContent=g.receiving?'Leave group':'Stop sharing';
 const peers=(g.peers||[]).slice(0,5), list=el('peer');
 const key=JSON.stringify(peers);
 if(key!==list.dataset.key){
  const previous=list.selectedOptions[0]?.textContent;
  list.replaceChildren(...peers.map((v,i)=>new Option(v,i)));
  if(previous)list.selectedIndex=peers.indexOf(previous);
  list.dataset.key=key;
 }
 el('share').hidden=el('player').hidden=el('scan').hidden||!peers.length;
 el('share').disabled=list.selectedIndex<0;
}
let offered=0, reviewed=0, checking=false, refreshId=0;
function updates(u,online){
 el('updates').hidden=!u;
 const s=u?.state;
 checking=s==='checking';
 offered=s==='available'&&online&&Number.isSafeInteger(u.latest)&&u.latest>u.version?u.latest:0;
 if(reviewed!==offered)reviewed=0;
 el('confirmUpdate').hidden=!reviewed;
 el('reviewUpdate').hidden=!offered||!!reviewed;
 const wired=s==='unsupported',restart=s==='restarting';
 el('checkUpdate').disabled=!online||wired||checking||restart||!!reviewed;
 if(!u)return;
 el('installed').textContent='Installed · B'+u.version;
 el('updateState').textContent=wired?'This layout needs a one-time migration over USB using the correct model firmware.':
  restart?'Restarting for update. Keep power connected. Reopen settings after the restart.':
  !online?'Connect the player to Wi-Fi to check GitHub.':
  checking?'Checking GitHub…':
  offered?'B'+offered+' available'+(u.bytes>0?' · '+Math.ceil(u.bytes/1024)+' KiB':''):
  s==='current'?'Your firmware is up to date.':
  s==='error'?(u.error||'Update check failed. Try again.'):'Updates require your approval.';
}
el('checkUpdate').onclick=()=>post('update-check',{});
el('reviewUpdate').onclick=()=>{
 if(!offered||busy)return;
 reviewed=offered;
 el('reviewUpdate').hidden=el('checkUpdate').disabled=true;
 el('confirmUpdate').hidden=false;
 el('installUpdate').textContent='Install B'+reviewed;
 el('cancelUpdate').focus();
};
el('cancelUpdate').onclick=()=>{
 reviewed=0;
 el('confirmUpdate').hidden=true;
 el('reviewUpdate').hidden=el('checkUpdate').disabled=false;
};
el('installUpdate').onclick=()=>{
 if(!reviewed||reviewed!==offered||busy)return;
 post('update-install',{version:reviewed});
};
el('btPair').onclick=()=>post('bluetooth',{command:'pair'});
el('btClose').onclick=()=>post('bluetooth',{command:'close'});
for(const b of document.querySelectorAll('[data-bt]'))b.onclick=()=>post('bluetooth',{command:b.dataset.bt});
async function refresh(){
 const id=++refreshId;
 const reply=await fetch('/status.json',{cache:'no-store'});
 if(!reply.ok)throw Error('Settings unavailable.');
 const d=await reply.json(), a=d.audio, net=d.network;
 if(id!==refreshId)return;
 updates(d.update,net.connected);
 if(d.assist){
  const v=d.assist;
  el('assist').hidden=false;
  el('ausb').hidden=!window.serialSettingsContext;
  el('awifi').hidden=!!window.serialSettingsContext;
  if(seenMode!==v.mode){el('amode').value=seenMode=v.mode;hideSecret()}
  el('akey').disabled=!v.mode;
  el('astate').textContent=!v.mode?'Microphone off':(v.ready?'Assist ready':'Waiting for Assist')+(v.fault?' · Wake unavailable':v.wake?' · Hey Jarvis local':'');
 }
 el('light').hidden=!Number.isInteger(d.led);
 if(!el('light').hidden && !el('led').matches(':active')){
  el('led').value=d.led;
  el('brightness').textContent=d.led?d.led+'%':'Off';
 }
 group(d.group);
 const bt=d.bluetooth;
 el('bt').hidden=!bt;
 el('btLed').hidden=!bt;
 el('btHelp').hidden=!bt||d.model!=='Muse Luxe';
 if(bt){
  el('btState').textContent=bt.state+(bt.connected||bt.state==='Pairing'?' · '+bt.name:'');
  el('btPair').hidden=bt.connected||bt.state==='Pairing';
  el('btClose').hidden=!el('btPair').hidden;
  el('btClose').textContent=bt.connected?'Disconnect':'Cancel pairing';
  el('btKeys').hidden=!bt.connected||!bt.avrcp;
 }
 el('output').hidden=typeof d.optical!=='boolean'||typeof d.optical_active!=='boolean';
 if(!el('output').hidden){
  const choice=el('optical');
  choice.value=choice.dataset.saved=String(+d.optical);
  el('outState').textContent='Active now · '+choice.options[+d.optical_active].text+
    (d.optical===d.optical_active?'':' · Restart MnCast to switch outputs.');
 }
 el('model').textContent=d.model;
 el('battery').textContent=Number.isFinite(d.battery_mv)?' · Battery ~'+(d.battery_mv/1000).toFixed(2)+' V':'';
 el('firmware').textContent=d.firmware;
 el('network').textContent=net.joining?'Joining Wi-Fi…':net.connected?'Wi-Fi connected · '+net.ip:net.setup?'Setup network active':'Waiting for Wi-Fi';
 playing=!a.stopped;
 const name={bluetooth:'Bluetooth',radio:'Radio',squeezelite:'LMS',airplay:'AirPlay',sendspin:'Sendspin'}[a.source]||a.source;
 el('now').textContent=[name,a.source==='radio'?a.station:'',a.artist,a.title].filter(Boolean).join(' · ');
 el('play').textContent=playing?'Pause':'Play';
 el('lstate').textContent=d.lms.connected?'Connected':d.lms.enabled?'Looking for server…':'Disabled';
 if(document.activeElement!==el('volume')){
  el('volume').value=a.volume; el('vol').textContent=a.volume;
 }
 if(a.imported_eq && el('profile').options.length===4)el('profile').add(new Option('Imported EQ',4));
 if(document.activeElement!==el('profile'))el('profile').value=a.profile||0;
 if(first){
  el('server').value=d.lms.server||'';el('enabled').checked=d.lms.enabled;
  presets=d.presets||[];options(a.preset||0);
  for(const id of ['play','volume','profile','apply'])el(id).disabled=false;
  el('save').disabled=el('tune').disabled=!presets.length;
  first=false;
 }
}
async function post(action,fields){
 if(busy)return;
 busy=true;
 const update=action.startsWith('update-');
 if(update){
  ++refreshId;
  el('checkUpdate').disabled=el('confirmUpdate').hidden=el('reviewUpdate').hidden=true;
  offered=reviewed=0;
  el('updateState').textContent=action==='update-check'?'Checking GitHub…':'Requesting installation…';
 }
 try{
  if(action==='pairing'){clearTimeout(hideCode);el('code').textContent=''}
  const path=action==='wifi'?'/connect.json':'/config.json';
  const reply=await fetch(path,{method:'POST',headers:{'X-Muse-Settings':'1'},body:new URLSearchParams({action,...fields})});
  if(!reply.ok)throw Error(await reply.text());
  if(update){
   if(action==='update-install')el('updateState').textContent='Restarting for update. Keep power connected. Reopen settings after the restart.';
   else await refresh();
   return;
  }
  if(action==='assist' && fields.mode===3){
   clearTimeout(hideKey);el('asecret').textContent=await reply.text();
   hideKey=setTimeout(hideSecret,30000);return;
  }
  if(action==='pairing'){
   el('code').textContent=(await reply.json()).pin;note('');
   hideCode=setTimeout(()=>{el('code').textContent=''},10000);
   return;
  }
  if(action==='save'){presets[fields.preset]=fields;options(fields.preset)}
  if(action==='wifi'){
    el('pass').value='';el('show').checked=false;el('pass').type='password';
    note('Joining Wi-Fi. Reopen settings at the new address if disconnected.');
  }else{
    note(action==='lms'?'Saved. Restart the radio to apply the LMS settings.':fields.optical?'Output saved.':'Applied.');await refresh();
  }
 }catch(e){
  if(update){
   el('checkUpdate').disabled=false;
   el('updateState').textContent=e.message||'Reconnect to check the installed version.';
  }else note(e.message||'Reconnect to the radio.',true)
 }
 finally{busy=false}
}
el('preset').onchange=fill;
el('volume').oninput=e=>el('vol').textContent=e.target.value;
el('volume').onchange=e=>post('sound',{volume:e.target.value});
el('led').oninput=e=>el('brightness').textContent=+e.target.value?e.target.value+'%':'Off';
el('led').onchange=async e=>{
 const led=e.target.value;
 e.target.disabled=true;
 try{
  while(busy)await new Promise(resolve=>setTimeout(resolve,80));
  await post('sound',{led});
 }finally{e.target.disabled=false}
};
el('profile').onchange=e=>post('sound',{profile:e.target.value});
el('optical').onchange=e=>{
 const optical=e.target.value;
 e.target.value=e.target.dataset.saved;
 post('sound',{optical});
};
el('request').onclick=()=>post('pairing',{});
el('discover').onchange=e=>post('group',{command:'discover',index:+e.target.checked});
el('route').onchange=e=>post('group',{command:'route',index:e.target.value});
el('scan').onclick=e=>post('group',{command:e.target.dataset.command});
el('peer').onchange=e=>el('share').disabled=e.target.selectedIndex<0;
el('share').onclick=()=>post('group',{command:'share',index:el('peer').value,peer:el('peer').selectedOptions[0].textContent});
el('stop').onclick=()=>post('group',{command:'stop'});
el('play').onclick=()=>post('pick',{active:playing?0:1});
el('tune').onclick=()=>post('pick',{preset:el('preset').value});
el('show').onchange=e=>el('pass').type=e.target.checked?'text':'password';
el('wifi').onsubmit=e=>{e.preventDefault();post('wifi',{ssid:el('ssid').value,pass:el('pass').value})};
el('lms').onsubmit=e=>{e.preventDefault();post('lms',{enabled:+el('enabled').checked,server:el('server').value})};
el('edit').onsubmit=e=>{e.preventDefault();post('save',{preset:el('preset').value,name:el('name').value,url:el('url').value})};
async function poll(){
 if(!busy)try{await refresh()}catch(e){el('network').textContent='Waiting for the radio…'}
 setTimeout(poll,scanning||checking?1400:5000);
}
poll();
</script></body></html>)HTML";
