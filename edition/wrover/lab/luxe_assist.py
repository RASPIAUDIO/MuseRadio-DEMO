"""Disposable ESP-EMU network only. No connection to a household or real microphone."""
import os,subprocess,time
from pathlib import Path
import numpy as np

def exercise(pins,bridge,api,wait,radio):
    def usb(mode):
        return bridge.http('/config.json',action='assist',mode=mode)
    def state():
        return api()['assist']
    def wait_voice(pred,timeout=45):
        return wait(lambda s:pred(s['assist']),timeout)['assist']
    def reply(mark,previous):
        result=wait_voice(lambda a:a['replies']>previous and a['phase']==0)
        assert not result['errors'] and not result['drops'],result
        assert result['cleared']>=result['sent']>0,result
        # Find the synthetic HA reply in captured stereo output, before resumption.
        for fmt,buf in list(pins.buffers.items()):
            rate,channels,bits=fmt
            start=mark.get(fmt,0)
            pcm=np.frombuffer(bytes(buf[start:]),dtype='<i%d'%(bits//8))[::channels]
            if len(pcm)<4096:continue
            rms=pcm[:len(pcm)//4096*4096].reshape(-1,4096)
            peaks=np.fft.rfft(rms*np.hanning(4096)).__abs__().argmax(axis=1)*rate/4096
            if np.count_nonzero(abs(peaks-660)<9)>=2:
                print('PASS HA reply in I2S',rate,result)
                return
        raise AssertionError('No 660 Hz TTS reply in I2S')
    assert state()['mode']==0
    for mode in range(6):api('/config.json',expected=403,action='assist',mode=mode)
    usb(1)
    key=usb(3).decode()
    assert len(key)==44
    core=Path(__file__).resolve().parents[2]/'recovery/lab/assist_core.py'
    env=dict(os.environ,LAB_KEY=key,LAB_LUXE='1')
    env.pop('PYTHONPATH',None)
    with open('ha-core.log','wb') as log:
        ha=subprocess.Popen([os.environ['MUSE_HA_CORE_PYTHON'],'-u',str(core)],env=env,stdout=log,stderr=log)
    try:
        wait_voice(lambda a:a['ready'],65)
        print('PASS encrypted subscription',state())
        pins.silent=False
        for music in (True,False):
            if not music:
                pins.click()
                wait(lambda s:s['audio']['stopped'])
            mark=pins.mark()
            old=state()
            pins.commands.put([(4,12,False),(2090,12,True)])
            wait_voice(lambda a:a['ptt']>old['ptt'])
            reply(mark,old['replies'])
            assert api()['audio']['stopped']==(not music)
            if music:pins.check_tone(pins.mark(),997,'PTT-resume')
        usb(2)
        for music in (False,True):
            if music:
                pins.click()
                wait(radio)
                pins.check_tone(pins.mark(),997,'wake-before')
            pins.silent=True
            wait_voice(lambda a:a['wake'] and a['sensitivity']==(2 if music else 0),15)
            old=state()
            mark=pins.mark()
            pins.speak=True
            pins.silent=False
            hit=wait_voice(lambda a:a['hits']>old['hits'],55)
            print('PASS local Hey Jarvis',music,hit)
            print('Internal RAM after wake', api()['lms']['ram'])
            pins.silent=True
            pins.speak=False
            # A quiet baseline after the keyword, as on a real request.
            base=wait_voice(lambda a:a['frames']-hit['frames']>=40 and a['phase']==2,12)
            pins.silent=False
            # The CPU emulator need not run in real time. Deliver one full
            # second of command after the keyword at the device sample rate.
            wait_voice(lambda a:a['frames']-base['frames']>=100 and a['phase']==2,18)
            pins.silent=True
            reply(mark,old['replies'])
            assert api()['audio']['stopped']==(not music)
            if music:pins.check_tone(pins.mark(),997,'wake-resume')
        # A silent wake must not send command audio. Disable the microphone
        # while holding PLAY and verify that the pending samples are discarded.
        current=wait_voice(lambda a:a['wake'])
        pins.speak=True
        pins.silent=False
        wait_voice(lambda a:a['hits']>current['hits'],55)
        pins.silent=True
        pins.speak=False
        after=wait_voice(lambda a:a['phase']==0 and a['wake'],35)
        assert after['sent']==current['sent'] and after['replies']==4,after
        assert after['cleared']>current['cleared'],after
        print('PASS no command after silent wake',after)
        usb(4)
        wait_voice(lambda a:a['phase']==1 and a['frames']>after['frames']+20)
        usb(0)
        last=wait_voice(lambda a:not a['mode'] and not a['ready'] and not a['phase'])
        time.sleep(.6)
        assert state()['frames']==last['frames']
        assert last['sent']==current['sent']>0 and last['replies']==4
        assert last['cleared']>after['cleared'],last
        assert not last['errors'] and not last['fault'] and not last['drops'], last
        wait(radio)
        pins.check_tone(pins.mark(),997,'cancel-resume')
        print('PASS USB off and four HA turns',last)
    finally:
        try:
            try:print('Assist final',state(),'rx',pins.rx)
            except OSError:print('Assist network unavailable at teardown')
        finally:
            ha.terminate()
            try:ha.wait(timeout=6)
            except subprocess.TimeoutExpired:ha.kill();ha.wait()
