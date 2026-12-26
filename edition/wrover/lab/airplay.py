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
            w.writeframes(frame*70)
        tape.seek(0)
        await asyncio.wait_for(client.stream.stream_file(tape), 65)
    finally:
        client.close()


if __name__ == "__main__":
    asyncio.run(run())
