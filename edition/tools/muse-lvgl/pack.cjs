// Run from the build directory with muse.js and the LVGL checkout or NOTICE.txt.
const path = require('node:path');
const fs = require('node:fs');
const read = f=>fs.readFileSync(f,'utf8');
const ui = n=>path.join(__dirname,n);
const doc = n=>ui('../../docs/guide/'+n+'.png');
const guide = process.argv[3] || 'tft';
const names = read(ui('machine.h')).match(/enum Page \{([^}]*)\}/)[1].split(',').map(p=>p.trim());
const catalog = [
['Lecture','Radio:Radio|Airplay:AirPlay 2|Spin:Sendspin|Lms:Squeezelite|Usb:USB|Vu:VU-mètre|NoArt:Sans pochette|LongTitle:Titre long|Pause:Pause|RadioStopped:Arrêt|Airplay1:AirPlay 1|Spotify:Spotify|Volume:Volume|Mute:Muet'],
['Navigation','Menu:Réglages|StationList:Stations|Library:LMS|Favourite:Mémoriser|Stored:Favori enregistré|Tour:Guide des boutons|GuideLast:Guide OTA'],
['Réglages','Connections:Connexions|Screen:Écran|Sources:Sources|Sleep:Veille|Idle:Smart Idle|ClockZone:Fuseau|Audio:Audio|Profile:Profil|Equalizer:Égaliseur|Calibrating:Calibration|CalResult:Résultat|CalibrationSaved:Correction|Amp:Ampli|Voice:Voix|Word:Mot-clé|System:Système|About:À propos|Actions:Actions|AudioInfo:Signal audio|Diagnostics:Diagnostics'],
['Premier démarrage','Welcome:Accueil|Wireless:Wi-Fi par QR|WifiScan:Recherche|WifiNetworks:Réseaux|WifiHidden:Réseau masqué|WifiPass:Clavier|WifiError:Erreur de saisie|WifiJoin:Connexion|WifiSaved:Wi-Fi prêt'],
['Multiroom','Multi:Multiroom|FindRoom:Détection|SpeakerPair:Enceinte|GroupManual:Manuel|GroupCode:Code|Party:Stéréo|Shared:Diffusion|Pin:Appairage|Share:Partage'],
['Heure et réveil','Clock:Horloge|AlarmList:Réveil|Ringing:Sonnerie|Snooze:Rappel|Timer:Minuteur|Timers:Minuteurs|TimerPaused:En pause|TimerDone:Terminé'],
['Home Assistant','Shortcut:Raccourci|Wake:Micro local|Listen:Écoute|Thinking:Réflexion|Reply:Réponse|Question:Conversation|Alert:Message|AssistOff:Indisponible'],
['Mises à jour et alertes','Update:Annonce|Confirm:Confirmation|Downloading:Téléchargement|Done:Installée|Offline:Perte Wi-Fi|LowBattery:Batterie|ResetWarning:Oubli Wi-Fi|Factory:Réinitialisation|Dark:Écran éteint']
].map(([label,choices])=>[label,choices.split('|').map(s=>s.split(':'))]);
for (const [,cs] of catalog)for(const [p]of cs)if(!names.includes(p))throw Error(p);
const shots = {
 Radio:'palm-fm', Lms:'night-ferry', Usb:'usb-audio',Vu:'b36/vu',NoArt:'b35/playback',Menu:'b35/settings',
 Connections:'b35/connections',Timer:'b32/timer-single',Timers:'b32/timer-multiple',TimerPaused:'b32/timer-paused',TimerDone:'b32/timer-done',
 Alert:'b32/message',Listen:'b33/listen',Question:'b33/question',Reply:'b33/reply-screen',Screen:'b40/screen',
 Actions:'b39/actions',Profile:'b46/balanced',
 Pin:'b59-sendspin',AlarmList:'b36/alarm',Favourite:'b36/favorite'
};
const img=p=>'data:image/png;base64,'+fs.readFileSync(p).toString('base64');
const refs=Object.fromEntries(Object.entries(shots).map(([k,v])=>[k,img(doc(v))]));
const b61=[];
if(fs.existsSync(guide))for(const name of names){
  const file=path.join(guide,name+'.png');if(fs.existsSync(file)){refs[name]=img(file);b61.push(name);}
}
let notice=fs.existsSync('NOTICE.txt')? read('NOTICE.txt'):
 read('lvgl/LICENCE.txt')+'\n'+read('lvgl/src/libs/qrcode/qrcodegen.c').split('*/')[0]+'*/\n'+read('lvgl/scripts/generators/built_in_font/font_license/Montserrat/OFL.txt');
const out=read(ui('index.html')).replace('/*EMCC*/',()=>read('muse.js').replace(/<\/script/gi,'<\\/script'))
.replace('/*MODEL*/',()=>JSON.stringify({names,catalog,refs,notice,b61}));
fs.writeFileSync(process.argv[2]||'Muse-LVGL.html',out);