"""Integration test for the native panel. Use a graphical Linux session or Xvfb."""
import argparse
import statistics
import time
from unittest.mock import patch

from fast_panel import FastPanel, PLAY, SETTINGS, LMS, WIFI, tk


class TestRoot(tk.Tk):
    def __init__(self):
        super().__init__()
        # Tk only dispatches canvas pointer events to mapped windows.
        self.overrideredirect(True)
        self.attributes("-alpha", 0.0)
        self.geometry("1x1+0+0")


def exercise(panel):
    c, ui = panel.canvas, panel.ui
    panel.root.update()

    def press(x, y, hold=False):
        c.event_generate("<Motion>", x=x, y=y)
        c.event_generate("<ButtonPress-1>", x=x, y=y)
        if hold:
            assert panel.check_at is not None
            start = time.perf_counter()
            while ui.get_page() != SETTINGS and time.perf_counter() - start < 8:
                panel.root.update()
                time.sleep(.002)
            duration = time.perf_counter() - start
            assert 1.15 <= duration < 3.5 and ui.get_page() == SETTINGS
            print(f"CHECK to Settings {duration:.3f} s")
        c.event_generate("<ButtonRelease-1>", x=x, y=y)
        assert panel.check_at is None

    def turn(down=True):
        c.event_generate("<Button-5>" if down else "<Button-4>", x=840, y=760)

    def select():
        press(840,760)

    assert ui.get_page() == PLAY
    press(360,683,hold=True)
    times = []
    for i in range(80):
        start = time.perf_counter()
        turn(i%2 == 0)
        panel.root.update()
        times.append((time.perf_counter()-start)*1000)
        assert ui.get_selection() == 1-i%2
    print(f"80 wheel events, mean {statistics.mean(times):.2f} ms, max {max(times):.2f} ms")
    for j,title in enumerate(["Connections","Settings > Screen","Settings > Sources",None,
                              "Audio","Voice","Settings > System","About","Alarm clock","Actions"]):
        if j:
            turn()
        select()
        if title is None:
            turn()
            select()
            continue
        assert ui.get_title().decode() == title
        if j==1:
            select()
            turn()
            select()
        if j==1:
            for _ in range(4): turn()
            select()
            turn()
            select()
            assert ui.get_idle_mode() == 1
            for _ in range(3): turn()
            select()
            turn()
            select()
            assert ui.render_vu(panel.meters,100)
        press(571,855)
        assert ui.get_title() == b"Settings"
    press(360,683)
    assert ui.get_page() == PLAY
    press(360,683)
    press(360,683)
    assert ui.get_page() == LMS
    for _ in range(4):
        turn()
    select()
    assert ui.get_title() == b"Artists"
    press(360,683)
    turn()
    select()
    assert ui.get_station()==1 and ui.get_page()==PLAY
    ui.open_settings()
    select()
    select()
    assert ui.get_page()==WIFI and ui.wifi_page()==0
    select()
    assert ui.wifi_page()==2
    press(571,855)  # 3 for a hidden network
    assert ui.wifi_page()==3
    press(150,855)  # 1 for back
    assert ui.wifi_page()==2
    select()
    assert ui.wifi_page()==4
    for _ in range(8):
        turn()
        select()
    press(360,855)  # 2 deletes, leaving a short password
    press(360,683)
    assert ui.wifi_page()==4
    select()
    press(360,683)
    assert ui.wifi_page()==6
    print("PASS mouse hold, turns, clicks, Settings, LMS, stations and local Wi-Fi entry")


if __name__ == "__main__":
    with patch.object(tk, "Tk", TestRoot):
        panel = FastPanel(argparse.Namespace(settings=False, scale=2))
        try:
            exercise(panel)
        finally:
            panel.quit()
