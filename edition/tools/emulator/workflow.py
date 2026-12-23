"""Build a disposable layout B image, then drive the original maito78 panel."""
import hashlib
import os
from pathlib import Path
import subprocess
import sys

HERE=Path(__file__).resolve().parent
EDITION=HERE.parents[1]

def simulate(args):
    if not sys.platform.startswith("linux"):
        raise SystemExit("Run under Linux or WSL with unshare and TAP support")
    lab=args.lab.resolve()
    out=args.output.resolve()
    player=(args.build/"firmware.bin").read_bytes()
    seed=args.seed.read_bytes()
    table=(args.build/"partitions.bin").read_bytes()
    boot=(args.web/"bootloader.bin").read_bytes()
    selector=(args.web/"boot_app0.bin").read_bytes()
    sha=lambda b:hashlib.sha256(b).hexdigest()
    if not (sha(table)=="72939a5b7e10eaffda4d6696090afdd161999256f465556107cdbc30e400d1ff"
            and sha(boot)=="9cc4534606f03d51ae3712302b0d912818a38cfbf4e53c70864e1c8a4e83445c"
            and sha(selector)=="f94c5d786a7a8fab06ac5d10e33bf37711a6697636dc037559ea19cc410a17f0"
            and len(seed)==917504 and b"Lab FM" in seed and b"myssid" in seed
            and any(b"2.0-squeezelite-b%d\0"%rev in player for rev in (35,36,39,40,41,42,43,44,45,46,47,48,49,50)) and len(player)<=0x500000
            and hashlib.sha256(player[:-32]).digest()==player[-32:]):
        raise SystemExit("Expected B35, B36 or B39 through B50, matching layout B files and a synthetic Lab FM seed.")
    out.mkdir(parents=True,exist_ok=False)
    buf=bytearray(b"\xff"*8388608)
    for offset,data in [(0,boot),(0x8000,table),(0xe000,selector),(0x210000,seed),(0x300000,player)]:
        buf[offset:offset+len(data)]=data
    image=out/"lab.bin"
    image.write_bytes(buf)
    print("Layout B player",sha(player),flush=True)
    env=dict(os.environ,MUSE_B_IMAGE=str(image),MUSE_PANEL_OUT=str(out),MUSE_EMU_PYTHON=sys.executable)
    if any(b"2.0-squeezelite-b%d\0"%rev in player for rev in (39,40,41,42,43,44,45,46,47,48,49,50)): env["MUSE_PANEL_B39"]="1"
    if any(b"2.0-squeezelite-b%d\0"%rev in player for rev in (48,49,50)): env["MUSE_ROOM_MENU"]="1"
    if env.get("MUSE_PANEL_B39") or b"2.0-squeezelite-b36\0" in player: env["MUSE_SMOKE_36"]="1"
    if not args.smoke:
        cmd=[sys.executable,str(HERE/"emu_panel.py"),"--lab",str(lab)]
        if args.settings:cmd.append("--settings")
        if args.lms:cmd.extend(["--lms",args.lms])
        return subprocess.call(cmd,env=env)
    cmd=["unshare","-Urn",sys.executable,"-u",str(HERE/"emu_live.py"),
         "--lab",str(lab),"--edition",str(EDITION),"--out",str(out),"--smoke"]
    subprocess.run(cmd,env=env,check=True,timeout=240)
    boot=(out/"boot.log").read_bytes()
    if env.get("MUSE_SOUND_PROFILES") == "1":
        from .profile_smoke import verify
        verify(out, boot, room=env.get("MUSE_ROOM_MENU") == "1")
        return 0
    if env.get("MUSE_B39_BUTTONS")=="1":
        from .button_smoke import verify
        verify(out, boot)
        return 0
    captures=[(out/(name+".png")).read_bytes() for name in ("playback","settings","connections","returned")]
    if (b"Settings menu opened" not in boot or b"Settings menu closed" not in boot or
        any(x in boot for x in (b"Guru Meditation",b"abort() was called",b"Stack canary")) or
        any(x[:8]!=bytes.fromhex("89504e470d0a1a0a") or x[16:24]!=bytes.fromhex("00000140000000f0") for x in captures)
        or len(set(captures[:3]))!=3 or captures[2]==captures[3]):
        raise SystemExit("Unexpected panel state. Check boot.log and captures in "+str(out))
    if env.get("MUSE_PANEL_B39")=="1":
        actions=(out/"actions.png").read_bytes()
        if (boot.count(b"ADC settings event: check button held 1200 ms")!=3 or
            boot.count(b"Settings menu opened")!=3 or boot.count(b"Settings menu closed")!=3 or
            actions[16:24]!=bytes.fromhex("00000140000000f0") or actions in captures):
            raise SystemExit("Unexpected CHECK gesture or Actions capture")
        print("PASS B39 CHECK threshold, three menu cycles and Actions capture")
    if env.get("MUSE_SMOKE_36")=="1":
        if b"Radio preset save slot=2 count=3 ok=1" not in boot:
            raise SystemExit("Long press did not store the Lab FM preset")
        for frame in ("alarm","favorite","meters","vu"):
            assert (out/(frame+".png")).read_bytes()[16:24]==bytes.fromhex("00000140000000f0")
        print("PASS saved favorite 2, captured alarm menu and VU selection")
    print("PASS GPIO / ADC playback, settings, connections, exit and LCD 320x240")
    return 0
