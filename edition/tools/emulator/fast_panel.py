"""Offline desktop preview using the S3 menu models, renderer and Font 2."""
import argparse
import ctypes
import os
from pathlib import Path
import subprocess
import tempfile
import time
import tkinter as tk

from PIL import Image, ImageDraw, ImageEnhance
from emu_panel import FrontPanel, EDITION, HERE, ADC, RELEASED

PLAY, SETTINGS, LMS, STATIONS, NOTICE, WIFI = range(6)
UP, DOWN, SELECT, BACK, HOME = range(5)
PRESETS = ("Lab FM", "RFI Monde", "Custom")
SOURCES = ("Internet Radio", "USB Audio", "Squeezelite")


def compile_ui():
    radio = EDITION / "targets/muse-radio"
    src = radio / "RadioV01"
    libs = radio / "libraries"
    include = [HERE.parent / "lms-view-sim", src, libs / "TFT_eSPI/Fonts", libs / "ArduinoJson/src", libs / "QRCode/src"]
    code = [HERE / "fast_ui.cpp"] + [src / (name + ".cpp") for name in
                                    ("SettingsMenu", "ListViewDraw", "UiTheme", "LmsBrowser")]
    cache = Path.home() / ".cache/muse-radio"
    cache.mkdir(parents=True, exist_ok=True, mode=0o700)
    lib = cache / "b61-menu.so"
    deps = code + [HERE/"wifi_canvas.h",libs/"QRCode/src/qrcodeR.c",libs/"QRCode/src/qrcodeR.h",include[0]/"TFT_eSPI.h", libs/"TFT_eSPI/Fonts/Font16.c"]
    deps += [src/(name+".h") for name in ("MuseEqualizer","MuseRoom","MuseRoomPanel","MuseCalibration","MuseIdle","SettingsMenu","UiTheme","LmsBrowser","ListView","PlaybackLayout","MuseVu","MuseWifiSetup","MuseWifiView")]
    deps += [src/"MuseTour.h",src/"MuseTourView.h",src/"MuseMultiroom.h"]
    if not lib.exists() or any(p.stat().st_mtime_ns > lib.stat().st_mtime_ns for p in deps):
        with tempfile.TemporaryDirectory(dir=cache) as tmp:
            out = Path(tmp) / lib.name
            qr = Path(tmp)/"qr.o"
            subprocess.run(["gcc","-O2","-fPIC","-c",libs/"QRCode/src/qrcodeR.c","-o",qr],check=True)
            subprocess.run(["g++", "-std=c++17", "-O2", "-shared", "-fPIC",
                            *("-I"+str(path) for path in include), *code, qr, "-o", out], check=True)
            os.replace(out, lib)
    ui = ctypes.CDLL(str(lib))
    ui.get_title.restype = ctypes.c_char_p
    for func in (ui.open_settings, ui.check_tap, ui.input_key, ui.preset, ui.render, ui.wifi_draw, ui.wifi_home, ui.wifi_reset, ui.show_guide, ui.guide_frame):
        func.restype = None
    return ui


class FastPanel(FrontPanel):
    def __init__(self, args):
        self.ui = compile_ui()
        self.reveal = False
        self.wifi = ctypes.create_string_buffer(320*240*3)
        self.meters = ctypes.create_string_buffer(136*52*3)
        self.body = ctypes.create_string_buffer(320*196*3)
        frames = EDITION / "docs/guide/b35"
        self.playback = Image.open(frames/"playback.png").convert("RGB")
        self.base = Image.open(frames/"settings.png").convert("RGB")
        self.volume = 64
        self.mute = False
        self.check_at = None
        self.hold_timer = None
        self.consumed = False
        self.last = time.monotonic()
        self.make_window(args, offline=True)
        self.root.title("Muse Radio B61  •  Fast UI  •  Offline")
        if getattr(args, "guide", False):
            self.ui.show_guide()
        self.draw()

    def open_settings(self):
        if self.ui.get_page() != SETTINGS:
            self.ui.open_settings()
            self.last = time.monotonic()
            self.draw()

    def send(self, line):
        op, *values = line.split()
        n = int(values[0])
        self.last = time.monotonic()
        if self.ui.get_page()==WIFI:
            if op=="adc" and n==ADC["check"]:
                self.ui.check_tap()
            elif op=="adc" and n!=RELEASED:
                self.ui.preset([ADC["b1"],ADC["b2"],ADC["b3"]].index(n))
            elif op=="turn" and n in (6,7):
                self.ui.input_key(DOWN if n==7 else UP)
            elif op=="pin" and n==45 and values[1]=="0":
                self.ui.input_key(SELECT)
            elif op=="pin" and n==48:
                self.reveal = values[1]=="0"
            self.draw()
            return
        if op == "adc":
            if n == ADC["check"]:
                if self.check_at is None:
                    self.check_at = self.last
                    self.consumed = False
                    self.hold_tick()
                return
            if n == RELEASED:
                if self.check_at is None:
                    return
                elapsed = self.last - self.check_at
                self.check_at = None
                if self.hold_timer:
                    self.root.after_cancel(self.hold_timer)
                    self.hold_timer = None
                if not self.consumed:
                    if elapsed >= 1.2:
                        self.open_settings()
                    else:
                        self.ui.check_tap()
            else:
                self.ui.preset([ADC["b1"],ADC["b2"],ADC["b3"]].index(n))
        elif op == "turn":
            if n in (6,7):
                self.ui.input_key(DOWN if n == 7 else UP)
            else:
                self.volume = max(0,min(100,self.volume+(1 if n == 42 else -1)))
                self.mute = False
        elif op == "pin":
            if values[1] == "1":
                return
            if n == 45:
                self.ui.input_key(SELECT)
            elif n == 48:
                self.mute = not self.mute
        self.draw()

    def hold_tick(self):
        if self.check_at is None:
            return
        left = 1.2 - (time.monotonic()-self.check_at)
        if left <= 0:
            self.hold_timer = None
            self.consumed = True
            self.open_settings()
            return
        self.canvas.itemconfig(self.hint,text=f"CHECK   {left:.1f} s")
        self.hold_timer = self.root.after(min(80, max(1, int(1000*left))), self.hold_tick)

    def refresh(self):
        if self.ui.get_page()==WIFI:
            if self.ui.wifi_page()==6 and time.monotonic()-self.last>=1.8:
                self.ui.check_tap()
            elif self.ui.wifi_page()==0 and time.monotonic()-self.last>=60:
                self.ui.check_tap()
            elif time.monotonic()-self.last>=180:
                self.ui.wifi_reset()
                self.reveal=False
                self.last=time.monotonic()
            self.draw()
        elif self.ui.tour_page()>=0 and time.monotonic()-self.last < 60:
            self.draw()
        elif self.ui.get_page()!=PLAY and time.monotonic()-self.last >= 30:
            if self.ui.get_page()==SETTINGS:
                self.ui.input_key(HOME)
            elif self.ui.get_page()==LMS:
                self.ui.preset(1)
            else:
                self.ui.input_key(BACK)
            self.draw()
        if self.ui.get_page()==PLAY and self.ui.render_vu(self.meters,int(time.monotonic()*1000)%100000):
            self.draw()
        self.root.after(150,self.refresh)

    def draw(self):
        page, source = self.ui.get_page(), self.ui.get_source()
        img = (self.playback if page == PLAY else self.base).copy()
        label = "Hold CHECK for 1.2 seconds"
        pen = ImageDraw.Draw(img)
        if page == WIFI:
            phase=min(51,int((time.monotonic()-self.last)/0.23))
            self.ui.wifi_draw(self.wifi,phase,self.reveal)
            img=Image.frombytes("RGB",(320,240),self.wifi.raw)
            label="Wi-Fi demo  /  Use sample text only"
        elif page != PLAY:
            self.ui.guide_frame(int(time.monotonic()/0.3))
            self.ui.render(self.body)
            img.paste(Image.frombytes("RGB",(320,196),self.body.raw),(0,24))
            label = "1 Exit    2 Select    3 Back"
            if page != SETTINGS:
                pen.rectangle((0,220,319,239),fill="black")
                label = "1 Home    2 Now Playing    3 Back" if page==LMS else "Press dial to select"
                pen.text((160,231),label,fill="#acacac",anchor="mm")
        elif source or self.ui.get_station():
            pen.rectangle((0,24,319,219),fill="black")
            text = PRESETS[self.ui.get_station()] if not source else SOURCES[source]
            pen.text((160,110),text,fill="white",anchor="mm",font_size=22)
            pen.text((160,145),"Offline preview",fill="#a0a9ba",anchor="mm",font_size=13)
        if page==PLAY and self.ui.render_vu(self.meters,int(time.monotonic()*1000)%100000):
            img.paste(Image.frombytes("RGB",(136,52),self.meters.raw),(12,72))
        if source and page!=WIFI:
            pen.rectangle((40,0,279,23),fill="black")
            pen.text((160,12),SOURCES[source],fill="#57adff",anchor="mm",font_size=13)
        bright = self.ui.get_brightness()
        if bright < 100:
            img = ImageEnhance.Brightness(img).enhance(bright/100)
        if self.scale != 1:
            img = img.resize((320*self.scale,240*self.scale), Image.Resampling.NEAREST)
        raw = f"P6\n{img.width} {img.height}\n255\n".encode()+img.tobytes()
        if not hasattr(self, "image"):
            self.image = tk.PhotoImage(data=raw,format="PPM")
            self.canvas.itemconfig(self.image_item,image=self.image)
        else:
            self.image.configure(data=raw,format="PPM")
        self.canvas.itemconfig(self.hint,text=label)
        level = "Muted" if self.mute else f"Vol {self.volume}"
        self.canvas.itemconfig(self.status,text=f"Fast UI   /   Offline   /   {SOURCES[source]}   /   {level}")

    def quit(self):
        self.root.destroy()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--scale",type=int,choices=[1,2,3],default=2)
    parser.add_argument("--settings",action="store_true")
    parser.add_argument("--guide",action="store_true",help="Preview the first-use button guide")
    FastPanel(parser.parse_args()).root.mainloop()
