"""B46 through B48. Drive the station encoder while the unmodified player serves /api/system."""
import json
import os


def steps(room=None):
    if room is None:
        room = os.environ.get("MUSE_ROOM_MENU") == "1"
    # Time in guest milliseconds. Leave each curve audible before the next turn.
    events = [(10000, "usb 1"), (12500, "adc 728"), (14100, "adc 3200")]

    def click(t):
        events.extend([(t, "pin 45 0"), (t + 180, "pin 45 1")])

    events.extend((15500 + i * 320, "turn 7 6") for i in range(4))
    click(17300)  # Audio
    events.append((18700, "balanced"))
    click(19200)  # Sound profile
    for i, label in enumerate(("warm", "speech", "flat")):
        t = 20100 + i * 3000
        events.extend([(t, "turn 7 6"), (t + 1400, label)])
    click(29000)
    turns = 4 if room else 3
    events.extend((30000 + i * 270, "turn 7 6") for i in range(turns))
    click(31500)
    events.extend([(32500, "turn 7 6"), (34000, "manual")])  # 31 Hz +1
    click(35000)
    events.extend((36000 + i * 270, "turn 6 7") for i in range(turns))
    events.append((38000, "custom"))
    click(38500)
    events.extend([(39600, "turn 7 6"), (41000, "default"),
                   (42700, "turn 6 7"), (44300, "recalled")])
    click(45200)
    end = 46400
    if room:
        # Enter and leave the opt-in screen without playing any test sound.
        events.extend((end + i * 320, "turn 7 6") for i in range(3))
        click(47800)
        events.extend([(49200, "acoustic"), (49900, "turn 7 6"), (50900, "acoustic-back")])
        click(51600)
        events.append((52700, "audio-again"))
        end = 53500
    events.extend([(end, "adc 728"), (end + 200, "adc 3200"),
                   (end + 2900, "returned"), (end + 3600, "quit")])
    return events


def verify(out, boot, room=False):
    if (boot.count(b"Settings menu opened") != 1 or boot.count(b"Settings menu closed") != 1
            or any(msg in boot for msg in (b"Sound profile save failed", b"Guru Meditation", b"abort() was called", b"Stack canary"))):
        raise SystemExit("Check the profile run in " + str(out / "boot.log"))
    frames = [(out / (name + ".png")).read_bytes() for _, name in steps(room) if name != "quit" and " " not in name]
    if len(set(frames[:6])) != 6 or any(p[16:24] != bytes.fromhex("00000140000000f0") for p in frames):
        raise SystemExit("Check the 320 x 240 Audio menu captures in " + str(out))
    balanced = [0, 0, 0, -1, 1, 0, -3, 0, 3, 0]
    warm = [0, 0, 0, 1, 1, 0, -3, -1, 1, 0]
    speech = [0, 0, -2, -3, 0, 1, 1, 1, 1, 0]
    custom = [1] + [0] * 9
    curves = [balanced, warm, speech, [0] * 10, custom, balanced, custom]
    expected = [dict(enabled=any(bands), loudness=False, bands=bands) for bands in curves]
    states = [json.loads(line) for line in (out / "profiles.jsonl").read_text().splitlines()]
    if [s["dsp"] for s in states] != expected or len({s["volume"] for s in states}) != 1:
        raise SystemExit("Unexpected live DSP settings or volume: " + str(states))
    if room:
        menu = [(out / (s + ".png")).read_bytes() for s in ("acoustic", "acoustic-back", "audio-again")]
        if len(set(menu)) != 3 or b"[room]" in boot:
            raise SystemExit("Check calibration screen entry, back and audio settings")
        print("PASS B48 calibration menu, Back and no unsolicited measurement")
    print("PASS B46 encoder, live profiles, Flat to Custom, recall, unchanged volume and exit")
