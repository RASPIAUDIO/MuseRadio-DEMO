#pragma once

inline constexpr char museSystemPage[] = R"HTML(<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>System | Muse Radio</title>
<style>
:root{color-scheme:dark;font:16px/1.5 system-ui,sans-serif;background:#101722;color:#edf4ff;accent-color:#58baff}
body{max-width:780px;margin:0 auto;padding:24px} h1{margin:0 0 16px} h2{margin:0 0 12px;font-size:1.15rem}
section{padding:18px;margin-bottom:14px;background:#1a2535;border:1px solid #334661;border-radius:12px}
label{display:block;margin:7px 0} button,input,select{font:inherit} select{max-width:100%} select,button{padding:6px 12px;border:1px solid #547395;border-radius:6px;color:#edf4ff;background:#263a54;cursor:pointer}
button.primary{color:#092139;background:#79cfff;border-color:#79cfff;font-weight:650} input[type=text]{min-width:0;width:min(22rem,95%);padding:5px}
dl{display:grid;grid-template-columns:max-content 1fr;gap:4px 16px;margin:0} dd{margin:0;overflow-wrap:anywhere} dt,p{color:#b9c9de}
.actions{display:flex;flex-wrap:wrap;gap:8px;margin-top:12px}
#equalizer{--pad:38px;--ice:#73d8ff;margin-top:20px;background:#0d1828;border:1px solid #354c65;border-radius:12px;padding:14px 8px 14px 0;font-variant-numeric:tabular-nums}
.eqTop,.eqStep{display:flex;align-items:center;gap:8px}.eqTop{margin:0 6px 6px 16px;justify-content:space-between}
#eqState{font-size:.77rem;letter-spacing:.08em;text-transform:uppercase;color:#b9c9de}
#eqState.on{color:#61e0b0}
.eqStep button{width:36px;height:36px;line-height:1;font-size:1.25rem;padding:0}
#eqReadout{min-width:118px;text-align:center;font-size:.94rem;color:var(--ice);font-weight:600}
#eqPlot{height:clamp(164px,29vw,220px);position:relative;margin:0 0 0 var(--pad);touch-action:none;cursor:crosshair;user-select:none}
#eqPlot svg{width:100%;height:100%;display:block}
#eqPlot span{position:absolute;right:calc(100% + 4px);color:#9eafc5;transform:translateY(-50%);font-size:.73rem;pointer-events:none}
#eqPlot i{width:13px;height:13px;box-sizing:border-box;position:absolute;transform:translate(-50%,-50%);border-radius:100%;background:#102436;border:2px solid var(--ice);pointer-events:none}
#eqPlot i.current{width:16px;height:16px;background:var(--ice);border-color:#e4fbff;box-shadow:0 0 0 6px #62d9ff29}
.bands{display:grid;grid-template-columns:repeat(10,minmax(0,1fr));margin-left:var(--pad)}
.bands label{text-align:center;font-size:clamp(10px,2.4vw,14px);color:#b4c6de;margin:0}
.bands input{appearance:textfield;box-sizing:border-box;display:block;width:94%;margin:5px auto 0;background:#17283d;color:#eef6ff;text-align:center;border:1px solid transparent;border-radius:5px;padding:5px 0;font-size:clamp(12px,2.8vw,15px)}
.bands input::-webkit-inner-spin-button,.bands input::-webkit-outer-spin-button{appearance:none}
.bands label.current,.bands label.current input{color:var(--ice);border-color:var(--ice)}
#sound p{font-size:.88rem;margin:10px 0}
@media(max-width:540px){body{padding:10px}section{padding:12px}#equalizer{--pad:28px;margin-inline:-7px;padding-right:3px}.eqTop{margin-left:8px}.eqStep{gap:4px}#eqState{font-size:.65rem}#eqReadout{min-width:98px;font-size:.8rem}#eqPlot span{font-size:.64rem}}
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
)HTML"
#if ENABLE_MUSE_LMS
R"HTML(
<style>
a{color:#8ad6ff}nav{display:flex;flex-wrap:wrap;gap:12px;margin:12px 0}
#displayOptions{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,210px),1fr));gap:10px 16px;margin-bottom:16px}
#displayOptions label{margin:0;color:#b9c9de}#displayOptions select{display:block;width:100%;margin-top:4px}
#displayOptions h3,#displayOptions p{grid-column:1/-1;margin:0}#displayOptions h3{margin-top:10px;color:#79cfff}
#alarmState{font-variant-numeric:tabular-nums}#directory{margin:12px 0}#rbStations{margin:10px 0}
#player small,#lmsHint{color:#b9c9de}#player label{display:block;margin:10px 0}
#player input[type=text]{display:block;margin-top:5px}#lmsStatus{color:#9fe9ca}
#consoleLog{white-space:pre-wrap;overflow-wrap:anywhere;max-height:13rem;overflow:auto}
</style>
<section id="screen"><h2>Display &amp; sources</h2>
<p>Hold CHECK for 1.2 seconds to open Settings on the radio. Turn the station knob to move and press to select. Tap CHECK to exit.</p>
<form id="displayForm"><div id="displayOptions"></div>
<button class="primary">Save display, sources and alarm</button> <output id="displayResult"></output></form>
<small id="sleepLeft"></small>
<p id="alarmState" aria-live="polite"></p>
<button id="nap" type="button" hidden>Snooze</button> <button id="alarmOff" type="button" hidden>Stop alarm</button></section>
)HTML"
#include "MuseStartupPage.h"
R"HTML(<section id="player"><h2>Squeezelite / LMS</h2>
<form id="playerForm"><label><input id="lmsEnabled" type="checkbox"> Enable Squeezelite</label>
<dl><dt>Connection</dt><dd id="lmsStatus">Connecting…</dd><dt>Active server</dt><dd id="activeServer">—</dd></dl>
<label>Player name<input id="lmsName" type="text" required maxlength="63" autocomplete="off"></label>
<label>Lyrion Music Server<input id="lmsServer" type="text" maxlength="63" placeholder="Auto-discover on this network" autocomplete="off"></label>
<p id="lmsHint">Leave the server blank for automatic discovery. Changes apply after restarting the radio.</p>
<div class="actions"><button class="primary">Save player settings</button><a id="openAdvanced" hidden href="/advanced">Advanced Squeezelite →</a></div>
<output id="lmsResult" aria-live="polite"></output></form></section>
<div id="advanced" hidden>
<section id="network"><h2>Network</h2><dl><dt>Wi-Fi address</dt><dd id="lmsIp"></dd><dt>Signal</dt><dd id="lmsSignal"></dd></dl>
<p>Hold CHECK for 1.2 seconds and choose Connections → Wi-Fi portal to change networks, or open Wi-Fi in the USB configurator.</p></section>
<section id="hardware"><h2>Hardware</h2><dl><dt>Board</dt><dd>Muse Radio · ESP32-S3</dd>
<dt>Codec</dt><dd>ES8388 · I²S duplex</dd><dt>LMS output</dt><dd>32-bit PCM processing · 24-bit DAC input · up to 96 kHz (beta)</dd><dt>USB</dt><dd>Speaker, microphone &amp; serial</dd>
<dt>CPU 0 / 1 (sampled)</dt><dd id="loads"></dd><dt>Free internal RAM</dt><dd id="ram"></dd><dt>Internal low water mark</dt><dd id="ram_min"></dd>
<dt>Largest internal block</dt><dd id="ram_block"></dd>
<dt title="Includes separate memory regions. A high value alone does not prove a leak.">Free RAM outside largest block</dt><dd id="outside"></dd>
<dt>Free PSRAM</dt><dd id="psram"></dd>
<dt>Deferred LMS text / covers</dt><dd id="deferred"></dd></dl>
<p>Pin assignments are fixed for the Muse Radio.</p></section>
<section id="nvs"><h2>NVS</h2><p>Saved player configuration · read only</p><pre id="lmsNvs"></pre></section>
<section id="console"><h2>Console</h2><p>Playback events during this visit</p><pre id="consoleLog"></pre>
<button id="clearLog" type="button">Clear events</button></section>
</div>
)HTML"
#endif
R"HTML(<section><h2>Services</h2>
<form id="airplay"><label><input id="apEnabled" type="checkbox"> Enable AirPlay 2</label>
<button class="primary">Save AirPlay settings</button></form>
<form id="sendspin"><label><input id="ssEnabled" type="checkbox"> Enable Sendspin</label>
<label for="name">Sendspin player name</label><input id="name" name="name" type="text" autocomplete="off" required maxlength="63">
<div class="actions"><button class="primary">Save Sendspin settings</button><button type="button" id="token">Show pairing token</button><button type="button" id="forget">Forget pairings</button></div>
<output id="pairing" hidden></output></form>
)HTML"
#if ENABLE_MUSE_LMS
R"HTML(
<details><summary>Play on two Muse Radios</summary>
<p>Wake word detection pauses on this radio while it shares audio. It resumes automatically when sharing ends if you left it enabled.</p>
<p>On the other Muse, enable Sendspin and select Show pairing token. Use USB or a trusted local network. Start a station or USB audio here, then enter the other player's details.</p>
<form id="groupStart"><label for="groupIP">Other Muse IPv4 address</label>
<input id="groupIP" type="text" autocomplete="off" required maxlength="15" placeholder="192.168.1.42">
<label for="groupKey">Pairing token (first connection)</label>
<input type="password" id="groupKey" maxlength="180" autocomplete="off">
<div class="actions"><button class="primary">Play together</button><button type="button" id="groupStop">Stop sharing</button></div>
<output id="groupStatus"></output></form>
<p>44.1 or 48 kHz. A source change or restart ends sharing. Set each volume locally.</p></details>
)HTML"
#endif
R"HTML(
)HTML"
#if ENABLE_MUSE_LMS
R"HTML(<h3>Sendspin Duplex</h3>
<p>Pair with Music Assistant first. Hold CHECK for 1.2 seconds and choose <b>Actions → Sendspin share</b>. Press <b>1</b> to share PC audio over USB or <b>2</b> to share the microphone. Press <b>3</b> to cancel.</p>
<p>In Music Assistant, select the Muse under Live sources and play it on another speaker. Keep this radio out of the destination group to avoid feedback. Tap CHECK to stop. Local volume and mute do not mute the shared input.</p>
<output id="duplexState" aria-live="polite">Off</output>
<button id="stopInput" type="button" disabled>Stop sharing</button>
<h3>Home Assistant</h3>
<output id="haState" aria-live="polite">Off</output>
<p>Optional. Use System over USB to enable the encrypted ESPHome connection. Restart, then add ESPHome in Home Assistant using the radio IP, port 6053 and the key below.</p>
<div id="haUsb" hidden>
<button type="button" id="haPair">Enable / show key</button>
<button type="button" id="haOff">Forget key and HA shortcuts</button>
<output id="haKey" style="overflow-wrap:anywhere;user-select:all" hidden></output>
<output id="haResult" aria-live="polite"></output>
</div>
<p>Hold the station knob until MIC ON appears. Keep holding while you speak and release to send. Limit 15 seconds. Tap CHECK to cancel. Choose your Assist pipeline in Home Assistant.</p>
<p>Choose <b>Settings → Actions</b> and select HA shortcut 1, 2, 3 or CHECK to send the corresponding Home Assistant hold event. Set the Music Assistant player entity and station URIs in Home Assistant to play stations. Allow device actions for playback. Short taps keep their usual functions.</p>
<h3>Hands-free voice · microWakeWord</h3>
<output id="wakeState" aria-live="polite"></output>
<label><input id="wakeSound" type="checkbox" disabled> Wake sound</label>
<small>Play a short tone when Assist starts listening hands-free. Saves immediately without changing microphone access.</small>
<output id="wakeSoundResult" aria-live="polite"></output>
<form id="wakeForm">
<label>Wake word <select id="wakeWord"><option value="0">Off</option><option value="1">Okay Nabu</option><option value="2">Hey Mycroft</option><option value="3">Hey Jarvis</option></select></label>
<label>Sensitivity <select id="wakeLevel"><option value="0">Standard</option><option value="1">More sensitive</option><option value="2">Most sensitive</option></select></label>
<small>Higher sensitivity may also pick up speech from music or TV.</small>
<label>When heard <select id="wakeAction"><option value="0">Ask Home Assistant</option><option value="1">Play preset 1</option><option value="2">Play preset 2</option><option value="3">Play preset 3</option><option value="4">Pause or silence playback</option></select></label>
<label>Say “Stop” <select id="wakeStop"><option value="0">Off</option><option value="1">During a hands-free request or reply</option><option value="2">Also during playback</option></select></label>
<label><input id="wakeVerify" type="checkbox"> Verify wake word with Home Assistant (preview)</label>
<p id="verifyStatus"></p>
<label><input id="wakeFollow" type="checkbox"> Continuous conversation</label>
<p>After a wake word, Assist can ask up to three follow-up questions. Wait for MIC ON before replying. CHECK cancels. Push-to-talk stays single-turn.</p>
<p id="wakeHelp"></p>
<p>The radio recognizes one wake word locally. Presets and Stop work locally. Assist sends your request after local detection. With verification enabled and supported, up to 1.5 seconds of preceding audio also go to Home Assistant so you can speak in one go. Otherwise wait for MIC ON. CHECK cancels.</p>
<p>Stop pauses LMS or a supported Sendspin group. It stops live radio until unmute and silences other sources locally. Music or TV may trigger it. During a spoken reply it cancels the reply.</p>
<button class="primary">Save voice settings</button>
<output id="wakeResult" aria-live="polite"></output>
<p>On the radio, confirm a wake word in Settings → Voice to enable hands-free listening. The radio remembers your choice after restart. Saving here turns listening off until you confirm the word on the radio or hold VOL for 3 seconds. The station knob still works for push-to-talk.</p>
</form>
)HTML"
#endif
R"HTML(
<p>Restart to apply service changes.</p><button id="restart">Restart radio</button>
<output id="serviceResult" aria-live="polite"></output></section>
)HTML"
#if ENABLE_MUSE_LMS
R"HTML(<section id="irPanel"><h2>Infrared remote</h2>
<p>Select an action, choose Learn, then tap one key on your NEC remote within 12 seconds. Save to apply. Assigning the same key again moves it to the new action.</p>
<label>Action <select id="irRole"></select></label>
<p id="irCurrent"></p>
<button id="irLearn">Learn</button> <button id="irSave" disabled>Save key</button> <button id="irCancel">Cancel</button>
<output id="irState" aria-live="polite"></output>
<button id="irClear">Clear selected</button> <button id="irReset">Restore defaults</button>
<p>Unassigned keys keep the Muse defaults. Use the station knob or the original, unmodified OK key for firmware updates.</p>
<output id="irResult" aria-live="polite"></output></section>
)HTML"
#endif
R"HTML(<section id="radioSettings"><h2>Radio Settings</h2>
<p>Press 1, 2 or 3 on the radio to play a preset, even during USB playback. Hold 1, 2 or 3 for two seconds during internet radio playback to replace that favorite. Tap CHECK to switch back. Hold CHECK for 1.2 seconds to open setup.</p>
<p>Select a button below to edit its station.</p>
<details id="directory"><summary>Find stations with Radio Browser</summary>
<p>Search the public directory by country code, genre or language. Your browser needs internet access.</p>
<div class="row"><div><label>Country code<input id="rbCountry" maxlength="2" placeholder="FR"></label></div>
<div><label>Genre<input id="rbGenre" maxlength="36" placeholder="Jazz"></label></div>
<div><label>Language<input id="rbLang" maxlength="36" placeholder="French"></label></div></div>
<button id="rbFind" type="button">Search stations</button> <output id="rbNote"></output>
<select aria-label="Stations" id="rbStations" size="6" hidden></select>
<button id="rbUse" type="button" hidden>Use this stream</button></details>
<output id="presetResult" aria-live="polite"></output><div id="presets"></div>
<button id="reloadPresets" type="button" hidden>Retry</button></section>
<section><h2>Sendspin status</h2><dl><dt>Connection</dt><dd id="connection">Connecting…</dd><dt>Server</dt><dd id="server">—</dd><dt>Pairings</dt><dd id="pairs">—</dd><dt>Stream</dt><dd id="stream">—</dd><dt>Track</dt><dd id="track">—</dd></dl></section>
<section><h2>Audio diagnostics</h2><dl><dt>Source</dt><dd id="source">—</dd><dt>Codec</dt><dd id="codec">—</dd><dt>Input / I²S</dt><dd id="rates">—</dd><dt>Sync</dt><dd id="sync">—</dd><dt>I²S short writes</dt><dd id="shortWrites">—</dd><dt>Buffer events</dt><dd id="buffer">—</dd>
<dt hidden id="lmsGainLabel">LMS channels / ReplayGain</dt><dd hidden id="lmsGain"></dd><dt hidden id="lmsClipsLabel">Clips / prevented since boot</dt><dd hidden id="lmsClips"></dd></dl></section>
<section><h2>Audio</h2>
)HTML"
#if ENABLE_MUSE_LMS
R"HTML(<form id="speaker"><h3>Amp mode</h3>
<label for="spkMode">Built-in speaker only</label>
<select id="spkMode" disabled><option value="0">Class AB*</option><option value="1" selected>Class D (default)</option><option value="2">Class D + limiter*</option></select>
<p id="spkHint"></p><p>* Experimental. Lower the volume before switching. If the sound cuts out, return to Class D.</p><p id="spkState" aria-live="polite"></p>
<div class="actions"><button id="spkSave" class="primary" disabled>Save amp mode</button></div>
<output id="spkResult" aria-live="polite"></output></form><h3>Sound profile</h3>
)HTML"
#endif
R"HTML(<form id="sound"><div class="actions" id="deskProfiles" role="group" aria-label="Desktop EQ profiles" aria-describedby="profileHelp"></div>
<p id="profileHelp">Balanced is the speaker default with level compensation. Profiles turn EQ on and loudness off. Adjust the bands, then save to listen.</p>
<label><input id="eq" type="checkbox"> Enable 10-band equalizer</label>
<label><input id="loudness" type="checkbox"> Loudness compensation</label><div id="equalizer" role="group" aria-label="10-band equalizer" aria-describedby="eqHint">
<div class="eqTop"><strong id="eqState">Bypass</strong>
<div class="eqStep"><button type="button" id="eqLess" aria-label="Reduce selected band by one decibel">−</button>
<span id="eqReadout" role="status"></span>
<button type="button" id="eqMore" aria-label="Raise selected band by one decibel">+</button></div></div>
<div id="eqPlot" aria-hidden="true">
<svg viewBox="0 0 1000 300" preserveAspectRatio="none">
<defs><linearGradient id="eqFill" x2="0" y2="1"><stop stop-color="#55ccff" stop-opacity=".35"/><stop offset="1" stop-color="#3995ef" stop-opacity=".03"/></linearGradient></defs>
<path id="eqGrid" stroke="#25384e" vector-effect="non-scaling-stroke"/>
<path d="M0 150H1000" stroke="#58758f" stroke-dasharray="4 4" vector-effect="non-scaling-stroke"/>
<path id="eqShade" fill="url(#eqFill)"/><path id="eqGuide" stroke="#70dfff" stroke-opacity=".48" vector-effect="non-scaling-stroke"/>
<path id="eqCurve" fill="none" stroke="#73d8ff" stroke-width="2.5" vector-effect="non-scaling-stroke"/>
</svg></div>
<div class="bands" id="bands"></div></div>
<p id="eqHint">Drag a point or enter a gain from −12 to +12 dB. Save to apply.</p>
<p>Gain in dB at 44.1 and 48 kHz.)HTML"
#if ENABLE_MUSE_LMS
R"HTML( Also available at 88.2 and 96 kHz.)HTML"
#endif
R"HTML( Boosts reserve headroom to reduce clipping.</p><div class="actions"><button class="primary">Save sound settings</button><button id="flat" type="button">Reset bands</button></div>
<output id="soundResult" aria-live="polite"></output></form></section>
<script>
const by=id=>document.getElementById(id);
const centers=[31,62,125,250,500,1000,2000,4000,8000,16000];
const plot=by('eqPlot'), dots=[];
let picked=4,drag=null;
const bands=centers.map((freq,i)=>{
 const label=document.createElement('label'),input=document.createElement('input'),dot=document.createElement('i');
 label.textContent=freq>=1000?freq/1000+'k':freq;
 Object.assign(input,{type:'number',min:'-12',max:'12',step:'1',value:'0',required:true});
 input.setAttribute('aria-label',freq+' Hz gain in dB');
 input.onfocus=input.oninput=()=>{picked=i;drawEQ()};
 label.append(input);by('bands').append(label);
 dot.style.left=(5+10*i)+'%';plot.append(dot);dots.push(dot);
 return input;
});
for(const db of [12,6,0,-6,-12]){
 const tag=document.createElement('span');tag.textContent=(db>0?'+':'')+db;
 tag.style.top=(150-db*10)/3+'%';plot.append(tag);
}
by('eqGrid').setAttribute('d',centers.map((f,i)=>'M'+(50+i*100)+' 30v240').join('')+'M0 30H1000M0 90H1000M0 210H1000M0 270H1000');
function drawEQ(){
 const gains=bands.map(b=>Math.min(12,Math.max(-12,Math.round(+b.value||0))));
 const y=gains.map(g=>150-10*g);
 let path='M0 '+y[0]+'H50';
 dots.forEach((dot,i)=>{
   dot.style.top=y[i]/3+'%';
   dot.classList.toggle('current',i===picked);
   bands[i].parentNode.classList.toggle('current',i===picked);
   const x=50+i*100;
   if(i)path+=' C'+(x-50)+' '+y[i-1]+' '+(x-50)+' '+y[i]+' '+x+' '+y[i];
 });
 path+='H1000';
 by('eqCurve').setAttribute('d',path);
 by('eqShade').setAttribute('d',path+'V285H0Z');
 by('eqGuide').setAttribute('d','M'+(50+100*picked)+' 30v240');
 const f=centers[picked],g=gains[picked];
 value('eqReadout',(f<1000?f+' Hz':f/1000+' kHz')+'  ·  '+(g>0?'+':'')+g+' dB');
 by('eqLess').disabled=g<=-12;by('eqMore').disabled=g>=12;
 value('eqState',by('eq').checked?'EQ on':'Bypass');
 by('eqState').classList.toggle('on',by('eq').checked);
}
function setGain(g){
 bands[picked].value=Math.min(12,Math.max(-12,Math.round(g)));
 drawEQ();
}
function movePoint(e){
 if(drag!==e.pointerId)return;
 const box=plot.getBoundingClientRect();
 setGain(15-30*(e.clientY-box.top)/box.height);
}
plot.onpointerdown=e=>{
 if(!e.isPrimary||e.button!==0)return;
 const box=plot.getBoundingClientRect();
 picked=Math.max(0,Math.min(9,Math.floor(10*(e.clientX-box.left)/box.width)));
 drag=e.pointerId;plot.setPointerCapture(drag);
 // Selecting a handle should not nudge its gain on touch-down.
 if(Math.abs(e.clientY-box.top-(150-10*bands[picked].value)*box.height/300)<9)drawEQ();
 else movePoint(e);
};
plot.onpointermove=movePoint;
plot.onlostpointercapture=()=>{drag=null};
by('eqLess').onclick=()=>setGain(+bands[picked].value-1);
by('eqMore').onclick=()=>setGain(+bands[picked].value+1);
by('eq').onchange=drawEQ;
drawEQ();
const hz=n=>n?`${n/1000} kHz`:'—';
function value(id,text){by(id).textContent=text??'—';}
function note(id,text,error=false){value(id,text);by(id).classList.toggle('error',error);}
async function request(path,data){const options=data===undefined?{cache:'no-store'}:{method:'POST',headers:{'X-Muse-Settings':'1'},body:new URLSearchParams(data)};const response=await fetch(path,options);if(!response.ok)throw Error(await response.text()||`HTTP ${response.status}`);return response.json();}
let loaded=false;
async function refresh(){try{const d=await request('/api/system'); const s=d.sendspin,a=d.audio;
 if(d.group && by('groupStatus'))value('groupStatus',d.group.state+(d.group.active && d.group.frames?' · '+d.group.delay_ms+' ms local delay':'')+(d.group.wake_paused && d.ha && d.ha.armed?' · Wake word paused':''));
  if(d.ir && typeof drawIR==='function')drawIR(d.ir);
)HTML"
#if ENABLE_MUSE_LMS
R"HTML( const l=d.lms;
 const ha=d.ha;
 if(Number.isInteger(d.speaker_mode)) renderSpeaker(d);
 if(d.display){
   const timeout=['Never','15 s','30 s','1 min','2 min','5 min'];
   const range=(n,label)=>Array.from({length:n},(_,i)=>label(i)), pad=i=>String(i).padStart(2,'0');
   const lists=[['Screen off on battery',timeout],['Screen off on USB',timeout],
   ['Colour',['Azure','Red','Yellow','Green','Violet','Purple','Orange','Brown']],
   ['Brightness',['10%','25%','50%','75%','100%']],['When idle',['Black screen','Dim clock']],
   ['After playback',['Restore previous source','Radio when USB is idle']],
   ['Time zone',['UTC','London, Lisbon','Central Europe','Eastern Europe','Moscow, Istanbul','India','China','Japan','Sydney','Sao Paulo','New York','Chicago','Denver','Los Angeles']],
   ['Start-up source',['Last used','Radio','USB audio','Squeezelite']],
   ['Sleep timer',['Off','15 min','30 min','45 min','60 min','90 min']],
   ['Alarm',['Off','On']],['Hour',range(24,pad)],['Minute',range(60,pad)],['Repeat',['Daily','Mon–Fri','Sat–Sun']],
   ['Sound',range(100,i=>i?'Preset '+i:'Local chime')],['Target volume',range(100,i=>i+1)],
   ['Fade in',['Off','10 seconds','30 seconds','1 minute','2 minutes']],
   ['Snooze',['5 minutes','9 minutes','10 minutes','15 minutes']],
   ['Meters',['Spectrum','Analog VU']],['Source fade',['Off','On']],
   ['Idle mode',['After inactivity','When playback stops','Always on']]];
   const form=by('displayForm');
   if (!form.dataset.ready){
     lists.forEach(([label,choices],j)=>{
       const l=document.createElement('label'),select=document.createElement('select');
       if(j===9 || j===17){
         const title=document.createElement('h3');
         title.textContent=j===9?'Alarm clock':'Playback';
         by('displayOptions').appendChild(title);
         if(j===9){
           const help=document.createElement('p');
           help.textContent='Leave the radio powered. After a cold start, connect to Wi-Fi to set the clock. A local chime covers missing stations or a lost stream. While ringing, tap 1 to snooze or 3 to stop.';
           by('displayOptions').appendChild(help);
         }
       }
       l.textContent=label+' ';select.name='s'+j;
       choices.forEach((v,k)=>select.add(new Option(v,k)));
       l.appendChild(select);
       if(j===19){
         const help=document.createElement('p');
         help.textContent='Smart Idle: choose When playback stops for a black screen or dim clock after 30 seconds of pause, stop or USB silence. Playback wakes the screen. The battery and USB timeouts apply only to After inactivity.';
         by('displayOptions').prepend(l,help);
       }else by('displayOptions').appendChild(l);
     });
     form.dataset.ready='1';
     form.onchange=()=>form.dataset.dirty='1';
     form.onsubmit=async e=>{
       e.preventDefault();
       try{await request('/api/display',Object.fromEntries(new FormData(form)));delete form.dataset.dirty;note('displayResult','Saved');}
       catch(err){note('displayResult',err.message,true);}
     };
   }
   if(!form.dataset.dirty && !d.display.menu)d.display.choices.forEach((v,j)=>form.elements['s'+j].value=v);
   // Keep saved numeric IDs, including an unplugged USB preference, intact.
   const usbChoice=form.elements.s7.options[2];
   usbChoice.hidden=d.display.usb_host===false;
   usbChoice.text=usbChoice.hidden?'Radio (USB offline)':'USB audio';
   const ringing=['Radio','Chime','Connecting'].includes(d.display.alarm);
   by('nap').hidden=!ringing;
   by('alarmOff').hidden=!ringing && d.display.alarm!=='Snoozed';
   value('alarmState',d.display.time+' · '+(d.display.alarm==='Snoozed'?'Snoozed · '+Math.ceil(d.display.snoozeLeft/60)+' min':ringing?d.display.alarm:d.display.choices[9]?'Alarm set':'Alarm off'));
   value('sleepLeft',d.display.menu?'Exit Settings on the radio before saving.':d.display.remaining?'Sleep in '+Math.ceil(d.display.remaining/60)+' min':'Sleep timer off');
 }
 by('haUsb').hidden=!ha?.usb;
 if (!wakeSoundBusy) {
   wakeSound.checked=!!ha?.wakeSound;
   wakeSound.disabled=!!d.display?.menu||typeof ha?.wakeSound!=='boolean';
 }
 if (!loaded) {
   by('wakeWord').value=ha?.word??0;by('wakeAction').value=ha?.action??0;by('wakeStop').value=ha?.stop??1;
   by('wakeLevel').value=ha?.level??0;by('wakeVerify').checked=!!ha?.verify;by('wakeFollow').checked=!!ha?.follow;
   wakeHelp();
 }
 value('verifyStatus',ha?.verifyReady?'Home Assistant verification ready.':ha?.verify?'Waiting for compatible Home Assistant voice support. Local detection remains available.':'Local detection only.');
 value('wakeState',ha?.armed?(ha.detecting?'Local microphone active':'Wake detection paused'):'Hands-free off');
 value('haState',ha?.listening?'Microphone on':ha?.connected?'Connected':ha?.enabled?'Waiting for Home Assistant':'Off');
 const input=d.duplex;
 by('stopInput').disabled=!input || input.source==='off';
 value('duplexState',!input?.ready?'Off · waiting for a paired server':input.source==='off'?'Off · ready':input.source==='select'?'Choose 1 or 2 on the radio':
  (input.source==='usb'?'PC audio':'Microphone')+(input.streaming?' · LIVE · 44.1 kHz stereo · '+input.drops+' dropped blocks':' · armed · waiting for audio'));
 if(!loaded){
   by('lmsEnabled').checked=l.enabled;by('lmsName').value=l.name;by('lmsServer').value=l.server;
   if(l.ip && l.ip!=='0.0.0.0' && location.pathname!=='/advanced'){
     by('openAdvanced').href='http://'+l.ip+'/advanced';by('openAdvanced').target='_blank';
     by('openAdvanced').rel='noopener';by('openAdvanced').hidden=false;
   }
 }
 value('activeServer',l.connected&&l.host?l.host+':'+l.http_port:'—');
 const liveLms=a.source==='squeezelite'&&Number.isFinite(l.clips);
 for(const id of ['lmsGainLabel','lmsGain','lmsClipsLabel','lmsClips']) by(id).hidden=!liveLms;
 if(liveLms){
   const gain=l.replay_gain_q16;
   value('lmsGain',['Stereo','Left','Right','Mono'][l.output_channels]+' / '+(gain?(20*Math.log10(gain/65536)).toFixed(1)+' dB requested':'Off'));
   value('lmsClips',l.clips+' / '+l.limited);
 }
 value('lmsStatus',l.connected?(l.paused?'Paused':'Connected'):(l.enabled?'Waiting for LMS':'Disabled'));
 if(location.pathname==='/advanced'){
   value('lmsIp',l.ip);value('lmsSignal',l.rssi+' dBm');
   value('loads',[l.cpu0,l.cpu1].map(n=>n>=0?n+'%':'—').join(' / '));
   for(const k of ['ram','ram_min','ram_block','psram']) value(k,Number.isFinite(l[k])?(l[k]/1024).toFixed(1)+' KiB':'—');
   value('outside',Number.isFinite(l.ram_outside_pct)?l.ram_outside_pct+'%':'—');
   value('deferred',[l.metadata_deferred,l.artwork_deferred].map(v=>v??'—').join(' / '));
   value('lmsNvs',JSON.stringify({enabled:l.enabled,name:l.name,server:l.server},null,2));
   const summary=[by('lmsStatus').textContent,a.source,a.codec||'—',hz(a.output_rate),l.underruns+' LMS underruns'].join(' · ');
   if(summary!==lastEvent){lastEvent=summary;const box=by('consoleLog');box.textContent=[l.uptime+'s  '+summary,...box.textContent.split('\n')].slice(0,40).join('\n');}
 }
)HTML"
#endif
R"HTML( if(!loaded){by('apEnabled').checked=d.airplay2_enabled;by('ssEnabled').checked=s.enabled;by('name').value=s.name;by('eq').checked=d.dsp.enabled;by('loudness').checked=d.dsp.loudness;bands.forEach((v,i)=>v.value=d.dsp.bands[i]);drawEQ();loaded=true;}
 value('connection',s.identity_error?'Pairing storage error':s.connected?(s.paired_connection?'Paired and connected':'Connected'):s.running?'Waiting for server':s.enabled?'Starting':'Disabled');
 value('server',s.server||'—');value('pairs',s.pairings??0);value('stream',s.playing?`${s.codec||'—'} · ${hz(s.sample_rate)} · ${s.bit_depth} bit · ${s.channels} channels`:'Idle');
 value('track',s.title||'—');value('source',a.volume==null?a.source:a.source+' · '+(a.volume===0?'Muted':a.volume+'/100'));value('codec',a.codec);value('rates',`${hz(a.input_rate)} / ${hz(a.output_rate)}`);value('sync',a.sync);value('shortWrites',a.short_writes);value('buffer',a.buffer_label?`${a.buffer_label}: ${a.buffer_events}`:'—');
 }catch(e){value('connection','Status unavailable');}}
function action(id,fn,output='serviceResult'){const element=by(id);element.addEventListener(element.tagName==='FORM'?'submit':'click',async event=>{event.preventDefault();try{await fn();}catch(e){note(output,e.message,true);}});}
)HTML"
#if ENABLE_MUSE_LMS
R"HTML(const spk=by('spkMode'), spkSave=by('spkSave');
const hints=['Quieter. Try it for a smoother sound. Results vary.',
  'More power. At maximum volume on battery, the radio may restart.',
  'Requests the built-in limiter to reduce clipping. It may lower the volume and cannot guarantee against restarts.'];
let spkDirty=false,spkBusy=false,spkCurrent='';
function renderSpeaker(d){
  spkCurrent=String(d.speaker_mode);
  if(!spkDirty&&!spkBusy)spk.value=spkCurrent;
  value('spkHint',hints[spk.value]);
  const active=spk.options[d.speaker_mode]?.textContent||'Unknown';
  value('spkState',d.display?.menu?'Close Settings on the radio before saving.':'Saved mode · '+active+
    (d.speaker_mode!==1?(d.speaker_error?' · Start failed. Select Class D.':d.speaker_starting?' · Starting…':''):''));
  spk.disabled=spkBusy||!!d.display?.menu;
  spkSave.disabled=spk.disabled||!spkDirty||spk.value===spkCurrent;
}
spk.onchange=()=>{spkDirty=true;value('spkHint',hints[spk.value]);spkSave.disabled=spk.value===spkCurrent;note('spkResult','');};
action('speaker',async()=>{
  if(spkBusy||spk.disabled||!spkDirty||spk.value===spkCurrent)return;
  spkBusy=spk.disabled=spkSave.disabled=true;
  try {
    await request('/api/speaker',{mode:spk.value});
    spkDirty=false;
    note('spkResult','Amp mode saved. Turn the Muse OFF with the rear ON/OFF switch, wait 5 seconds, then switch it back ON.');
  }finally{spkBusy=false;spk.disabled=false;spkSave.disabled=!spkDirty;await refresh();}
},'spkResult');
)HTML"
R"HTML(let lastEvent='';
if(location.pathname==='/advanced'){
  document.title='Advanced Squeezelite | Muse Radio';
  document.querySelector('h1').textContent='Advanced Squeezelite';
  by('advanced').hidden=false;by('radioSettings').hidden=true;
  const sound=by('sound').closest('section');sound.id='audio';
  const diagnostics=by('source').closest('section');
  by('advanced').prepend(sound,diagnostics);
  document.querySelector('header').insertAdjacentHTML('beforeend','<nav><a href="/system">← Muse Radio</a><a href="#player">Player</a><a href="#audio">Audio</a><a href="#network">Network</a><a href="#hardware">Hardware</a><a href="#nvs">NVS</a><a href="#console">Console</a></nav>');
  by('clearLog').onclick=()=>value('consoleLog','');
}
const irLabels=['Volume up','Volume down','Mute','Left','Right','Up','Down','OK','Back','Home / switch source','Favorite / next preset','Radio stop / resume'];
const irRole=by('irRole');
irLabels.forEach((v,i)=>irRole.add(new Option(v,i)));
let irData;
const irCode=n=>'0x'+Number(n).toString(16).toUpperCase().padStart(8,'0');
function drawIR(d){
 irData=d;
 const code=d.codes[+irRole.value];
 value('irCurrent',code?'Assigned key '+irCode(code):'Default only');
 value('irState',d.learning?'Waiting for a key…':d.pending?'Received '+irCode(d.pending)+' · Save within one minute':'Ready');
 by('irSave').disabled=!d.pending;
 by('irClear').disabled=!code;
}
irRole.onchange=()=>{if(irData)drawIR(irData)};
for(const op of ['Learn','Save','Cancel','Clear','Reset'])action('ir'+op,async()=>{
 if(op==='Reset'&&!confirm('Remove all learned remote keys?'))return;
 await request('/api/remote',{action:op.toLowerCase(),slot:irRole.value,code:String(irData?.pending||0)});
 note('irResult',op==='Save'?'Key saved.':op==='Reset'||op==='Clear'?'Assignment cleared.':'');
 await refresh();
},'irResult');
const wakeSound=by('wakeSound');
let wakeSoundBusy=false;
wakeSound.onchange=async()=>{
 wakeSoundBusy=wakeSound.disabled=true;
 try {
   await request('/api/wake',{sound:+wakeSound.checked});
   note('wakeSoundResult','Saved.');
 } catch(e) {
   wakeSound.checked=!wakeSound.checked;
   note('wakeSoundResult',e.message,true);
 } finally {
   wakeSoundBusy=false;
   await refresh();
 }
};
function wakeHelp(){
 const enabled=by('wakeWord').value!=='0', assist=by('wakeAction').value==='0';
 by('wakeLevel').disabled=!enabled;
 by('wakeVerify').disabled=!enabled||!assist;
 by('wakeFollow').disabled=!enabled||!assist;
 if (!enabled||!assist) by('wakeVerify').checked=by('wakeFollow').checked=false;
 by('wakeAction').disabled=!enabled;
 by('wakeStop').disabled=!enabled;
 by('wakeStop').options[1].disabled=!assist;
 if (!assist && by('wakeStop').value==='1') by('wakeStop').value='0';
 value('wakeHelp',!enabled?'Choose a wake word to get started.':assist?'Requires a paired Home Assistant with Assist.':'This shortcut needs no Home Assistant connection.');
}
by('wakeWord').onchange=by('wakeAction').onchange=wakeHelp;
action('wakeForm',async()=>{
 await request('/api/wake',{word:by('wakeWord').value,action:by('wakeAction').value,stop:by('wakeStop').value,level:by('wakeLevel').value,verify:by('wakeVerify').checked?1:0,follow:by('wakeFollow').checked?1:0});
 note('wakeResult',by('wakeWord').value==='0'?'Saved. Hands-free off.':'Saved. Confirm the wake word in Voice on the radio or hold VOL for 3 seconds to enable it.');
 await refresh();
},'wakeResult');
let hideKeyTimer;
function hideHaKey(){value('haKey','');by('haKey').hidden=true;}
action('haPair',async()=>{
 const data=await request('/api/homeassistant',{action:'pair'});
 clearTimeout(hideKeyTimer);value('haKey',data.key);by('haKey').hidden=false;
 hideKeyTimer=setTimeout(hideHaKey,60000);
 note('haResult','Copy this private key now. Restart the radio after first activation.');
},'haResult');
action('haOff',async()=>{
 if(!confirm('Remove the ESPHome key and all four Home Assistant shortcuts?'))return;
 hideHaKey();await request('/api/homeassistant',{action:'off'});
 note('haResult','Home Assistant removed. Restart before pairing again.');await refresh();
},'haResult');
action('stopInput',async()=>{await request('/api/sendspin',{duplex:'off'});await refresh();});
action('playerForm',async()=>{
  await request('/api/lms',{enabled:+by('lmsEnabled').checked,name:by('lmsName').value,server:by('lmsServer').value});
  note('lmsResult','Saved. Restart the radio to apply the new settings.');
},'lmsResult');
)HTML"
#endif
R"HTML(action('airplay',async()=>{await request('/api/airplay',{enabled:+by('apEnabled').checked});note('serviceResult','Saved. Restart to apply.');});
action('sendspin',async()=>{await request('/api/sendspin',{enabled:+by('ssEnabled').checked,name:by('name').value});note('serviceResult','Saved. Restart to apply.');});
action('token',async()=>{const result=await request('/api/sendspin/token',{});by('pairing').hidden=false;value('pairing',result.token);});
if(by('groupStart')){
 action('groupStart',async()=>{await request('/api/group',{peer:by('groupIP').value.trim(),token:by('groupKey').value.trim()});by('groupKey').value='';await refresh();},'groupStatus');
 action('groupStop',async()=>{await request('/api/group',{stop:1});await refresh();},'groupStatus');
}
action('forget',async()=>{if(!confirm('Forget all Sendspin pairings when the radio restarts?'))return;await request('/api/sendspin/forget',{});by('pairing').hidden=true;value('pairing','');note('serviceResult','Pairings will be removed on restart.');});
action('restart',async()=>{await request('/api/restart',{});by('pairing').hidden=true;value('pairing','');note('serviceResult','Restarting…');});
const deskProfiles={"Balanced":[0,0,0,-1,1,0,-3,0,3,0],"Warm":[0,0,0,1,1,0,-3,-1,1,0],"Speech":[0,0,-2,-3,0,1,1,1,1,0]};
for(const [title,gains] of Object.entries(deskProfiles)){
 const btn=document.createElement('button');
 btn.type='button';btn.textContent=title;
 btn.onclick=()=>{
  if(!loaded){note('soundResult','Wait for the radio settings to load.',true);return;}
  by('eq').checked=true;by('loudness').checked=false;
  bands.forEach((b,i)=>b.value=gains[i]);drawEQ();
  note('soundResult','Profile loaded. Save sound settings to apply your changes.');
 };
 by('deskProfiles').append(btn);
}
action('flat',()=>{bands.forEach(b=>b.value=0);drawEQ();note('soundResult','Bands reset. Save sound settings to apply your changes.');},'soundResult');
action('sound',async()=>{const d={enabled:+by('eq').checked,loudness:+by('loudness').checked};bands.forEach((b,i)=>d[`b${i}`]=b.value);await request('/api/sound',d);note('soundResult','Sound settings applied.');},'soundResult');
for(const [id,alarm] of [['nap','snooze'],['alarmOff','stop']]) if(by(id)) action(id,async()=>{
  await request('/api/display',{alarm});await refresh();
},'displayResult');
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
const directoryList=by('rbStations');
by('rbFind').onclick=async()=>{
  const q=new URLSearchParams({limit:40,order:'votes',reverse:true,hidebroken:true});
  for(const [key,id] of [['countrycode','rbCountry'],['tag','rbGenre'],['language','rbLang']]){
    const input=by(id).value.trim();
    if(input)q.set(key,key==='countrycode'?input.toUpperCase():input.toLowerCase());
  }
  directoryList.replaceChildren();
  directoryList.hidden=by('rbUse').hidden=true;
  if(q.has('countrycode')&&!/^[A-Z]{2}$/.test(q.get('countrycode')))return note('rbNote','Use a two-letter code such as FR.',true);
  by('rbFind').disabled=true;
  note('rbNote','Searching…');
  try{
    const usb=!!window.serialSettingsContext;
    let rows;
    for(const node of usb?['usb']:['de1','fi1','de2']){
      try{
        const base=usb?'/directory?':'https://'+node+'.api.radio-browser.info/json/stations/search?';
        const reply=await fetch(base+q,{credentials:'omit',referrerPolicy:'no-referrer',signal:AbortSignal.timeout(6000)});
        if(reply.ok){rows=await reply.json();break}
      }catch{}
    }
    if(!Array.isArray(rows))throw Error();
    const seen=new Set(), bytes=new TextEncoder();
    for(const item of rows){
      const name=String(item.name||'').trim().replace(/[\x00-\x1f]/g,' ');
      const url=String(item.url_resolved||item.url||'').trim();
      if(!name||!/^[a-zA-Z]+:\/\//.test(url)||bytes.encode(url).length>191||seen.has(url)||/[\x00-\x20]/.test(url))continue;
      try{const u=new URL(url);if(!['http:','https:'].includes(u.protocol)||u.username||u.password)continue}catch{continue}
      const option=new Option(name+' · '+(item.countrycode||'')+' · '+(item.codec||'')+' '+(item.bitrate||''),url);
      let short='';
      for(const ch of name){if(bytes.encode(short+ch).length>47)break;short+=ch}
      option.dataset.name=short;
      directoryList.add(option);seen.add(url);
    }
    directoryList.hidden=by('rbUse').hidden=!seen.size;
    if(seen.size)directoryList.selectedIndex=0;
    note('rbNote',seen.size?seen.size+' results. Check the URL and preset before saving.':'No results. Try fewer filters.');
  }catch{note('rbNote','Directory unavailable. Try Wi-Fi System or use the local catalog.',true)}
  finally{by('rbFind').disabled=false}
};
by('rbUse').onclick=()=>{
  const choice=directoryList.selectedOptions[0];
  if(!choice||!by('radio_url'))return;
  by('radio_url').value=choice.value;
  by('radio_name').value=choice.dataset.name;
  by('slot_manual').focus();
  by('slot_manual').scrollIntoView({block:'center'});
};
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
if(!by("radioSettings").hidden)loadPresets();
refresh();setInterval(()=>{if(!document.hidden)refresh();},2000);
</script></html>)HTML";
