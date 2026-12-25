"""Verify per-speaker guest playback on a stock B60 image in a private TAP lab.

In an empty directory under unshare -Urn, use the same arguments as b59_pairing.py
without flags. The only identities in the test are freshly generated lab identities.
"""
import asyncio
from pathlib import Path
import socket
import sys

import b56_pair as pair
from b56_pair import b


def invite(sender):
    target = b.radio, 48930
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as control:
        control.bind((b.host, 48928))
        control.settimeout(8)
        control.sendto(b"MR60?", target)
        offer, addr = control.recvfrom(100)
        assert addr == target and len(offer) == 56 and offer.startswith(b"MR60+")
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as control:
        control.bind((b.host, 0))
        control.settimeout(8)
        reservation = b"MR60!" + offer[5:13] + sender.peer_id.encode("ascii")
        for _ in range(2):
            control.sendto(reservation, target)
            response, addr = control.recvfrom(100)
            assert addr == target and response == b"MR60=" + offer[5:]
    return offer[13:].decode("ascii")


async def hello(identity, player_id, allowed):
    server = b.SendspinServer(asyncio.get_running_loop(), identity, "Guest lab",
                              pairing_store=b.InMemoryServerPairingStore(),
                              allow_noncompliant_clients=False)
    try:
        await server.start_server(host=b.host, discover_clients=False)
        await asyncio.wait_for(server.connect_to_client_and_wait(
            f"ws://{b.radio}:8928/sendspin", for_playback=False), 35)
        await b.wait(lambda s: s["sendspin"]["connected"] and not s["sendspin"]["paired_connection"])
        client, = server.clients
        assert client.client_id == player_id
        assert client.info.unpaired_access.enabled is allowed
        print("PASS guest playback advertised", allowed)
    finally:
        await server.close()
    await b.wait(lambda s: not s["sendspin"]["connected"])


async def run():
    initial = await b.wait(lambda s: s["lms"]["uptime"] >= 12 and s["audio"]["source"] == "radio", 120)
    assert initial["group"]["auto_discovery"] and not initial["group"]["active"]
    host = b.Identity.generate()
    player = await asyncio.to_thread(invite, host)
    await hello(b.Identity.generate(), player, False)
    await hello(host, player, True)
    await b.wait(lambda s: s["lms"]["uptime"] >= initial["lms"]["uptime"] + 28, 180)
    await hello(host, player, False)
    final = await asyncio.to_thread(b.api)
    assert final["audio"]["source"] == "radio" and not final["group"]["listening"]
    assert final["sendspin"]["pairings"] == initial["sendspin"]["pairings"] == 0
    print("PASS duplicate request, unrelated server, selected host, expiry, no saved pair")


if __name__ == "__main__":
    b.mp3 = Path(sys.argv[6]).read_bytes()
    pair.setup()
    guest = pair.launch()
    try:
        asyncio.run(run())
    finally:
        guest.terminate()
        guest.wait(timeout=12)
