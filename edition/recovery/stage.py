"""Apply only to the layout B staging tree. Leave the legacy/public builds unchanged."""
from pathlib import Path
import shutil
def replace(text,a,b):
    if text.count(a)!=1: raise RuntimeError(f'Expected unique anchor {a!r}')
    return text.replace(a,b)
def apply(root,app,number,fixture):
    radio=app/'RadioV01'
    for f in (root/'ota').glob('*'):
        if f.is_file():shutil.copyfile(f,radio/f.name)
    (radio/'MuseVersion.h').write_text('#pragma once\n#define MUSE_BUILD '+str(number)+'\n'+('#define MUSE_OTA_FIXTURE 1\n' if fixture else ''))
    ident='2.0-squeezelite-b'+str(number)
    p=radio/'RadioV01.ino'
    s=p.read_text(encoding='utf8')
    s=replace(s,'#include "esp_ota_ops.h"','#include "esp_ota_ops.h"\n#include "MuseUpdates.h"')
    s=s.replace('2.0-squeezelite-b23-lab',ident).replace('B23 LAB','Muse B'+str(number))
    s=replace(s,'  recoverAtomicFile(volumePath);','  recoverAtomicFile(volumePath);\n  recoverAtomicFile("/mutedVol");')
    s=replace(s,'  // volume encoder init','''  // A positive value saves both mute and the exact level to restore.
  const int remembered = loadStoredInt("/mutedVol",0,0,maxVol);
  Pvol = remembered ? remembered : (vol ? vol : 1);
  muteON = remembered || !vol;
  if (muteON) vol=0;
  // volume encoder init''')
    s=replace(s,'  if (cmd == "source toggle")','  if (cmd == "ota check") { museUpdateCheck(); return; }\n  if (cmd == "source toggle")')
    s=replace(s,'  if ((muteB == true) && (muteON == false))','''  if (muteB && levelOwner==AudioMode::Radio && !restoreRadio && !receiverHasLevel.load()) {
    // Mute is local. Never replace the resume level with zero.
    const int level = muteON ? Pvol : vol;
    if (level && saveStoredInt(volumePath,level)) volumeSavePending=false;
    if (!saveStoredInt("/mutedVol",muteON ? 0 : level)) Serial.println("Mute save failed");
  }
  if ((muteB == true) && (muteON == false))''')
    s=replace(s,'    if (saveStoredInt(volumePath, radioMuted ? radioPrevious : radioLevel)) {','''    if (saveStoredInt(volumePath, radioMuted ? radioPrevious : radioLevel) &&
        (radioMuted || !loadStoredInt("/mutedVol",0,0,maxVol) || saveStoredInt("/mutedVol",0))) {''')
    s=replace(s,'  uint32_t volumePressedAt = 0;', '  uint32_t tunePressedAt=0;\n  bool tuneClaimed=false, tuneEligible=false;\n  uint32_t volumePressedAt = 0;')
    s=replace(s,'      CLICK1E = false;\n      if (!BSettings','      CLICK1E = false;\n      if ((museUpdateOwnsDial() || millis()-volumePressedAt<1000) && museUpdateLater()) continue;\n      if (!BSettings')
    s=replace(s,'''    if ((gpio_get_level(CLICK2) == 0) && (CLICK2B == false)) CLICK2E = true;
    if ((gpio_get_level(CLICK2) == 1) && (CLICK2E == true)) {
      CLICK2B = true;
      CLICK2E = false;
    }''','''    const bool tuneDown=gpio_get_level(CLICK2)==0;
    const bool playback=!settingsMenuOpen.load() && !BSettings && !Bdonate && !modSta && !captivePortalApReady &&
        !audioInfoVisible && !lmsBrowserIsOpen() && !usbDisplayPlaybackActive &&
        !usbDisplayActive() && !museUpdateOwnsDial();
    if (tuneDown && !CLICK2B && !CLICK2E) {
      stationWaking=wakeScreenForInput();
      tunePressedAt=millis();
      CLICK2E=true;
      tuneClaimed=false;
      tuneEligible=playback && !stationWaking && MuseHA::enabled();
    }
    if (CLICK2E) {
      const auto held=millis()-tunePressedAt;
      if (!playback) tuneEligible=false;
      if (tuneDown && tuneEligible && !tuneClaimed && held>=400) {
        tuneClaimed=true;  // A held press never becomes a click on release.
        MuseHA::voiceDown();
      }
      if (!tuneDown) {
        if (tuneClaimed) MuseHA::voiceUp();
        else if (!stationWaking && !museUpdateTune(held)) CLICK2B=true;
        CLICK2E=false;
      }
    }''')
    s=replace(s,"true /* wake update gate */","!museUpdateOwnsDial()")
    s=replace(s,'  duplexFooter(!captivePortalApReady && !BSettings && !Bdonate && !usbDisplayBusy);','''  const bool sharing=duplexFooter(!settingsMenuOpen.load() && !captivePortalApReady && !BSettings && !Bdonate && !usbDisplayBusy);
  museUpdateService(tft,screenLit() && !clockShown && !settingsMenuOpen.load() && !sharing && !captivePortalApReady && !BSettings && !Bdonate &&
                     !modSta && !usbDisplayBusy && !emptyPresetAt && !lmsBrowserIsOpen() &&
                     !audioInfoVisible);''')
    p.write_text(s,encoding='utf8')
    p=radio/'MuseSystemWeb.cpp'
    s='#include "MuseUpdates.h"\n'+p.read_text(encoding='utf8').replace('2.0-squeezelite-b23-lab',ident)
    s=replace(s,'  cJSON_AddStringToObject(root,"layout","B");','''  cJSON_AddStringToObject(root,"layout","B");
  cJSON_AddStringToObject(root,"update",museUpdateState());
  cJSON_AddNumberToObject(root,"update_version",museUpdateOffer());
  cJSON_AddNumberToObject(root,"update_http",museUpdateHttp());''')
    p.write_text(s,encoding='utf8')
    return ident
