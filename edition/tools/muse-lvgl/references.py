"""Capture the unmodified B61 fast panel off-screen, using its fake networks only."""
import ctypes
import io
import sys
import time
from pathlib import Path
from unittest.mock import Mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'emulator'))
from fast_panel import FastPanel, compile_ui, EDITION, Image, DOWN, SELECT

out = Path(sys.argv[1])
out.mkdir(parents=True, exist_ok=True)
panel = FastPanel.__new__(FastPanel)
panel.ui = ui = compile_ui()
panel.image = Mock()
panel.canvas = Mock()
panel.hint = panel.status = None
panel.scale = 1
panel.mute = panel.reveal = False
panel.volume = 36
panel.body = ctypes.create_string_buffer(320*196*3)
panel.wifi = ctypes.create_string_buffer(320*240*3)
panel.meters = ctypes.create_string_buffer(136*52*3)
frames = EDITION / 'docs/guide/b35'
panel.playback = Image.open(frames/'playback.png').convert('RGB')
panel.base = Image.open(frames/'settings.png').convert('RGB')

def snap(name):
    panel.last = time.monotonic()
    panel.draw()
    data = panel.image.configure.call_args.kwargs['data']
    with Image.open(io.BytesIO(data)) as frame:
        assert frame.size == (320,240)
        frame.save(out/(name+'.png'))

snap('NoArt')
snap_menu = ['Connections','Screen','Sources','Sleep','Audio','Voice','System',
             'About','AlarmList','Actions','Multi','Tour']
for n in snap_menu+['Menu','GuideLast','Equalizer','Profile','Idle','Word','ClockZone','Calibrating']:
    ui.open_settings()
    if n != 'Menu':
        target, down, extra = {
            'GuideLast': ('Tour',5,False), 'Equalizer': ('Audio',8,False),
            'Profile': ('Audio',0,True), 'Idle': ('Screen',4,False),
            'Word': ('Voice',1,False), 'ClockZone': ('Screen',6,False),
            'Calibrating': ('Audio',3,True)
        }.get(n,(n,0,False))
        for _ in range(snap_menu.index(target)):
            ui.input_key(DOWN)
        ui.input_key(SELECT)
        for _ in range(down):
            ui.input_key(DOWN)
        if extra:
            ui.input_key(SELECT)
    snap(n)
ui.wifi_home()
snap('Wireless')
ui.input_key(SELECT)
snap('WifiNetworks')
ui.input_key(SELECT)
snap('WifiPass')