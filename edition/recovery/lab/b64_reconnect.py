"""Correlate Spotify reconnections with live-radio I2S underruns.

Run on the logging UART, e.g. python b64_reconnect.py COM74 --seconds 1800.
Add --no-spotify for the simplified image, which has no Connect worker.
Only timing, worker priority and DMA counts leave the reader. Never echo
unfiltered UART data (server addresses, account and other private data).
"""
import argparse
import re
import time
from pathlib import Path


WORKER = re.compile(r'\[muse64\] mercury core=(\d+) priority=(\d+)')
GAP = re.compile(r'\[radio-dma\] at=(\d+) ms interval=(\d+) ms skipped=(\d+) fill=(\d+) bytes')


def event(line):
    worker = WORKER.search(line)
    if worker:
        return 'worker', *map(int, worker.groups())
    gap = GAP.search(line)
    if gap:
        return 'gap', *map(int, gap.groups())
    if 'PlainConnection' in line and 'Closing socket' in line:
        return ('close',)
    if 'MercurySession' in line and 'Reconnection successful' in line:
        return ('reconnected',)
    if 'rst:0x' in line or 'Guru Meditation' in line:
        return ('reset',)
    return ()


def capture(port, seconds):
    import serial
    with serial.Serial(None, 115200, timeout=0.25) as uart:
        uart.dtr = uart.rts = False
        uart.port = port
        uart.open()
        start = time.monotonic()
        while time.monotonic() - start < seconds:
            data = uart.readline().decode('ascii', 'ignore')
            yield time.monotonic() - start, data


def replay(path):
    # Private bench format: wall time, monotonic seconds, filtered tags.
    for line in path.read_text().splitlines():
        fields = line.split(maxsplit=2)
        if len(fields) == 3 and fields[1:] != ['uart', 'lines']:
            yield float(fields[1]), fields[2]


def analyze(lines, no_spotify=False):
    resets = gaps = missing = completed = received = activity = 0
    pending = False
    for at, line in lines:
        received += 1
        if any(tag in line for tag in ('MercurySession', 'PlainConnection', '[muse64] mercury',
                                       'Connected to spotify server', '[spotify] task started')):
            activity += 1
        item = event(line)
        if not item:
            continue
        if item[0] == 'gap':
            gaps += 1
            missing += item[3]
        elif item[0] == 'close':
            pending = True
        elif item[0] == 'reconnected' and pending:
            completed += 1
            pending = False
        elif item[0] == 'reset':
            pending = False
            resets += 1
        print(f'{at:.3f}', *item, flush=True)
    print(f'{completed} complete reconnections, {gaps} underruns, '
          f'{missing} lost DMA slots, {resets} resets')
    if gaps or resets or pending:
        return 1
    if no_spotify:
        print(f'{activity} Spotify session events in {received} serial lines')
        if not received:
            print('Inconclusive: empty serial log')
            return 2
        return int(activity > 0)
    if not completed:
        print('Inconclusive: no full reconnection observed')
        return 2
    return 0


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument('port', nargs='?')
    source.add_argument('--replay', type=Path)
    parser.add_argument('--seconds', default=1800, type=int)
    parser.add_argument('--no-spotify', action='store_true', help='Require an idle UART with no Spotify session')
    args = parser.parse_args()
    lines = replay(args.replay) if args.replay else capture(args.port, args.seconds)
    raise SystemExit(analyze(lines, args.no_spotify))
