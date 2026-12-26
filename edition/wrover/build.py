"""Build the B64 ESP32-classic ports for isolated ESP-EMU tests only."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0,str(ROOT))
from firmware import decode_app, partition_table

MUSE = ROOT / 'targets/muse-radio'
BOARDS = ('muse-luxe', 'mangacast-wrover', 'muse-proto')
ENV = 'wrover_lab'


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    if not path.is_file() or path.read_bytes() != data:
        path.write_bytes(data)


def tree(source, dest):
    for entry in source.rglob('*'):
        if entry.is_file() and not {'.git', '__pycache__', '.pio'}.intersection(entry.parts):
            write(dest / entry.relative_to(source), entry.read_bytes())


def stage(lab, board, version=64, public=None, fixture=None):
    product = lab/'targets/muse-radio'
    product.mkdir(parents=True, exist_ok=True)
    for name in ['platformio.ini', 'framework.py', 'CMakeLists.txt', 'wrover-lab.csv', 'sdkconfig.defaults']:
        write(product/name, (HERE/name).read_bytes())
    for name in ['airplay2','muse_noise_c','sendspin_lib','sendspin_sink','sendspin_server','muse_lms']:
        tree(MUSE/'network_audio_components'/name, product/'network_audio_components'/name)
    tree(MUSE/'libraries/ESP32-audioI2S', product/'lib/ESP32-audioI2S')
    tree(MUSE/'components/muse_airplay_raop',product/'components/muse_airplay_raop')
    for part in ['components/squeezelite', 'vendor/flac', 'vendor/ogg']:
        tree(ROOT/'targets/squeezelite-s31'/part, lab/'targets/squeezelite-s31'/part)
    app = product/'app'
    tree(HERE/'app',app)
    if not 64 <= version <= 999999:
        raise ValueError('Invalid WROVER release number')
    if public:
        sys.path.insert(0,str(HERE/'ota'))
        from configure import trust
        write(app/'WTrust.h',trust(public, fixture))
        tree(HERE/'ota/shared',app)
    elif fixture:
        raise ValueError('A test release key is required for the HTTPS fixture')
    else:
        write(app/'WTrust.h', b'#pragma once\n#define W_OTA_ENABLED 0\n')
    # Keep version strings in sync without changing the S3 receiver sources.
    sink=product/'network_audio_components/sendspin_sink/sendspin_sink.cpp'
    write(sink,sink.read_bytes().replace(b'2.0-squeezelite-b64-wrover',f'2.0-squeezelite-b{version}-wrover'.encode()))
    for folder in ['portal','board']:
        for item in (HERE/folder).iterdir():
            if item.suffix in ('.h','.cpp'):
                write(app/item.name,item.read_bytes())
    tree(ROOT/'common/serial',app)
    src = MUSE/'RadioV01'
    for item in src.glob('*.h'):
        write(product/'RadioV01'/item.name,item.read_bytes())
    for name in ['AudioModeController.cpp','NetworkAudioService.cpp','AudioPlaybackMonitor.cpp',
                 'MuseEqualizer.cpp','MuseGroup.cpp','MuseMultiroom.cpp','LmsOgg.cpp']:
        write(app/name,(src/name).read_bytes())
    catalog = json.loads((ROOT/'boards.json').read_text(encoding='utf-8'))['boards'][board]
    assert catalog['family']=='wrover' and catalog['hardware']['i2s']['data_out']==26
    data = f'#pragma once\n#define MUSE_WROVER_LUXE {int(board == "muse-luxe")}\n#define MUSE_WROVER_PROTO {int(board == "muse-proto")}\n#define MUSE_WROVER_MNCAST {int(board == "mangacast-wrover")}\n#define BOARD_ID "{board}"\n'
    data += f'#define W_VERSION {version}\n#define W_VERSION_STR "{version}"\n'
    write(app/'MuseWroverProfile.h',data.encode())
    names, urls = [(src/'data'/name).read_text(encoding='utf-8').splitlines() for name in ['nameS','linkS']]
    assert len(names)==len(urls)==18
    table = ',\n'.join('  {'+json.dumps(n)+', '+json.dumps(u)+'}' for n,u in zip(names,urls))
    write(app/'Factory.inc',(table+'\n').encode())
    return product


def build(lab, board, version=64, public=None, fixture=None):
    product = stage(lab,board,version,public,fixture)
    env = os.environ.copy()
    env.pop('SPOTIFY_SECRET',None)
    env['PLATFORMIO_BUILD_DIR']=str(lab/'build')
    subprocess.run([sys.executable,'-m','platformio','run','--disable-auto-clean','-e',ENV],
                   cwd=product,env=env,check=True)
    out = lab/'build'/ENV
    package(out,lab,board,version,public,fixture)


def package(out,lab,board,version=64,public=None,fixture=None):
    image = bytearray(b'\xff' * 0x400000)
    table=partition_table((out/'partitions.bin').read_bytes(),len(image))
    expected={'nvs':(1,2,0x9000,0x4000),'phy_init':(1,1,0xf000,0x1000),
              'player':(0,0,0x10000,0x3f0000)}
    if {n:(p.kind,p.subtype,p.offset,p.size) for n,p in table.items()} != expected:
        raise ValueError('Refusing to package a partition layout other than the virtual one')
    for name,start,end in [('bootloader',0x1000,0x8000),('partitions',0x8000,0x9000),('firmware',0x10000,len(image))]:
        blob=(out/(name+'.bin')).read_bytes()
        if not blob or len(blob)>end-start:
            raise ValueError(f'Invalid {name} size {len(blob)}')
        if name!='partitions' and (blob[0]!=0xe9 or blob[12:14]!=bytes(2)):
            raise ValueError('Wrong chip. ESP32 classic required.')
        image[start:start+len(blob)]=blob
    decode_app(blob,0)
    if (board+'\0').encode() not in blob or f'2.0-squeezelite-b{version}-wrover'.encode() not in blob:
        raise ValueError(f'Application is not the B64 lab build for {board}')
    if (out/'firmware.factory.bin').is_file():
        combined=(out/'firmware.factory.bin').read_bytes()
        if image[:len(combined)]!=combined:
            raise ValueError('Virtual flash does not match the platform build')
    target=lab/'emulation'/board
    write(target/'virtual-4M.bin', image)
    record={'board':board,'emulator_only':True,'chip':'esp32','psram':4194304,
            'version':version,'signed_ota':bool(public),'https_fixture':bool(fixture),
            'application_offset':0x10000,'application_bytes':len(blob),
            'application_free':table['player'].size-len(blob),
            'application_sha256':hashlib.sha256(blob).hexdigest(),
            'virtual_flash_sha256':hashlib.sha256(image).hexdigest()}
    write(target/'bench.json',(json.dumps(record,indent=2)+'\n').encode())
    for name in ('firmware.elf','firmware.map'):
        if (out/name).is_file():
            shutil.copyfile(out/name,target/name)
    print(board, 'app',len(blob),'free',len(image)-0x10000-len(blob),'virtual flash sha256',hashlib.sha256(image).hexdigest())


if __name__=='__main__':
    args=argparse.ArgumentParser(description=__doc__)
    args.add_argument('directory',type=Path)
    args.add_argument('--board',choices=BOARDS)
    args.add_argument('--version',type=int,default=64)
    args.add_argument('--public',type=Path,help='WROVER signing public key in DER format')
    args.add_argument('--fixture',type=Path,help='Emulator-only HTTPS fixture CA in PEM format')
    conf=args.parse_args()
    base=conf.directory.resolve()
    marker=base/'.muse-wrover-lab'
    if base==ROOT or ROOT in base.parents or (base.exists() and not marker.exists() and any(base.iterdir())):
        args.error('Choose an unused short staging path outside the repository.')
    base.mkdir(exist_ok=True,parents=True)
    marker.touch()
    for selected in ([conf.board] if conf.board else BOARDS):
        build(base,selected,conf.version,conf.public,conf.fixture)
