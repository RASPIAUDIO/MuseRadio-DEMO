"""Read-only internet smoke test in esp-emu. No hardware and no private data."""
from layout import *
from pathlib import Path
import subprocess as sp,time,sys
web,emu=map(Path,sys.argv[1:3])
rec=Path(__file__).resolve().parents[1]
mem=bytearray(FF*SIZE)
install(mem,0,(web/'bootloader.bin').read_bytes())
install(mem,T,(rec/'.pio/build/probe/partitions.bin').read_bytes())
install(mem,BOOT,(rec/'.pio/build/probe/firmware.bin').read_bytes())
Path('live.bin').write_bytes(mem)
log=Path('live.log')
with log.open('wb') as out:
    proc=sp.Popen([str(emu),'--chip','esp32s3','--firmware','live.bin','--psram-size','8M','--net','user,net=10.0.2.0/24','--wifi-auth','wpa2-psk','--wifi-fw-ap-password','museradio','--batch-size','50000','--timeout','220s'],stdin=sp.DEVNULL,stdout=out,stderr=sp.STDOUT)
    start=time.monotonic()
    try:
        while proc.poll() is None and time.monotonic()-start<225:
            time.sleep(.5)
            data=log.read_bytes()
            if b'PROBE done' in data or b'Guru Meditation' in data:break
    finally:
        proc.terminate();proc.wait(timeout=10)
print([l[:110] for l in log.read_bytes().splitlines() if b'PROBE' in l])
check(b'PROBE asset 200 fcd6f280eafb9f99d3f7162c644f5cc1b7f2e223d2699dbb6d67c10c37a1303a' in log.read_bytes(),'asset transport')
