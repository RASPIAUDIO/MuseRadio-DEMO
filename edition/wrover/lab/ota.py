"""Cold boot, isolated Wi-Fi download, interrupted write and recovery on ESP-EMU.

Never pass a user's dump. Only blank, hashed lab images are accepted. Run
under unshare -Urn, with the same Python environment as smoke.py.
"""
import argparse
from hashlib import sha256
import json
import os
from pathlib import Path
import socket
import struct
import subprocess
import sys
import time
from smoke import HOST, RADIO, LAB, SSID, PASSWORD, LabHTTP, ThreadingHTTPServer, api, image, tone, worker

PLAYER = 0xb0000
FLASH = 0x400000
RECOVERY = 0x10000
DATA = slice(0xd000, 0xf000)
NVS = slice(0x9000, 0xd000)


def candidate(path, board):
    meta = json.loads(path.with_name("bench.json").read_text())
    raw = path.read_bytes()
    assert meta["board"] == board and meta["emulator_only"] and meta["chip"] == "esp32"
    assert len(raw) == FLASH and sha256(raw).hexdigest() == meta["virtual_flash_sha256"]
    assert meta["application_offset"] == 0x10000 and raw[NVS] == b"\xff"*0x4000
    size = meta["application_bytes"]
    assert 0 < size <= FLASH-PLAYER
    app = raw[0x10000:0x10000+size]
    assert sha256(app).hexdigest() == meta["application_sha256"]
    assert app[0]==0xe9 and app[12:14]==bytes(2) and (board+"\0").encode() in app
    return app


def prepare(args, binary):
    # Reuse the blank-image guards. test.bin is new in this private directory.
    image(args.image, args.board, True)
    recovery = (args.recovery/"firmware.bin").read_bytes()
    boot = (args.recovery/"bootloader.bin").read_bytes()
    table = (args.recovery/"partitions.bin").read_bytes()
    assert len(boot)<=0x7000 and len(table)<=0x1000 and len(recovery)<=PLAYER-RECOVERY
    assert boot[0]==recovery[0]==0xe9 and boot[12:14]==recovery[12:14]==bytes(2)
    assert b"LAB: VERIFIED" in recovery
    assert [struct.unpack_from("<HBBII",table,n*32) for n in range(5)] == [
        (0x50aa,1,2,0x9000,0x4000), (0x50aa,1,0,0xd000,0x2000),
        (0x50aa,1,1,0xf000,0x1000), (0x50aa,0,0,RECOVERY,PLAYER-RECOVERY),
        (0x50aa,0,16,PLAYER,FLASH-PLAYER)]
    digest = sha256(binary).hexdigest()
    optical_entry="optical,data,u8,1\n" if args.optical else ""
    Path("nvs.csv").write_text(
        f"key,type,encoding,value\nmw64,namespace,,\nssid,data,string,{SSID}\npass,data,string,{PASSWORD}\n"
        f"name0,data,string,Recovery Test\nurl0,data,string,http://{HOST}:9000/lab.mp3\n"
        f"volume,data,u8,42\nprofile,data,u8,2\n{optical_entry}lab_ota,namespace,,\nboard,data,string,{args.board}\n"
        f"length,data,u32,{len(binary)}\npin,data,hex2bin,{digest}\n")
    subprocess.run([sys.executable, "-m", "esp_idf_nvs_partition_gen", "generate",
                    "nvs.csv", "nvs.bin", "0x4000"], stdout=subprocess.DEVNULL, check=True)
    state = bytearray(b"\xff"*FLASH)
    for offset, blob in [(0x1000,boot),(0x8000,table),(0x9000,Path("nvs.bin").read_bytes()),(RECOVERY,recovery)]:
        state[offset:offset+len(blob)] = blob
    if args.previous:
        previous = candidate(args.previous,args.board)
        assert binary!=previous
        state[PLAYER:PLAYER+len(previous)] = previous
    assert len(state)==FLASH
    Path("test.bin").write_bytes(state)
    print("Layout",args.board,"recovery",len(recovery),"player",len(binary),"headroom",FLASH-PLAYER-len(binary))
    return state


def recover(cmd, args, data, mode, marker):
    logfile=Path(mode+".log")
    with socket.socket() as host, logfile.open("xb") as log:
        host.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1)
        host.bind((HOST,8099))
        host.listen(1)
        host.settimeout(.2)
        p=subprocess.Popen(cmd+["--save-state"],stdout=log,stderr=subprocess.STDOUT,stdin=subprocess.DEVNULL)
        try:
            end=time.monotonic()+70
            while time.monotonic()<end:
                try:
                    sock,peer=host.accept()
                    break
                except socket.timeout:
                    if p.poll() is not None or any(x in logfile.read_bytes() for x in
                            [b"LAB: MEMORY",b"LAB: WIFI",b"LAB: WRONG PLAN",b"Guru Meditation"]):
                        raise RuntimeError(logfile.read_bytes()[-900:])
            else:
                raise TimeoutError(logfile.read_bytes()[-900:])
            with sock:
                sock.settimeout(120)
                assert peer[0]==RADIO
                tag=(args.board+"\0").encode()
                assert sock.recv(len(tag),socket.MSG_WAITALL)==tag
                sock.sendall(struct.pack(">I",len(data) if mode!="oversize" else FLASH))
                if mode!="oversize":
                    if mode=="corrupt":
                        data=bytearray(data)
                        data[12345]^=1
                    sock.sendall(data[:32768] if mode in ("truncated","reentry") else data)
            deadline=time.monotonic()+85
            while time.monotonic()<deadline:
                messages=logfile.read_bytes()
                if marker in messages:
                    break
                if p.poll() is not None or any(x in messages for x in
                    [b"LAB: WRITE FAILED",b"LAB: REJECTED",b"Guru Meditation",b"abort()"]):
                    raise RuntimeError(messages[-800:])
                time.sleep(.025)
            else:
                raise TimeoutError(logfile.read_bytes()[-800:])
        finally:
            if p.poll() is None:
                p.terminate()
            p.wait(timeout=15)
    assert b"LAB: RECOVERY" in logfile.read_bytes()
    raw=Path("test.bin").read_bytes()
    assert len(raw)==FLASH
    return raw


def verify_boot(cmd, args):
    from peripherals import Fixture
    from bridge import Bridge
    pins=Fixture(args.board=="muse-luxe")
    server=ThreadingHTTPServer((HOST,9000),LabHTTP)
    server.icy=False
    server.audio={"/lab.mp3":tone(997)}
    if args.optical:
        from optical import OpticalFixture, stereo_stations
        pins=OpticalFixture()
        stereo_stations(server)
    server.requests=[]
    worker(server.serve_forever)
    with open("player.log","xb") as log:
        p=subprocess.Popen(cmd+["--cosim-tcp","127.0.0.1:5604","--uart-tcp","127.0.0.1:5605","--save-state"],
                           stdin=subprocess.DEVNULL, stdout=log,stderr=subprocess.STDOUT)
        serial=None
        try:
            worker(pins.attach)
            serial=Bridge()
            pins.check_tone({},997,"after-ota",timeout=60)
            pins.check_board()
            s=api()
            Path("after-ota.json").write_text(json.dumps(s,indent=2))
            assert s["board"]==args.board
            if args.optical:
                assert s["optical"] and s["optical_active"]
                print("PASS stored optical output remains selected after OTA")
            assert s["audio"]["volume"]==42 and s["audio"]["profile"]==2
            assert s["audio"]["station"]=="Recovery Test" and "/lab.mp3" in server.requests
            if not args.quick:
                api("/config.json",expected=403,action="lab-recovery")
                serial.http("/config.json",action="lab-recovery")
        finally:
            if p.poll() is None:
                p.terminate()
            p.wait(timeout=15)
            if serial:
                serial.close()
            server.shutdown()
            server.server_close()
    print("PASS boot into player, preserved Wi-Fi, station, volume, profile and stereo signal")


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--lab",type=Path,default=LAB)
    parser.add_argument("--recovery",type=Path,required=True,help="PlatformIO recovery_lab build directory")
    parser.add_argument("--board",choices=["muse-luxe","mangacast-wrover"],required=True)
    parser.add_argument("--image",type=Path,required=True)
    parser.add_argument("--previous",type=Path,help="Optional different lab image from the same model")
    parser.add_argument("--output",type=Path,required=True)
    parser.add_argument("--quick",action="store_true",help="Successful download and cold boot only")
    parser.add_argument("--optical",action="store_true",help="MnCast only, preserve and test GPIO4 playback")
    args=parser.parse_args()
    if args.optical and args.board!="mangacast-wrover":
        parser.error("--optical requires MnCast")
    if not __debug__ or socket.if_nameindex()!=[(1,"lo")]:
        raise SystemExit("Require assertions and a new isolated namespace. Run via unshare -Urn.")
    for key in ("lab","image","previous","recovery"):
        path=getattr(args,key)
        if path:
            setattr(args,key,path.resolve(strict=True))
    sys.path.insert(0,str(args.lab/"esp-emu-src/tools"))
    args.output.mkdir(parents=True,exist_ok=False)
    os.chdir(args.output)
    binary=candidate(args.image,args.board)
    start=prepare(args,binary)
    for line in ("link set lo up","tuntap add dev muse-lab mode tap",
                 "addr add 10.89.0.1/24 dev muse-lab","link set muse-lab up"):
        subprocess.run(["ip",*line.split()],check=True)
    cmd=[args.lab/"esp-emu-1.4.0-x86_64-unknown-linux-gnu/esp-emu","--chip","esp32",
         "--firmware","test.bin","--psram-size","4M","--wifi-auth","wpa2-psk",
         "--wifi-ssid",SSID,"--wifi-password",PASSWORD,"--net","tap,ifname=muse-lab,net=10.89.0.0/24",
         "--batch-size","30000","--timeout","240s"]
    if not args.quick:
        for mode in ("oversize","truncated","corrupt"):
            rejected=recover(cmd,args,binary,mode,b"LAB: REJECTED")
            assert rejected[PLAYER:]==start[PLAYER:] and rejected[DATA]==start[DATA]
            assert rejected[:0x9000]==start[:0x9000] and rejected[RECOVERY:PLAYER]==start[RECOVERY:PLAYER]
            print("PASS",mode,"rejected before erasing player")
        cut=recover(cmd,args,binary,"cut",b"LAB: WRITING")
        assert cut[PLAYER:PLAYER+0x100000]==binary[:0x100000]
        assert cut[PLAYER+0x200000:] == start[PLAYER+0x200000:]
        assert cut[DATA]==start[DATA] and cut[RECOVERY:PLAYER]==start[RECOVERY:PLAYER]
        print("PASS actual interruption after 1 MiB, recovery still selected")
    done=recover(cmd,args,binary,"install",b"LAB: VERIFIED")
    assert done[:0x9000]==start[:0x9000] and done[RECOVERY:PLAYER]==start[RECOVERY:PLAYER]
    assert done[DATA]!=start[DATA] and done[PLAYER:PLAYER+len(binary)]==binary
    assert done[NVS]==start[NVS]
    print("PASS SHA-256, full readback, preserved NVS, OTA selector written")
    verify_boot(cmd,args)
    if not args.quick:
        selected=Path("test.bin").read_bytes()
        assert selected[DATA]==bytes([255])*8192 and selected[PLAYER:]==done[PLAYER:]
        # A second download must go through Recovery. Deliberately abort
        # this last transfer so the working app is left byte-for-byte intact.
        attempted=recover(cmd,args,binary,"reentry",b"LAB: REJECTED")
        assert attempted[PLAYER:]==done[PLAYER:] and attempted[DATA]==selected[DATA]
        print("PASS LAN denied, serial lab request selected Recovery, second cold boot and short download")
    print("PASS",args.board,"isolated 4 MiB Recovery lab")


if __name__=="__main__":
    main()
