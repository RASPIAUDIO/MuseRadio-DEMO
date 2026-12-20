"""Synthetic guest time and GPIO events, no access to the host Wi-Fi."""
def steps():
    events = [(10000, "usb 1"), (11900, "wifi-start")]
    def send(ms, event):
        events.append((ms, event))
    def click(ms):
        send(ms, "pin 45 0")
        send(ms+170, "pin 45 1")
    def key(ms, raw):
        send(ms, "adc "+str(raw))
        send(ms+180, "adc 3200")
    click(12500)
    send(15400, "wifi-list")
    click(16200)
    send(17300, "wifi-password")
    key(18000, 728)  # CHECK with an empty password
    send(19200, "wifi-short")
    click(19700)
    key(20400, 1830)  # delete
    key(21200, 1455)  # back
    key(22100, 1455)
    send(23300, "wifi-back")
    click(24100)
    click(26500)
    now = 28000
    previous = 0
    for ch in "mypassword":  # esp-emu private AP
        target = ord(ch)-ord('a')
        for _ in range(abs(target-previous)):
            send(now, "turn 7 6" if target>previous else "turn 6 7")
            now += 90
        now += 250
        click(now)
        previous = target
        now += 540
    send(now, "wifi-entered")
    send(now+450, "pin 48 0")
    send(now+1100, "wifi-test-visible")
    send(now+1400, "pin 48 1")
    send(now+2100, "wifi-masked")
    key(now+2600, 728)
    send(now+3250, "wifi-check")
    send(now+5200, "wifi-result")
    send(now+23000, "wifi-end")
    send(now+24000, "quit")
    return events


def verify(out):
    """Check a real reboot of the guest, not just the transient Saved screen."""
    log = (out / "boot.log").read_text(errors="replace")
    before, reset, after = log.partition("Boot reset_reason=3 ")
    if (not reset or "sta ip:" not in before or "WiFi connected: myssid" not in after
            or "Boot reset_reason=" in after):
        raise SystemExit("FAIL first-boot Wi-Fi did not survive restart")
    if "station no 0 Lab FM" not in after or "mypassword" in log:
        raise SystemExit("FAIL expected saved station or unexpected password in logs")
    for step in ("start", "list", "short", "entered", "test-visible", "masked", "result"):
        if not (out / f"wifi-{step}.png").is_file():
            raise SystemExit(f"FAIL missing first-boot capture {step}")
    print("PASS first-boot entry, WPA2, DHCP, reboot, stored network and Lab FM")
