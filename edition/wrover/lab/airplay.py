"""Local AirPlay client for the isolated WROVER bench. Requires pyatv 0.18."""
import asyncio
import io
import ipaddress
import math
import os
import socket
import struct
import sys
import time
import wave

from pyatv import conf, connect
from pyatv.auth.hap_pairing import TRANSIENT_CREDENTIALS
from pyatv.const import Protocol
from pyatv.protocols.raop import stream_client, timing


def ptp_dropout(sim_ns):
    """Stop the selected master for nine seconds without stopping the audio."""
    from pyatv.support.rtsp import RtspSession
    master = 0x020054FFFE000001
    rtp_base = 300000
    setup = RtspSession.setup
    stream = stream_client.StreamClient._stream_data

    async def select_ptp(session, headers=None, body=None):
        if isinstance(body, dict) and body.get("timingProtocol") == "NTP":
            body = {**body, "timingProtocol": "PTP"}
            body.pop("timingPort", None)
        return await setup(session, headers=headers, body=body)

    def now():
        # A nonzero time-domain offset makes accidental local rebasing visible.
        return sim_ns() + 800_000_000_000

    def msg(kind, sender, seq, stamp):
        secs, frac = divmod(stamp, 1_000_000_000)
        header = struct.pack("!BBHBBHqIQHHBb", kind, 2, 44, 0, 0, 0 if kind else 0x200,
                             0, 0, sender, 1, seq, 2 if kind else 0, -3)
        return header + secs.to_bytes(6, "big") + struct.pack("!I", frac)

    async def clock(start):
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as event, \
                socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as general:
            event.bind(("10.89.0.1", 319))
            general.bind(("10.89.0.1", 320))
            seq = 0
            while True:
                timestamp = now()
                # During the outage only an unrelated master is still visible.
                other = "--ptp-no-lock" in sys.argv or 5_000_000_000 <= timestamp - start < 14_000_000_000
                sender = master + int(other)
                event.sendto(msg(0, sender, seq, 0), ("10.89.0.2", 319))
                await asyncio.sleep(.007)
                stamp = timestamp + (300_000_000 if other else 0)
                general.sendto(msg(8, sender, seq, stamp), ("10.89.0.2", 320))
                seq += 1
                while now() - timestamp < 125_000_000:
                    await asyncio.sleep(.01)

    async def transmit(client, source, transport):
        start = now()
        task = asyncio.create_task(clock(start))
        try:
            anchor = start + 2_500_000_000
            secs, frac = divmod(anchor, 1_000_000_000)
            response = await client.rtsp.exchange("SETRATEANCHORTIME", body={
                "networkTimeTimelineID": master, "networkTimeSecs": secs,
                "networkTimeFrac": (frac << 64) // 1_000_000_000,
                "rtpTime": rtp_base, "rate": 1.0,
            })
            assert response.code == 200
            client.context.start_ts = client.context.head_ts + client.context.latency - rtp_base
            while now() < anchor - 480_000_000:
                await asyncio.sleep(.01)
            await stream(client, source, transport)
        finally:
            task.cancel()
            try:
                await task
            except asyncio.CancelledError:
                pass

    RtspSession.setup = select_ptp
    stream_client.StreamClient._stream_data = transmit
    stream_client.ControlClient.start = lambda client, address: None


async def run():
    if {name for _, name in socket.if_nameindex()} != {"lo", "muse-lab"}:
        raise RuntimeError("Run as a smoke.py subprocess inside the isolated bench")
    # Pace the external sender to simulated seconds. ESP-EMU often runs at
    # 0.4x-0.8x under load. Keep the receiver, packets and I2S timing intact.
    # Packet pacing and sender NTP replies must use the same timeline.
    # asyncio's timeouts continue to use actual wall time.
    if len(sys.argv) > 1:
        fd = int(sys.argv[1])
        def sim_ns():
            return struct.unpack("<Q", os.pread(fd, 8, 0))[0]
        epoch = time.time_ns() - sim_ns()
        timing.time_ns = lambda: epoch + sim_ns()
        stream_client.monotonic_ns = sim_ns
        stream_client.monotonic = lambda: sim_ns() / 1e9
    dropout = "--ptp-dropout" in sys.argv[2:]
    if dropout:
        ptp_dropout(sim_ns)
    config = conf.AppleTV(ipaddress.ip_address("10.89.0.2"), "WROVER Lab")
    config.add_service(conf.ManualService("02:00:00:00:0A:24", Protocol.RAOP, 7000,
                       {"ft": "0x405C4A00,0x1C340", "md": "0,1,2"},
                       credentials=str(TRANSIENT_CREDENTIALS)))
    client = await connect(config, asyncio.get_running_loop(), protocol=Protocol.RAOP)
    try:
        tape = io.BytesIO()
        with wave.open(tape, "wb") as w:
            w.setparams((2, 2, 44100, 0, "NONE", "NONE"))
            frame = b"".join(struct.pack("<hh", x, x) for x in
                             (round(7000*math.sin(2*math.pi*830*i/44100)) for i in range(4410)))
            if "--meter" in sys.argv:
                # The carrier stays at 830 Hz so both I2S channels remain testable.
                # A changing envelope exercises actual OLED writes on steady input.
                for k in range(160):
                    amplitude = (600, 1900, 6600, 1900)[k % 4]
                    w.writeframes(b"".join(struct.pack("<hh", x, x) for x in
                                  (round(amplitude*math.sin(2*math.pi*830*i/44100)) for i in range(4410))))
            else:
                w.writeframes(frame * (190 if dropout else 70))
        tape.seek(0)
        try:
            await asyncio.wait_for(client.stream.stream_file(tape), 210 if dropout or "--meter" in sys.argv else 65)
        except RuntimeError as err:
            # The interrupted pyatv client attempts TEARDOWN on the socket
            # that the receiver just closed on takeover or recovery from a missing PTP clock.
            if (str(err) != "not connected to remote" or not {"--meter", "--ptp-no-lock"}.intersection(sys.argv)
                    or os.pread(fd, 1, 8) != b"T"):
                raise
            print("PASS receiver ended the AirPlay connection after the expected handoff")
    finally:
        client.close()


if __name__ == "__main__":
    asyncio.run(run())
