#!/usr/bin/env python3
"""The real Muse Radio firmware in Espressif's esp-emu, with its screen and a front panel you can use.

  python3 tools/emulator/emu_panel.py                  RaspiAudio's test library (fake LMS)
  python3 tools/emulator/emu_panel.py --lms HOST:9000  your real LMS: the emulated radio joins it

See README.md next to this file.

Needs the lab from AGENTS.md ("Run the firmware without a radio") in ~/muse-lab
and a firmware build (python firmware.py build muse-radio-s3-squeezelite).
The emulator runs in a private network namespace (unshare -Urn), like RaspiAudio's benches.

Everything you see is drawn by the firmware: the buttons and knobs change the real
GPIO and ADC inputs (lower encoder GPIO 6/7 + click 45, volume encoder 42/3 + click 48,
buttons on the ADC ladder), and the ST7789 output is decoded by esp-emu's lcd-view.

Mouse: scroll over a knob or use the arrows to turn it; press and hold knobs and buttons
as on the radio (hold VOL for info, hold CHECK for the settings menu).
Keyboard: Up/Down lower knob, Enter lower press, +/- volume, m volume press,
          1 2 3 presets, c CHECK.
"""
import argparse, json, math, os, socket, subprocess, sys, tempfile, threading, time
import tkinter as tk
from pathlib import Path

HERE = Path(__file__).resolve().parent
EDITION = HERE.parents[1]
BG, FACE, KNOB, ACCENT = "#1b1d22", "#2a2d34", "#3a3e47", "#2b7fff"
# ADC levels of the button ladder, from RaspiAudio's tools/bench-muse-browser.py
ADC = {"b1": 1455, "b2": 1830, "b3": 383, "check": 728}
RELEASED = 3200
# encoder pins: (pin that falls first for a clockwise step, the other one)
LOWER, VOLUME = (7, 6), (42, 3)


def relay(sock_dir, host, port):
    """Unix socket -> TCP to the real LMS. Unix sockets cross the network namespace."""
    path = Path(sock_dir) / str(port)
    srv = socket.socket(socket.AF_UNIX)
    srv.bind(str(path))
    srv.listen()

    def pipe(x, y):
        try:
            while data := x.recv(65536):
                y.sendall(data)
        except OSError:
            pass
        finally:
            for s in (x, y):
                try:
                    s.shutdown(socket.SHUT_RDWR)
                except OSError:
                    pass

    def serve():
        while True:
            inner = srv.accept()[0]
            try:
                outer = socket.create_connection((host, port), timeout=10)
                outer.settimeout(None)
            except OSError as e:
                print(f"LMS {host}:{port}: {e}", flush=True)
                inner.close()
                continue
            threading.Thread(target=pipe, args=(inner, outer), daemon=True).start()
            threading.Thread(target=pipe, args=(outer, inner), daemon=True).start()

    threading.Thread(target=serve, daemon=True).start()


class Knob:
    def __init__(self, app, x, y, r, label, pins, click_pin, wheel_up):
        self.app, self.x, self.y, self.r = app, x, y, r
        self.pins, self.click_pin, self.wheel_up = pins, click_pin, wheel_up
        self.angle = -90.0
        c = app.canvas
        c.create_text(x, y - r - 16, text=label, fill="#c8ccd4", font=("Sans", 10, "bold"))
        self.body = c.create_oval(x - r, y - r, x + r, y + r, fill=KNOB, outline="#555b66", width=2)
        self.mark = c.create_line(x, y, x, y - r + 6, fill=ACCENT, width=4, capstyle="round")
        for tag in (self.body, self.mark):
            c.tag_bind(tag, "<ButtonPress-1>", lambda e: self.press(True))
            c.tag_bind(tag, "<ButtonRelease-1>", lambda e: self.press(False))
        for dx, d, sym in ((-r - 22, -1, "↺"), (r + 22, 1, "↻")):
            t = c.create_text(x + dx, y, text=sym, fill="#8a909c", font=("Sans", 16))
            c.tag_bind(t, "<Button-1>", lambda e, d=d: self.step(d))
        app.knobs.append(self)

    def under(self, x, y):
        return (x - self.x) ** 2 + (y - self.y) ** 2 <= (self.r + 10) ** 2

    def wheel(self, up):
        self.step(self.wheel_up if up else -self.wheel_up)

    def step(self, d):   # d = +1 clockwise
        self.angle += 24 * d
        a = math.radians(self.angle)
        self.app.canvas.coords(self.mark, self.x, self.y,
                               self.x + (self.r - 6) * math.cos(a), self.y + (self.r - 6) * math.sin(a))
        first, second = self.pins if d > 0 else self.pins[::-1]
        self.app.send(f"turn {first} {second}")

    def press(self, down):
        self.app.canvas.itemconfig(self.body, fill="#4a4f5a" if down else KNOB)
        self.app.send(f"pin {self.click_pin} {0 if down else 1}")


class FrontPanel:
    def make_window(self, args, offline=False):
        self.root = tk.Tk()
        self.root.title("Muse Radio in esp-emu")
        self.root.configure(bg=BG)
        scale = args.scale
        sw, sh = 320 * scale, 240 * scale
        # Positions from edition/docs/guide/front.svg, in its units relative to the
        # display's top left (the display is 200 units wide there).
        u = sw / 200
        X = lambda v: 40 + v * u
        Y = lambda v: 40 + (min(v, 201) + max(0, v-201) * (0.82 if offline else 1)) * u
        cw, ch = int(X(250 + 36) + 60), int(Y(266 + 20) + (58 if offline else 110))
        self.scale = scale
        self.canvas = c = tk.Canvas(self.root, width=cw, height=ch, bg=BG, highlightthickness=0)
        c.pack()
        c.create_rectangle(12, 12, cw - 12, ch - 12, fill=FACE, outline="#444a55", width=2)
        c.create_rectangle(36, 36, 44 + sw, 44 + sh, fill="#000", outline="#000")
        self.image_item = c.create_image(40, 40, anchor="nw")
        self.hint = c.create_text(40 + sw/2, 40 + sh + int(22 * scale),
                                  text="Hold CHECK for settings", fill="#9abddd", font=("Sans", 11))
        self.knobs = []
        # Volume upper right, stations lower right of the display.
        Knob(self, X(250), Y(88), 36 * u * 0.8, "VOLUME", VOLUME, 48, wheel_up=1)
        Knob(self, X(250), Y(230), 36 * u * 0.8, "STATIONS / BROWSE", LOWER, 45, wheel_up=-1)

        def wheel(e, up):
            if 40 <= e.x < 40+sw and 40 <= e.y < 40+sh:
                self.knobs[1].wheel(up)
                return
            for k in self.knobs:
                if k.under(e.x, e.y):
                    k.wheel(up)
        c.bind("<MouseWheel>", lambda e: wheel(e, e.delta > 0))
        c.bind("<Button-4>", lambda e: wheel(e, True))
        c.bind("<Button-5>", lambda e: wheel(e, False))

        # CHECK under the middle of the display between two blank caps; 1 2 3 below.
        for bx in (34, 166):
            c.create_oval(X(bx) - 16 * u, Y(201) - 16 * u, X(bx) + 16 * u, Y(201) + 16 * u,
                          fill="#15181d", outline="#555b66", width=2)
        for bx, byy, label, key in ((100, 201, "✔", "check"), (34, 266, "1", "b1"),
                                    (100, 266, "2", "b2"), (166, 266, "3", "b3")):
            r = 20 * u
            o = c.create_oval(X(bx) - r, Y(byy) - r, X(bx) + r, Y(byy) + r, fill=KNOB,
                              outline=ACCENT if key == "check" else "#555b66", width=2)
            t = c.create_text(X(bx), Y(byy), text=label, fill="#e6e8ec", font=("Sans", int(6 * u), "bold"))
            for tag in (o, t):
                c.tag_bind(tag, "<ButtonPress-1>", lambda e, o=o, k=key: self.button(o, k, True))
                c.tag_bind(tag, "<ButtonRelease-1>", lambda e, o=o, k=key: self.button(o, k, False))
        self.status = c.create_text(40, ch - 24, anchor="w", fill="#9aa0ab", font=("Sans", 10), text="")
        if not offline:
            # Battery gauge (GPIO13, the firmware maps about 1550-2170 mV to 0-100 %) and USB power (GPIO21).
            self.usb = tk.IntVar(value=0)
            tk.Checkbutton(self.root, text="USB power", variable=self.usb, bg=FACE, fg="#c8ccd4", selectcolor=BG,
                           activebackground=FACE, highlightthickness=0,
                           command=lambda: self.send(f"usb {self.usb.get()}")).place(x=40, y=ch - 74)
            self.battery = tk.IntVar(value=1900)   # the emulator's starting level (emu_live.py)
            tk.Scale(self.root, from_=1500, to=2250, orient="horizontal", label="Battery mV", length=130,
                     variable=self.battery,
                     bg=FACE, fg="#c8ccd4", highlightthickness=0, troughcolor=BG, showvalue=False,
                     command=lambda v: self.send(f"bat {int(float(v))}")).place(x=160, y=ch - 92)

        self.held = set()
        self.pending_release = {}
        keys = {"Up": ("lower", -1), "Down": ("lower", 1), "plus": ("volume", 1), "KP_Add": ("volume", 1),
                "equal": ("volume", 1), "minus": ("volume", -1), "KP_Subtract": ("volume", -1)}
        presses = {"Return": "pin 45", "KP_Enter": "pin 45", "m": "pin 48",
                   "1": "b1", "2": "b2", "3": "b3", "c": "check"}

        def key(e, down):
            if e.keysym == "F2" and down:
                self.open_settings()
                return
            if e.keysym in keys and down:
                knob, d = keys[e.keysym]
                self.knobs[0 if knob == "volume" else 1].step(d)
            elif e.keysym in presses:
                # X11 emits release/press pairs while the key is held.
                if e.keysym in self.pending_release:
                    self.root.after_cancel(self.pending_release.pop(e.keysym))
                if down and e.keysym in self.held:
                    return
                if not down:
                    self.pending_release[e.keysym] = self.root.after(25, press, e.keysym, False)
                    return
                press(e.keysym, True)

        def press(sym, down):
            self.pending_release.pop(sym, None)
            (self.held.add if down else self.held.discard)(sym)
            p = presses[sym]
            if p.startswith("pin"):
                self.send(f"{p} {0 if down else 1}")
            else:
                self.send(f"adc {ADC[p] if down else RELEASED}")
        self.root.bind("<KeyPress>", lambda e: key(e, True))
        self.root.bind("<KeyRelease>", lambda e: key(e, False))
        def release_keys(_):
            for sym in list(self.held):
                if sym in self.pending_release:
                    self.root.after_cancel(self.pending_release[sym])
                press(sym,False)
        self.root.bind("<FocusOut>", release_keys)
        self.root.protocol("WM_DELETE_WINDOW", self.quit)
        self.shown = 0
        self.root.after(100, self.refresh)
        if getattr(args, "settings", False):
            self.root.after(200, self.open_settings)

    def button(self, rect, key, down):
        self.canvas.itemconfig(rect, fill="#4a4f5a" if down else KNOB)
        self.send(f"adc {ADC[key] if down else RELEASED}")


class Panel(FrontPanel):
    def __init__(self, args):
        self.out = Path(os.environ["MUSE_PANEL_OUT"]) if "MUSE_PANEL_OUT" in os.environ else Path(tempfile.mkdtemp(prefix="muse-emu-"))
        print(f"Emulator files (boot.log, screen.png): {self.out}", flush=True)
        cmd = ["unshare", "-Urn", os.environ.get("MUSE_EMU_PYTHON",str(args.lab / "venv/bin/python")), "-u", str(HERE / "emu_live.py"),
               "--edition", str(EDITION), "--lab", str(args.lab), "--out", str(self.out)]
        if args.lms:
            host, _, port = args.lms.partition(":")
            if port and port != "9000":
                sys.exit("--lms: the firmware expects the LMS web port 9000")
            sock_dir = self.out / "relay"
            sock_dir.mkdir()
            for p in (3483, 9000):
                relay(sock_dir, host, p)
            cmd += ["--relay", str(sock_dir)]
        self.log = (self.out / "panel.log").open("w")
        self.proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                     text=True, bufsize=1)
        self.state = "Booting the firmware in esp-emu..."
        self.menu = False
        self.hold = ""
        threading.Thread(target=self.reader, daemon=True).start()

        self.make_window(args)

    def open_settings(self):
        if self.menu or self.hold or self.proc.poll() is not None:
            return
        self.hold = "starting"
        self.send("settings")

    def send(self, line):
        try:
            self.proc.stdin.write(line + "\n")
            self.proc.stdin.flush()
        except (BrokenPipeError, ValueError):
            pass

    def reader(self):
        for line in self.proc.stdout:
            if line.startswith("HOLD "):
                result = line.split()[1]
                self.hold = "" if result in ("done", "failed") else result
            elif line.startswith("S "):
                try:
                    s = json.loads(line[2:])
                    self.menu = bool((s.get("display") or {}).get("menu"))
                    lms = s["lms"]
                    self.state = (f"{s['source']}  |  volume {s['volume']}  |  LMS "
                                  f"{'connected' if lms['connected'] else 'offline'}"
                                  f"{'  |  Squeezelite page' if lms['page'] else ''}"
                                  f"{'  |  browsing' if lms['browsing'] else ''}")
                except (ValueError, KeyError):
                    pass
            else:
                self.log.write(line)
                self.log.flush()
        self.state = f"Emulator stopped. Log: {self.out}"

    def refresh(self):
        self.canvas.itemconfig(self.status, text=self.state)
        if self.menu:
            label = "1 Exit    2 Select    3 Back"
        elif self.hold:
            label = "Opening Settings…" if self.hold == "starting" else f"Holding CHECK… {self.hold}"
        else:
            label = "Hold CHECK for settings"
        self.canvas.itemconfig(self.hint, text=label)
        png = self.out / "screen.png"
        try:
            mtime = png.stat().st_mtime_ns
            if mtime != self.shown:
                img = tk.PhotoImage(file=str(png))
                if self.scale > 1:
                    img = img.zoom(self.scale)
                self.image = img
                self.canvas.itemconfig(self.image_item, image=img)
                self.shown = mtime
        except (OSError, tk.TclError):
            pass
        self.root.after(60, self.refresh)

    def quit(self):
        self.send("quit")
        try:
            self.proc.wait(15)
        except subprocess.TimeoutExpired:
            self.proc.kill()
        self.root.destroy()


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--lms", help="real LMS as HOST:9000; default: RaspiAudio's test library")
    p.add_argument("--lab", type=Path, default=Path.home() / "muse-lab")
    p.add_argument("--scale", type=int, default=2)
    p.add_argument("--settings", action="store_true", help="Open Settings after boot")
    a = p.parse_args()
    if not os.environ.get("MUSE_B_IMAGE") and not (a.lab / "sta-littlefs.bin").exists():
        sys.exit(f"No lab in {a.lab}: follow AGENTS.md, 'Run the firmware without a radio'")
    Panel(a).root.mainloop()


if __name__ == "__main__":
    sys.exit(main())
