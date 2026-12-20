"""Radio buttons and two-stage signed OTA on isolated ESP32-S3 emulation."""
from layout import *
from pathlib import Path
import contextlib,json,sys,time,threading
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer

def exercise(env):
    boot,request,dump,rec,emu,web,legacy,stage=[env[k] for k in ('boot','request','dump','rec','emu','web','legacy','stage')]
    fixture,assets_dir=map(Path,sys.argv[6:8])
    test=assets(web,fixture,rec,True)
    if sys.argv[5]=='github':
        seed=env['seed'].read_bytes()
        check(all(value in seed for value in (b'Lab FM',b'Custom',b'?custom=1')),
              'Use the synthetic station list from edition/tools/bench-muse-radio-art.py --seed')
    if sys.argv[5]=='controls':
        card=bytes(121)
        blob=b''
    else:
        card=(assets_dir/'muse-b.v1').read_bytes()
        blob=(assets_dir/'muse-radio-b.bin').read_bytes()
        check(len(card)==121 and card[:8]==b'MUSE-S3B' and card[16:48]==sha256(blob).digest() and env['p']==blob,'release fixture')
    revision=int.from_bytes(card[8:12],'little')
    if sys.argv[5]!='controls':
        check(24<=revision<=999999 and int.from_bytes(card[12:16],'little')==len(blob),'release number or size')
        check(f'2.0-squeezelite-b{revision}\0'.encode() in blob,'mismatched release version')
        print('Testing signed release B'+str(revision),flush=True)
    sys.path.insert(0,str(emu.parents[1]/'esp-emu-src/tools/cosim_tcp'))
    import wire
    class GitHub(BaseHTTPRequestHandler):
        count=0
        mode='good'
        def log_message(self,*a):pass
        def do_GET(self):
            if self.path=='/releases/latest/download/muse-b.v1':
                if self.mode=='missing':
                    self.send_error(404)
                    return
                body=card
                if self.mode=='invalid':body=body[:58]+bytes([body[58]^1])+body[59:]
            elif self.path==f'/releases/download/muse-b-{revision}/muse-radio-b.bin':
                type(self).count+=1
                self.send_response(302)
                self.send_header('Location','http://10.89.0.1:8088/asset')
                self.send_header('Content-Length','0')
                self.end_headers()
                return
            elif self.path=='/asset':
                body=blob if self.mode!='badblob' else blob[:-1]+bytes([blob[-1]^1])
            else: self.send_error(404);return
            self.send_response(200)
            self.send_header('Content-Length',str(len(body)))
            self.end_headers()
            self.wfile.write(body)
    def state():
        return json.loads(request('/api/system',timeout=6))
    def status(what,after=55):
        end=time.monotonic()+after
        last={}
        while time.monotonic()<end:
            try:
                last=state()
                if last.get('update')==what:
                    if what=='available':
                        check(last.get('update_version')==revision,'unexpected release offered')
                    print('STATE',what,'vol',last['audio']['volume'],flush=True)
                    return last
            except OSError:pass
            time.sleep(.5)
        raise TimeoutError((what,last.get('update'),last.get('update_http')))
    def pins():
        c=wire.connect(5604)
        wire.send(c,wire.register('panel',wire.gpio_claim((1<<48)|(1<<45))))
        for k in [45,48]:wire.send(c,wire.gpio_drive(0,k,1))
        time.sleep(.3)
        return c
    def press(c,k,hold=.33):
        wire.send(c,wire.gpio_drive(0,k,0));time.sleep(hold)
        wire.send(c,wire.gpio_drive(0,k,1));time.sleep(.65)
    mem=stage(legacy('squeezelite-beta22.bin'),'select')
    # stage() installed the candidate. A smaller fixture must leave no candidate
    # bytes in the unused tail, or an interrupted write can appear complete.
    mem[APP:SIZE]=FF*(SIZE-APP)
    install(mem,BOOT,test[4]);install(mem,APP,test[3])
    if blob:
        check(mem[APP+len(blob)-32:APP+len(blob)]!=blob[-32:],'candidate tail in baseline')
    which=sys.argv[8] if len(sys.argv)>8 else 'all'
    with ThreadingHTTPServer(('10.89.0.1',8088),GitHub) as server:
        threading.Thread(target=server.serve_forever,daemon=True).start()
        if sys.argv[5]=='controls':
            with boot('controls',mem,True):
                v=status('invalid')['audio']['volume']
                with pins() as c:
                    press(c,48)
                    check(state()['audio']['volume']==0,'button mute')
                    muted=dump('ctrl-mute')
            with boot('ctrl-reboot',muted,True):
                check(status('invalid')['audio']['volume']==0,'mute persisted')
                with pins() as c:
                    press(c,48)
                    check(state()['audio']['volume']==v,'restore level')
            print('PASS mute reboot and exact volume',v)
            return
        if which in ('all','neg'):
            for mode,expected in [('missing','no_release'),('invalid','invalid')]:
                GitHub.mode=mode
                with boot('gh-'+mode,mem,True):
                    status(expected)
                    check(GitHub.count==0,'unapproved download')
                    check(dump(mode)[APP:]==mem[APP:],'player changed')
            print('PASS absent and forged release')
            if which=='neg':return
        if which in ('all','timeout'):
            GitHub.mode='good'
            with boot('gh-timeout',mem,True):
                status('available',65)
                with pins() as c:
                    press(c,45)
                    status('review',6)
                    status('later',190)
                    check(GitHub.count==0,'download after timeout')
            print('PASS no consent on timeout')
            if which=='timeout':return
        if which in ('all','skip','accept','buttons'):
            GitHub.mode='good'
            if which!='accept':
                with boot('gh-muted',mem,True) as until:
                    status('available',65)
                    with pins() as c:
                        v=status('available')['audio']['volume']
                        check(v>0,'unmuted donor required')
                        press(c,45)
                        status('review',6)
                        press(c,48)
                        status('later',6)
                        check(GitHub.count==0,'download after later')
                        check(state()['audio']['volume']==v,'decline toggled mute')
                        press(c,48)
                        check(state()['audio']['volume']==0,'mute failed')
                        muted=dump('muted')
                        check(muted[APP:]==mem[APP:] and muted[SEL:BOOT]==mem[SEL:BOOT],'write after decline')
                print('PASS physical decline, no binary fetched')
            else: muted=Path('muted.raw').read_bytes()
            if which=='skip':return
            with boot('gh-approval',muted,True) as until:
                status('available',65)
                with pins() as c:
                    check(status('available')['audio']['volume']==0,'mute lost')
                    press(c,45)
                    status('review',7)
                    check(GitHub.count==0,'download before confirmation')
                    time.sleep(1.3)  # let the review paint and debounce
                    press(c,45)
                    time.sleep(1.0)
                    approved=dump('approved')
                    check(approved[SEL:BOOT]==FF*8192,'not selected recovery')
            print('PASS reboot mute and explicit physical approval')
            if which in ('buttons','accept'):return
        else: approved=Path('approved.raw').read_bytes()
        if which in ('all','badblob'):
            GitHub.mode='badblob'
            with boot('gh-badblob',approved,True) as until:
                until('RESCUE download HTTP 200 verified 0',135)
                until('RESCUE Verified. Starting Muse Radio',20)
                back=dump('back')
                check(back[APP:]==mem[APP:] and back[SEL:BOOT]!=FF*8192,'bad image touched installed player')
            print('PASS rejected damaged download and reselected intact player')
            if which=='badblob':return
        if which in ('all','write','retry'):
            GitHub.mode='good'
            if which!='retry':
                with boot('gh-write',approved,True) as until:
                    until('RESCUE wrote 524288',145)
                    cut=dump('ota-cut')
                    check(cut[SEL:BOOT]==FF*8192 and cut[APP:APP+100000]==blob[:100000] and cut[APP+len(blob)-32:APP+len(blob)]!=blob[-32:],'wrong cut')
                print('PASS interrupted signed write')
            else: cut=Path('ota-cut.raw').read_bytes()
            with boot('gh-retry',cut,True) as until:
                until('RESCUE Verified. Starting Muse Radio',185)
                done=dump('ota-done')
                check(done[APP:APP+len(blob)]==blob and done[SEL:BOOT]!=FF*8192,'invalid final player')
                check(done[BOOT:APP]==cut[BOOT:APP],'out of bounds recovery write')
            print('PASS cold retry after power loss')
        else:done=Path('ota-done.raw').read_bytes()
        if which in ('all','write','retry','result'):
            with boot('gh-result',done,True):
                st=status('idle')
                check(st['firmware']==f'2.0-squeezelite-b{revision}' and st['audio']['volume']==0,'version or mute')
                presets=request('/system?presets=1').decode()
                check(all(text in presets for text in ('Lab FM','Custom','?custom=1')),'missing preset or custom URL')
                with pins() as c:
                    press(c,48)
                    restored=state()['audio']['volume']
                    check(restored>0,'unmute')
                    print(f'PASS signed B{revision} boot + mute + unmute',restored)
