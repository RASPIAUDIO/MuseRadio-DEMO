"""Run with MUSE_B39_BUTTONS=1 and firmware.py simulate --smoke on Lab FM only."""
def steps():
    # VOL shows diagnostics before a wake word has been chosen. Dismiss them,
    # select Hey Jarvis with the lower dial, then disarm and rearm via GPIO48.
    return [
        (10000, "usb 1"), (12000, "start"),
        (12600, "pin 48 0"), (13400, "info-hint"), (14200, "pin 48 1"),
        (15400, "diag"), (16400, "adc 728"), (16560, "adc 3200"), (17800, "normal"),
        (18500, "adc 728"), (20100, "adc 3200"),
        *((21100+330*i, "turn 7 6") for i in range(5)),
        (23600, "adc 1830"), (23800, "adc 3200"), (24900, "turn 7 6"),
        (25700, "adc 1830"), (25900, "adc 3200"),
        *((26900+360*i, "turn 7 6") for i in range(3)),
        (28400, "choice"), (28700, "adc 1830"), (28900, "adc 3200"), (30400, "voice"),
        (31500, "adc 728"), (31700, "adc 3200"), (34200, "armed"),
        (34900, "pin 48 0"), (36100, "mic-off-hint"), (38200, "release"),
        (38500, "pin 48 1"), (39200, "off"), (41300, "pin 48 0"), (42700, "mic-on-hint"),
        (44900, "pin 48 1"), (45600, "on"), (47700, "end"), (48400, "quit")
    ]


def verify(out, boot):
    if (boot.count(b"Boot reset_reason=") != 1 or b"assert failed" in boot or
        b"Guru Meditation" in boot or b"abort() was called" in boot or
        boot.count(b"Settings menu opened") != 1 or boot.count(b"Settings menu closed") != 1):
        raise SystemExit("Unexpected reset or menu transition during VOL test")
    from PIL import Image
    def region(name, box=(0, 218, 320, 240)):
        with Image.open(out/(name+".png")) as im:
            assert im.size == (320, 240)
            return im.convert("RGB").crop(box).tobytes()
    if region("normal") != region("start") or region("diag") == region("release"):
        raise SystemExit("Stale VOL confirmation")
    if len({region(n) for n in ("mic-off-hint", "mic-on-hint", "release", "off", "on")})!=5:
        raise SystemExit("Missing wake microphone feedback")
    print("PASS diagnostics footer, VOL disarm/rearm, distinct prompts and no reset")
