"""Exercise actual ESP32-S3 ROM download via virtual UART0 and esptool. Lab files only."""
from pathlib import Path
import subprocess as sp, socket, time, sys
emu,web=map(Path,sys.argv[1:3])
before=Path('losttable.bin').read_bytes()
table=(web/'partitions.bin').read_bytes()
assert before[0x8000:0x9000]==b'\xff'*4096
# Mimic loss after a write broke off in the middle of a partition name.
if '--torn' in sys.argv:
    piece=(Path(__file__).resolve().parents[1]/'.pio/build/rescue/partitions.bin').read_bytes()[:113]
    before=before[:0x8000]+piece+before[0x8000+len(piece):]
Path('rom-input.bin').write_bytes(before)
with open('rom-loader.log','wb') as out:
    proc=sp.Popen([str(emu),'--chip','esp32s3','--firmware','rom-input.bin','--strap-mode','0x02','--uart-tcp','127.0.0.1:5535','--control-tcp','127.0.0.1:5564','--batch-size','50000','--timeout','160s'],stdin=sp.DEVNULL,stdout=out,stderr=sp.STDOUT)
    try:
        time.sleep(2.5)
        sp.run([sys.executable,'-m','esptool','--chip','esp32s3','--port','socket://127.0.0.1:5535','--before','no-reset','--after','no-reset','--no-stub','write-flash','--flash-size','8MB','0x8000',str(web/'partitions.bin')],timeout=92,check=True)
        with socket.create_connection(('127.0.0.1',5564),timeout=10) as c:
            c.sendall(('read-region 0 0x800000 '+str(Path('rom-repaired.bin').resolve())+'\n').encode())
            print(c.recv(180))
        actual=Path('rom-repaired.bin').read_bytes()
        assert actual==before[:0x8000]+table+before[0x8000+len(table):]
    finally:
        proc.terminate();proc.wait(timeout=10)
with open('rom-repaired.log','wb') as out:
    sp.run([str(emu),'--chip','esp32s3','--firmware','rom-repaired.bin','--psram-size','8M','--i2c-dev','0:0x10','--timeout','9s','--batch-size','50000'],stdin=sp.DEVNULL,stdout=out,stderr=sp.STDOUT,timeout=45)
assert b'Loaded app from partition at offset 0x400000' in Path('rom-repaired.log').read_bytes()
print('PASS ROM UART recovery, boot from old app')
