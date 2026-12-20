"""Render the Wi-Fi quick start from the native screen code, with fake networks only."""
import ctypes
from pathlib import Path
from PIL import Image
from fast_panel import compile_ui, DOWN, UP, SELECT, WIFI

OUT = Path(__file__).resolve().parents[2] / "docs/guide/b36"


def main():
    ui = compile_ui()
    ui.wifi_home()
    assert ui.get_page() == WIFI
    pixels = ctypes.create_string_buffer(320 * 240 * 3)
    frames, durations = [], []

    def frame(ms, phase=0):
        ui.wifi_draw(pixels, phase, False)
        frames.append(Image.frombytes("RGB", (320, 240), pixels.raw))
        durations.append(ms)

    def save(name):
        OUT.mkdir(exist_ok=True, parents=True)
        path = OUT / f"wifi-{name}.gif"
        frames[0].save(path, save_all=True, append_images=frames[1:],
                       duration=durations, loop=0, optimize=True)
        with Image.open(path) as gif:
            assert gif.n_frames > 1 and gif.size == (320, 240)
            print(path.name, gif.n_frames, "frames,", path.stat().st_size, "bytes")
        frames.clear()
        durations.clear()

    frame(690)
    frame(690, 3)
    save("start")

    ui.input_key(SELECT)
    for phase in range(8):
        if phase in (2, 4):
            ui.input_key(DOWN)
        elif phase in (6, 7):
            ui.input_key(UP)
        frame(340 if phase else 1150, phase)
    save("choose")

    ui.input_key(SELECT)
    frame(1300)
    for _ in range(2):
        ui.input_key(DOWN)
        frame(390)
    ui.input_key(SELECT)
    frame(750)
    for _ in range(3):
        ui.preset(2)  # physical button 3 changes the alphabet
        frame(700)
        ui.input_key(DOWN)
        ui.input_key(SELECT)
        frame(620)
    for _ in range(4):
        ui.input_key(DOWN)
        ui.input_key(SELECT)
        frame(420)
    frame(1100)
    ui.check_tap()
    assert ui.wifi_page() == 6
    frame(1700)
    save("type")


if __name__ == "__main__":
    main()
