"""Run in isolated Linux network namespace only. Synthetic data, never a device dump."""
from layout import *
from pathlib import Path
import time,subprocess,socket,sys,json,http.client,contextlib,threading
web,build,seed,emu=map(Path,sys.argv[1:5])
rec=Path(__file__).resolve().parents[1]
def legacy(name):
    raw=bytearray(FF*SIZE)
    for pos,f in [(0,'bootloader.bin'),(T,'partitions.bin'),(SEL,'boot_app0.bin'),(OLD_APP,name)]:
        install(raw,pos,(web/f).read_bytes())
    check(len(seed.read_bytes())==917504,'fixture')
    install(raw,OLD_FS,seed.read_bytes())
    return bytes(raw)

@contextlib.contextmanager
def boot(tag,mem,net=False):
    fn=Path(tag+'.bin')
    log=Path(tag+'.log')
    fn.write_bytes(mem)
    io=['--net','tap,ifname=muse-lab,net=10.89.0.0/24','--wifi-auth','wpa2-psk','--wifi-fw-ap-password','museradio'] if net else ['--net','user,net=10.0.2.0/24']
    with log.open('wb') as out:
        proc=subprocess.Popen([str(emu),'--chip','esp32s3','--firmware',str(fn),'--psram-size','8M','--i2c-dev','0:0x10',*io,'--cosim-tcp','127.0.0.1:5604','--control-tcp','127.0.0.1:5564','--batch-size','50000','--timeout','210s'],stdin=subprocess.DEVNULL,stdout=out,stderr=subprocess.STDOUT)
        def until(token,timeout=40):
            start=time.monotonic()
            while time.monotonic()-start<timeout:
                try:
                    with log.open('rb') as current:s=current.read(256*1024)
                except OSError as err:
                    if err.errno!=61:raise
                    time.sleep(.1)
                    continue
                if token.encode() in s:
                    print('BOOT',tag,token,flush=True)
                    return
                if proc.poll()!=None or b'Guru Meditation' in s:break
                time.sleep(.15)
            raise RuntimeError(tag+' missing '+token+' '+str(s[-420:]))
        try:yield until
        finally:
            if proc.poll() is None:
                proc.terminate()
                try:proc.wait(timeout=4)
                except subprocess.TimeoutExpired:proc.kill();proc.wait()
def network():
    for step in ['link set lo up','tuntap add dev muse-lab mode tap','addr add 10.89.0.1/24 dev muse-lab','link set muse-lab up']:
        subprocess.run(['ip',*step.split()],check=True)
if sys.argv[5]=='old':
    for name in ['firmware.bin','squeezelite-beta22.bin']:
        mem=bytearray(legacy(name))
        install(mem,SEL,FF*8192)
        install(mem,BOOT,b'\x10'*71711)
        install(mem,FS,mem[OLD_FS:OLD_APP])
        with boot('old-'+name,mem) as until:until('Loaded app from partition at offset 0x400000')
    install(mem,T,FF*4096)
    with boot('losttable',mem) as until:until('partition table')
    sys.exit(0)

def request(path,body=None,expect=200,timeout=120):
    c=http.client.HTTPConnection('10.89.0.2',80,timeout=timeout)
    try:
        c.request('GET' if body is None else 'POST',path,body,{'X-Muse-Recovery':'1','Content-Type':'application/octet-stream'})
        resp=c.getresponse()
        data=resp.read()
        check(resp.status==expect,str(resp.status)+' '+str(data[:100]))
        return data
    finally:c.close()
def dump(name):
    target=Path(name+'.raw').resolve()
    with socket.create_connection(('127.0.0.1',5564),timeout=10) as c:
        c.sendall(('read-region 0 0x800000 '+str(target)+'\n').encode())
        answer=c.recv(320)
    check(target.is_file() and target.stat().st_size==SIZE,str(answer))
    return target.read_bytes()
network()
if sys.argv[5]=='github':
    lab=list(assets(web,Path(sys.argv[6]),rec,True))
    lab[3]=(build/'firmware.bin').read_bytes()
    check(b'10.89.0.1:8088' not in lab[3],'fixture served as release')
    images=tuple(lab)
else:
    images=assets(web,build,rec,True) if sys.argv[5]=="controls" else assets(web,build,rec)
loader,old,sel,p,r,t=images
print('Player, recovery bytes:',len(p),len(r))
def proof(mem,start,expected):
    check(mem[:T]==start[:T] and mem[0x9000:SEL]==start[0x9000:SEL],'loader/NVS changed')
    if expected=='old':
        check(mem[OLD_FS:]==start[OLD_FS:],'old settings or player damaged')
    else:
        check(mem[FS:APP]==start[OLD_FS:OLD_APP],'moved settings damaged')
        check(mem[BOOT:BOOT+len(r)]==r,'recovery damaged')
        if expected=='player':check(mem[APP:APP+len(p)]==p,'incomplete player')
def model(raw):
    # Markers allow a preservation check even where the synthetic donor was blank.
    m=bytearray(raw)
    m[0x9000:SEL]=bytes(range(256))*80
    m[0x3f0000:OLD_APP]=bytes(range(256))*256
    start=bytes(m)
    cases=0
    for name,pos,content in steps(start,images):
        before=bytes(m)
        block=sector(content)
        for k in range(0,len(block),4096):
            # Erase interrupted, then a short write into the sector.
            off=pos+k
            m[off:off+4096]=FF*4096
            for n in (0,113):
                m[off:off+n]=block[k:k+n]
                expected='old' if name in ('rescue','settings','clear') else ('player' if name=='select' else 'recovery')
                proof(m,start,expected)
                if name=='table':
                    copy=bytearray(m)
                    install(copy,T,start[T:T+4096])
                    check(copy==before,'table replay failed')
                cases+=1
            m[off:off+4096]=block[k:k+4096]
    proof(m,start,'player')
    # Full reverse migration in ROM. Restore the original app and settings before the table.
    for a,b in [(BOOT,SIZE),(SEL,BOOT),(0x9000,SEL),(T,0x9000)]: install(m,a,start[a:b])
    check(m==start,'rollback failed')
    print('PASS sector faults',cases,'including two table replays and exact rollback')
def stage(raw,through):
    m=bytearray(raw)
    for name,pos,content in steps(raw,images):
        install(m,pos,content)
        if name==through:return m
    raise ValueError(through)
if sys.argv[5]=='cuts':
    for fw in ['firmware.bin','squeezelite-beta22.bin']:
        raw=legacy(fw)
        model(raw)
        init=stage(raw,'table')
        saved=bytes(init)
        install(init,T,t[:1])
        with boot('torn-'+fw,init) as until:until('Failed to verify partition table')
        # Replay the verified full backup from a torn migration, then boot it.
        for a,b in [(BOOT,SIZE),(SEL,BOOT),(0x9000,SEL),(T,0x9000)]:install(init,a,raw[a:b])
        check(init==raw,'restore mismatch')
        with boot('restore-'+fw,init) as until:until('Loaded app from partition at offset 0x400000')
        with boot('beforeplayer-'+fw,saved) as until:until('RESCUE Ready')
    for count in (53,len(p)//2,len(p)-16,len(p)):
        mem=bytearray(saved)
        install(mem,APP,p[:count])
        with boot('cut-'+str(count),mem) as until:until('RESCUE Press VOL' if count==len(p) else 'RESCUE Ready')
    for count in (7,32):
        mem=stage(raw,'player')
        install(mem,SEL,sel[:count])
        with boot('selector-'+str(count),mem) as until:until('Loaded app from partition at offset 0x300000' if count==32 else 'RESCUE Press VOL')
    mem=stage(raw,'select')
    mem[APP+200000]^=1
    with boot('rejected',mem) as until:until('RESCUE Ready')
    print('PASS migration cuts')
    sys.exit(0)

def player_test(mem,name):
    with boot(name,mem,True) as until:
        until('Loaded app from partition at offset 0x300000')
        end=time.monotonic()+70
        while time.monotonic()<end:
            try:
                state=json.loads(request('/api/system',timeout=5))
                check(state['layout']=='B' and 'squeezelite-b' in state['firmware'],'wrong player')
                html=request('/system?presets=1').decode()
                check('Lab FM' in html and '?custom=1' in html and 'Custom' in html,'station loss')
                print('PASS',name,'system API, STA wifi, presets, custom URL')
                return
            except OSError:time.sleep(.4)
        raise TimeoutError(name)

if sys.argv[5]=='players':
    for fw in ['firmware.bin','squeezelite-beta22.bin']:
        player_test(stage(legacy(fw),'select'),'new-'+fw)
    sys.exit(0)



if sys.argv[5]=='button':
    sys.path.insert(0,str(emu.parents[1]/'esp-emu-src/tools/cosim_tcp'))
    import wire
    def click():
        c=wire.connect(5604)
        wire.send(c,wire.register('vol',wire.gpio_claim(1<<48)))
        wire.send(c,wire.gpio_drive(0,48,0))
        return c
    ready=stage(legacy('squeezelite-beta22.bin'),'select')
    with boot('hold-vol',ready,True) as until:
        with click():
            until('RESCUE Press VOL',60)
            m=dump('aftervol')
            check(m[SEL:BOOT]==FF*8192,'selector not cleared')
    with boot('release-vol',m) as until:
        until('RESCUE Press VOL')
        time.sleep(1)
        with click():
            until('RESCUE Verified. Starting Muse Radio',12)
            returned=dump('afterclick')
            check(returned[SEL:BOOT]!=FF*8192,'selector not updated')
    player_test(returned,'after-vol')
    sys.exit(0)

if sys.argv[5] in ('github','controls'):
    from github_lab import exercise
    exercise(globals())
    sys.exit(0)

if sys.argv[5]!='upload':raise ValueError(sys.argv[5])
test=assets(web,Path(sys.argv[6]),rec,True)
p=test[3]
raw=legacy('squeezelite-beta22.bin')
mem=stage(raw,'player')
install(mem,BOOT,test[4])
install(mem,APP,p)
def rescue_status():
    # The log banner can precede reachability on a fresh TAP connection.
    # Retry only the read-only readiness probe, never the upload or return.
    deadline=time.monotonic()+25
    while True:
        try:
            return json.loads(request('/status',timeout=4))
        except (OSError,http.client.RemoteDisconnected):
            if time.monotonic()>=deadline: raise
            time.sleep(.4)

def validate(m,base):
    check(m[:0x9000]==base[:0x9000] and m[BOOT:APP]==base[BOOT:APP],'out-of-bounds flash')
def intact(m,base):
    validate(m,base)
    check(m[SEL:BOOT]==base[SEL:BOOT] and m[APP:]==base[APP:],'modified before validation')
with boot('reject',mem,True) as until:
    until('RESCUE Press VOL')
    check(rescue_status()['valid'] and b'Recovery' in request('/'),'bad status')
    request('/install',p[:50],400)
    request('/install',p[:-1]+bytes([p[-1]^1]),400)
    intact(dump('wrong-file'),mem)
    with socket.create_connection(('10.89.0.2',80),timeout=10) as c:
        c.sendall(('POST /install HTTP/1.1\r\nHost: muse\r\nX-Muse-Recovery: 1\r\nContent-Length: %d\r\n\r\n'%len(p)).encode()+p[:45000])
        time.sleep(.5)
        intact(dump('rx-stop'),mem)
    print('PASS wrong size, wrong hash, interrupted HTTP, player unchanged')
# Starting from a damaged app ensures data really changes during reprogramming.
install(mem,APP,FF*0x500000)
with boot('interrupt',mem,True) as until:
    until('RESCUE Ready')
    check(not rescue_status()['valid'],'empty player accepted')
    request('/return',b'',400)
    def send():
        try:request('/install',p)
        except (ConnectionError,OSError,http.client.HTTPException):pass
    th=threading.Thread(target=send,daemon=True)
    th.start()
    until('RESCUE wrote 524288',145)
    cut=dump('power-loss')
    validate(cut,mem)
    check(cut[SEL:BOOT]==mem[SEL:BOOT] and cut[APP:APP+100000]==p[:100000] and cut[APP+len(p)-32:APP+len(p)]!=p[-32:],'not a mid-write snapshot')
    print('PASS actual interrupted flash snapshot')
th.join(4)
with boot('repair',cut,True) as until:
    until('RESCUE Ready')
    check(not rescue_status()['valid'],'torn image accepted')
    print(request('/install',p,timeout=185))
    good=dump('completed')
    validate(good,mem)
    check(good[APP:APP+len(p)]==p and good[SEL:BOOT]!=mem[SEL:BOOT],'invalid final image')
    print('PASS verified upload after power failure')
player_test(good,'recovered')
