"""Build the pinned LVGL software renderer in the private player staging tree."""
import os
import shutil
import subprocess as sp
from pathlib import Path

REV = 'a57f5f6880774798fed780267f0c7f7ed28e4973'
here = Path(__file__).resolve().parent

def write(path, data):
    if not path.exists() or path.read_bytes() != data:
        path.write_bytes(data)

def xtensa_gcc():
    packages=Path(os.environ.get('PLATFORMIO_PACKAGES_DIR', Path(os.environ.get('PLATFORMIO_CORE_DIR',Path.home()/'.platformio'))/'packages'))
    bin_dir=packages/'toolchain-xtensa-esp-elf'/'bin'
    cc=os.environ.get('MUSE_XTENSA_GCC') or shutil.which('xtensa-esp32s3-elf-gcc',path=str(bin_dir)) or shutil.which('xtensa-esp32s3-elf-gcc')
    if not cc:
        raise RuntimeError('Install the PlatformIO ESP32-S3 toolchain first or set MUSE_XTENSA_GCC')
    return cc

def build(app):
    gui = app / 'muse_gui'
    gui.mkdir(exist_ok=True)
    lib = gui / 'lvgl'
    marker = gui / 'version'
    if not marker.exists() or marker.read_text().strip() != REV or not (lib/'lvgl.h').exists():
        if not lib.exists():
            sp.run(['git','clone','--filter=blob:none','--no-checkout','--depth=1',
                    '--branch','v9.6.1','https://github.com/lvgl/lvgl.git',str(lib)],check=True)
        if sp.check_output(['git','rev-parse','HEAD'],cwd=lib,text=True).strip()!=REV:
            raise RuntimeError('Unexpected LVGL source revision')
        sp.run(['git','checkout',REV,'--','src','include','lvgl.h','lvgl_private.h',
                'lv_version.h','LICENCE.txt'],cwd=lib,check=True)
        marker.write_text(REV)
    cc=xtensa_gcc()
    build_dir=gui/'objects'
    sp.run(['cmake','-S',str(here),'-B',str(build_dir),'-G','Ninja','-DROOT='+gui.as_posix(),
            '-DCMAKE_SYSTEM_NAME=Generic','-DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY',
            '-DCMAKE_AR='+Path(cc).as_posix().rsplit('gcc',1)[0]+'ar'+Path(cc).suffix.lower(),
            '-DCMAKE_RANLIB='+Path(cc).as_posix().rsplit('gcc',1)[0]+'ranlib'+Path(cc).suffix.lower(),
            '-DCMAKE_C_COMPILER='+Path(cc).with_suffix(Path(cc).suffix.lower()).as_posix()],check=True)
    sp.run(['cmake','--build',str(build_dir),'-j8'],check=True)
    shared=here.parent.parent/'tools'/'muse-lvgl'
    conf=(here/'lv_conf.h').read_bytes().replace(b'#include "../../tools/muse-lvgl/lv_conf.h"',(shared/'lv_conf.h').read_bytes())
    write(gui/'lv_conf.h',conf)
    write(app/'RadioV01'/'MuseDraw.h',(shared/'display.h').read_bytes().replace(b'#include "lvgl.h"',b'#include "../muse_gui/lvgl/lvgl.h"'))
    src=app/'scripts'/'framework_includes.py'
    add=b'\nif env.subst("$PIOENV") == "muse_radio_squeezelite":\n    env.Append(LIBS=[env.File(join(env.subst("$PROJECT_DIR"),"muse_gui","objects","libmuse_lvgl.a"))])\n'
    base=src.read_bytes()
    if b'libmuse_lvgl.a' not in base:
        write(src,base+add)

if __name__=='__main__':
    import sys
    build(Path(sys.argv[1]).resolve())
