"""Exercise the same dynamic PIN exchange and PCM path as a local Sendspin server."""
import asyncio
import json
import math
import socket
import struct

from aiosendspin.audio.format import AudioFormat
from aiosendspin.models.types import PairingCodeFormat, PairMethod
from aiosendspin.noise.keys import Identity
from aiosendspin.noise.pairing import PairingAttempt
from aiosendspin.noise.trust_store import InMemoryServerPairingStore
from aiosendspin.server.server import SendspinServer


async def guest(host, radio, api, wait):
    """Reserve a temporary speaker using the same MR60 protocol as B64."""
    if api()["group"].get("guest_only"):
        for command in ("route", "scan", "share"):
            api("/config.json", expected=400, action="group", command=command, index=1)
        assert not api()["group"]["sharing"]
        print("PASS receiver-only profile rejects outbound controls")
    else:
        for channel in (1, 2, 0):
            api("/config.json", action="group", command="route", index=channel)
            assert api()["group"]["route"] == channel
        print("PASS multiroom routing menu")
    target = (radio, 48930)
    identity = Identity.generate()
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as ctrl:
        ctrl.bind((host, 48928))
        ctrl.settimeout(1.5)
        api("/config.json", action="group", command="discover", index=0)
        assert not api()["group"]["enabled"]
        ctrl.sendto(b"MR60?", target)
        try:
            ctrl.recvfrom(100)
        except TimeoutError:
            pass
        else:
            raise AssertionError("Visibility off still answered discovery")
        api("/config.json", action="group", command="discover", index=1)
        assert api()["group"]["enabled"]
        for _ in range(8):
            ctrl.sendto(b"MR60?", target)
            try:
                offer, addr = ctrl.recvfrom(100)
                break
            except TimeoutError:
                pass
        else:
            raise TimeoutError("No nearby offer")
        assert addr == target and len(offer) == 56 and offer.startswith(b"MR60+")
        invitation = b"MR60!" + offer[5:13] + identity.peer_id.encode("ascii")
        for _ in range(2):
            ctrl.sendto(invitation, target)
            answer, addr = ctrl.recvfrom(100)
            assert addr == target and answer == b"MR60=" + offer[5:]
    server = SendspinServer(asyncio.get_running_loop(), identity, "Nearby lab",
                            pairing_store=InMemoryServerPairingStore(), allow_noncompliant_clients=False)
    try:
        await server.start_server(host=host, discover_clients=False)
        await asyncio.wait_for(server.connect_to_client_and_wait(
            f"ws://{radio}:8928/sendspin", for_playback=False), 35)
        await asyncio.to_thread(wait, lambda s: s["sendspin"].get("connected", False))
        client, = server.clients
        assert client.client_id == offer[13:].decode("ascii")
        assert client.info.unpaired_access.enabled and not client.is_paired
    finally:
        await server.close()
    await asyncio.to_thread(wait, lambda s: not s["sendspin"]["connected"])
    assert not api()["sendspin"]["pairings"]
    print("PASS multiroom visibility, duplicated invite, temporary guest and no saved pairing")


def oled_pin_matches(frame, code):
    # Decode the six 15 x 28 digit cells straight from the SH1106 bus.
    # Do not log the PIN or write screenshots with real pairing material.
    digits = [(62,81,73,69,62), (0,66,127,64,0), (66,97,81,73,70),
              (34,65,73,73,54), (24,20,18,127,16), (39,69,69,69,57),
              (62,73,73,73,48), (1,1,113,9,7), (54,73,73,73,54), (6,73,73,73,62)]
    for i, d in enumerate(code):
        left = 6 + 19*i + (6 if i >= 3 else 0)
        for y in range(28):
            for x in range(15):
                bit = (frame[(17+y)//8*128 + left+x] >> ((17+y)%8)) & 1
                if bit != ((digits[int(d)][x//3] >> (y//4)) & 1):
                    return False
    return True


async def exercise(host, radio, pins, bridge, api, wait, play_first=None):
    class LabClock:
        # A second of guest time can take several seconds of wall time.
        # Pace the external sender using the emulator's timestamped bus.
        def now_us(self):
            return pins.bus.now // 1000

    address = f"ws://{radio}:8928/sendspin"
    identity, store = Identity.generate(), InMemoryServerPairingStore()

    def make_server():
        return SendspinServer(asyncio.get_running_loop(), identity, "WROVER Lab",
                              pairing_store=store, allow_noncompliant_clients=False,
                              clock=LabClock())

    server = make_server()
    frequency = 1770

    async def supply():
        for _ in range(45):
            await asyncio.sleep(.2)
            result = await asyncio.to_thread(bridge.http, "/config.json", status=(200, 409),
                                             action="pairing")
            if result is None:
                continue
            code = json.loads(result)["pin"]
            assert len(code) == 6 and code.isdigit()
            await asyncio.to_thread(api, "/config.json", expected=403, action="pairing")
            public = await asyncio.to_thread(api)
            assert code not in json.dumps(public)
            if pins.mncast and "automatic" in public.get("bluetooth", {}):
                for _ in range(15):
                    if oled_pin_matches(bytes(pins.display), code):
                        break
                    await asyncio.sleep(.1)
                else:
                    raise AssertionError("OLED did not show the six digits returned over USB")
                print("PASS Sendspin PIN matched all six enlarged SH1106 digits")
            print("PASS six-digit PIN via UART only, HTTP rejected")
            return code
        raise AssertionError("No serial PIN")

    try:
        await server.start_server(host=host, discover_clients=False)
        await asyncio.wait_for(server.connect_to_client_and_wait(address, for_playback=False), 35)
        await asyncio.to_thread(wait, lambda s: s["sendspin"].get("connected", False))
        client, = server.clients
        server.register_client_url(client.client_id, address)
        attempt = PairingAttempt(PairMethod.DYNAMIC_PAIRING_CODE,
                                 pairing_code_provider=supply, pairing_format=PairingCodeFormat.DIGITS)
        await asyncio.wait_for(server.initiate_pairing(client.client_id, attempt), 55)
        await asyncio.to_thread(bridge.http, "/config.json", status=409, action="pairing")
        for _ in range(75):
            client, = server.clients
            if client.is_connected and client.is_paired and client.available:
                break
            await asyncio.sleep(.2)
        else:
            raise TimeoutError("Sendspin never became available")
        print("PASS Sendspin paired, PIN expired")
        # A first pairing can succeed even when a new connection cannot reuse
        # the saved record. Recreate the server, keeping only identity and store.
        if pins.mncast:
            peer = client.client_id
            await asyncio.to_thread(wait, lambda s: s["sendspin"].get("paired_connection"))
            await server.close()
            server = make_server()
            await asyncio.to_thread(wait, lambda s: not s["sendspin"].get("connected", True))
            await server.start_server(host=host, discover_clients=False)
            await asyncio.wait_for(server.connect_to_client_and_wait(address, for_playback=False), 35)
            await asyncio.to_thread(wait, lambda s: s["sendspin"].get("paired_connection") and
                                    s["sendspin"].get("time_synced") and s["sendspin"].get("pairings") == 1)
            client, = server.clients
            assert client.client_id == peer and client.is_connected and client.is_paired and client.available
            print("PASS Sendspin authenticated again with one saved pairing and no second PIN")
        if play_first:
            allow_teardown = await asyncio.to_thread(play_first)
            assert client.available, "MnCast stopped accepting Sendspin during AirPlay"
        if pins.mncast:
            from aiosendspin.server.roles.metadata.state import Metadata
            role = client.group.group_role("metadata")
            assert role is not None, "receiver must request metadata"
            role.set_metadata(Metadata(title="Orbit", artist="Nova", album="Lab",
                                       track_duration=180000, playback_speed=1000, track_progress=0))
        if play_first:
            await asyncio.sleep(.8)
            assert client.available, "preloaded metadata changed availability"
            await asyncio.to_thread(allow_teardown)
        start = pins.mark()
        stream = client.group.start_stream()
        frame = b"".join(struct.pack("<hh", x, x) for x in
                         (int(7000*math.sin(2*math.pi*frequency*i/48000)) for i in range(4800)))
        fmt = AudioFormat(48000, 16, 2)

        async def transmit():
            while True:
                stream.prepare_audio(frame, fmt)
                await asyncio.wait_for(stream.commit_audio(), 6)
                await stream.sleep_to_limit_buffer(1_500_000)

        sender = asyncio.create_task(transmit())
        try:
            await asyncio.to_thread(wait, lambda s: s["audio"]["source"] == "sendspin")
            if (pins.luxe or pins.mncast) and "led" in (state := await asyncio.to_thread(api)):
                assert state["led_state"] == "sendspin" and state["led_rgb"] == 0x12001a
                print("PASS", state["model"], "LED sendspin", hex(state["led_rgb"]))
            await asyncio.to_thread(pins.check_tone, start, frequency, "sendspin", expected_rate=48000)
            if pins.mncast:
                async def check_song(title, artist):
                    state = await asyncio.to_thread(wait, lambda s:
                        s["audio"]["source"] == "sendspin" and s["audio"]["title"] == title and
                        s["audio"]["artist"] == artist and s["sendspin"].get("title") == title)
                    assert state["oled"]
                    # Sample the actual SH1106 title pages and artist row.
                    await asyncio.sleep(.8)
                    assert any(pins.display[128:384]) and any(pins.display[384:512])
                    pins.save_screen("sendspin-" + title.lower())
                    return bytes(pins.display[128:384]), bytes(pins.display[384:512])
                first = await check_song("Orbit", "Nova")
                # Music Assistant also schedules upcoming changes. Radio streams
                # often have no duration, but should still update both rows.
                role.set_metadata(Metadata(title="Dusk", artist="Oriel", track_duration=0,
                                           playback_speed=1000, track_progress=0),
                                  timestamp_us=LabClock().now_us() + 700_000)
                second = await check_song("Dusk", "Oriel")
                assert all(a != b for a, b in zip(first, second))
                print("PASS Sendspin metadata before audio and during playback, both OLED rows changed")
                if play_first:
                    await asyncio.to_thread(pins.check_tone, pins.mark(), frequency,
                                            "after-rtsp", expected_rate=48000, seconds=2)
                    assert (await asyncio.to_thread(api))["sendspin"]["playing"]
                    print("PASS Sendspin took over active AirPlay and survived RTSP teardown")
        finally:
            sender.cancel()
            await asyncio.gather(sender, return_exceptions=True)
            client.group.stop_stream()
    finally:
        await server.close()
