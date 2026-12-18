"""Pure, offline image planner. No erase of the bootloader, radio settings or NVS."""
from hashlib import sha256
from pathlib import Path
import struct
BL='9cc4534606f03d51ae3712302b0d912818a38cfbf4e53c70864e1c8a4e83445c'
OLD='6ed3f374362892d679d9fb124348e0713a77996a612ca14b17c61bb902129446'
SIZE=0x800000
SEL=0xe000
BOOT=0x10000
FS=0x210000
APP=0x300000
OLD_FS=0x310000
OLD_APP=0x400000
T=0x8000
FF=b'\xff'
def digest(data):
    return sha256(data).hexdigest()
def check(test,msg):
    if not test: raise ValueError(msg)
def sector(data):
    return data+FF*(-len(data)%4096)
def install(mem,pos,data):
    block=sector(data)
    check(pos%4096==0 and pos+len(block)<=SIZE,'bounds')
    mem[pos:pos+len(block)]=block

def assets(web,build,rec,fixture=False):
    loader=(web/'bootloader.bin').read_bytes()
    old=(web/'partitions.bin').read_bytes()
    sel=(web/'boot_app0.bin').read_bytes()
    check(digest(loader)==BL and digest(old)==OLD and digest(sel)=='f94c5d786a7a8fab06ac5d10e33bf37711a6697636dc037559ea19cc410a17f0','legacy images')
    p=(build/'firmware.bin').read_bytes()
    rescue=rec/'.pio/build'/('fixture' if fixture else 'rescue')
    r=(rescue/'firmware.bin').read_bytes()
    t=(rescue/'partitions.bin').read_bytes()
    check(t==(build/'partitions.bin').read_bytes(),'tables differ')
    shape=[(1,2,0x9000,0x5000),(1,0,SEL,8192),(0,0,BOOT,0x200000),
           (1,130,FS,0xe0000),(1,3,0x2f0000,65536),(0,16,APP,0x500000)]
    check([struct.unpack_from('<BBII',t,i*32+2) for i in range(6)]==shape and t[192:194]==b'\xeb\xeb','layout B')
    for image,maximum in [(p,SIZE-APP),(r,FS-BOOT)]:
        check(image[0]==233 and image[12:14]==b'\x09\0' and len(image)<=maximum and
              sha256(image[:-32]).digest()==image[-32:],'wrong S3 app')
    check((b'SIMULATION ONLY' in r)==fixture and sha256(p).digest() in r,'incorrect recovery')
    check(b'2.0-squeezelite-b' in p and (b'10.89.0.1:8088' in p)==fixture,'incorrect application')
    return loader,old,sel,p,r,t
def steps(raw,images):
    loader,old,sel,p,r,t=images
    check(len(raw)==SIZE and raw[:len(loader)]==loader and raw[T:T+len(old)]==old,'old layout')
    return [('rescue',BOOT,r),('settings',FS,raw[OLD_FS:OLD_APP]),('clear',SEL,FF*8192),
            ('table',T,t),('player',APP,p),('select',SEL,sel)]
