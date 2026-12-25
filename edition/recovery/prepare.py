"""Build a private layout-B application from the unchanged public player sources."""
from pathlib import Path
import os, sys, shutil, subprocess
root=Path(__file__).resolve().parent
src=root.parent/'targets/muse-radio'
lab=Path(sys.argv[1]).resolve()
if lab==src or lab.is_relative_to(src) or (lab.exists() and not (lab/'.muse-lab').is_file()):
    raise SystemExit('Specify an unused short build directory outside the sources')
lab.mkdir(parents=True,exist_ok=True)
(lab/'.muse-lab').touch()
app=lab/'targets/muse-radio'
def player_units(tree):
    return {f.name for f in (tree/'RadioV01').glob('*.cpp')}
previous_units=player_units(app)
for part in ['common/serial','targets/squeezelite-s31']:
    shutil.copytree(root.parent/part,lab/part,dirs_exist_ok=True)
shutil.copytree(src,app,dirs_exist_ok=True,ignore=shutil.ignore_patterns('.pio','managed_components','sdkconfig.muse_radio_squeezelite','build','.git'))
# PlatformIO caches the ESP-IDF source list. A reused B56 build directory
# would otherwise omit MuseMultiroom.cpp even after the copy above.
if previous_units and previous_units!=player_units(app):
    (app/'RadioV01/CMakeLists.txt').touch()
shutil.copyfile(root/'layout-b.csv',app/'partitions-network-preview.csv')
p=app/'RadioV01/RadioV01.ino'
s=p.read_text(encoding='utf8')
assert s.count('if (BOTA == true)loadLastOTA();')==1
s=s.replace('#include <Arduino_ESP32_OTA.h>','#include "esp_ota_ops.h"').replace('#include "root_ca.h"','')
s='\n'.join(line for line in s.split('\n') if not line.startswith(('Arduino_ESP32_OTA','static char const OTA_FILE_LOCATION','bool BOTA =')))
s=s[:s.index('// .ota bin loading')]+s[s.index('void setup() {',s.index('// .ota bin loading')):]
a=s.index('  // request to load the last version')
s=s[:a]+'''  // Local physical entry only. Require a deliberate long hold at power-up.
  delay(100);
  if (!gpio_get_level(CLICK1)) {
    unsigned startedAt = millis();
    while (!gpio_get_level(CLICK1) && millis()-startedAt<2000) delay(20);
    const auto *factory = esp_partition_find_first(ESP_PARTITION_TYPE_APP,
          ESP_PARTITION_SUBTYPE_APP_FACTORY, "rescue");
    if (!gpio_get_level(CLICK1) && factory && factory->address==0x10000 &&
        factory->size==0x200000 && esp_ota_set_boot_partition(factory)==ESP_OK) {
      ESP.restart();
    }
  }

'''+s[s.index('  // to run the Factory Test',a):]
s=s.replace('if (BOTA == true)loadLastOTA();','').replace('//last version .ota loading','')
s=s.replace('2.0-squeezelite-beta22','2.0-squeezelite-b23-lab').replace('Squeeze-b22','B23 LAB')
assert 'BOTA' not in s and 'Arduino_ESP32_OTA' not in s
p.write_text(s,encoding='utf8')
p=app/'RadioV01/MuseSystemWeb.cpp'
s=p.read_text(encoding='utf8').replace('  playerStatus(cJSON_AddObjectToObject(root, "lms"));','''  cJSON_AddStringToObject(root,"firmware","2.0-squeezelite-b23-lab");
  cJSON_AddStringToObject(root,"layout","B");
  playerStatus(cJSON_AddObjectToObject(root, "lms"));''')
p.write_text(s,encoding='utf8')
import stage
fixture='--fixture' in sys.argv
number=23 if fixture else (int(sys.argv[2]) if len(sys.argv)>2 else 24)
if not fixture and not 24<=number<=999999:raise ValueError('bad revision')
ident=stage.apply(root,app,number,fixture)
if number >= 62:
    from graphics.build import build
    from share_tables import share
    share(app, number)
    if number >= 63:
        from pack_page import pack
        pack(app)
    build(app)
    for fn in ('MusePanel.h','MusePanel.cpp'):
        shutil.copyfile(root/'graphics'/fn,app/'RadioV01'/fn)
else:
    for fn in ('MusePanel.h','MusePanel.cpp','MuseDraw.h'):
        (app/'RadioV01'/fn).unlink(missing_ok=True)
if previous_units != player_units(app):
    (app/'RadioV01/CMakeLists.txt').touch()
env=os.environ.copy()
env.pop('SPOTIFY_SECRET',None)
env['PLATFORMIO_BUILD_DIR']=str(lab/'build-b')
subprocess.run([sys.executable,'-m','platformio','run','--disable-auto-clean','-e','muse_radio_squeezelite'],env=env,cwd=app,check=True)
out=lab/'build-b/muse_radio_squeezelite'
data=(out/'firmware.bin').read_bytes()
assert ident.encode()+b'\0' in data and b'RadioLast.ota' not in data and len(data)<=0x500000
print('Player B',len(data),'free',0x500000-len(data))
