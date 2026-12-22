"""Reproduce a Muse desktop measurement with Python 3, numpy, scipy and soundfile.

python measurement.py --make source.flac
python measurement.py --recording capture.wav --mic your-0deg.txt --out run.csv

Use --peak, --seconds, --seed and optionally --bass for other rows of
conditions.csv. Use identical arguments for generation and analysis.
Play the FLAC through the speaker at a modest level and capture the full
test locally in a 48 kHz WAV file. Do not publish microphone recordings.
"""
import argparse
from pathlib import Path

import numpy as np
from scipy import signal
import soundfile as sf

RATE = 48000
N = 4800


def stimulus(peak=-15, seed=12, seconds=7, bass=False):
    bins = np.unique(np.rint(100 * 2 ** (np.arange(-92, 97) / 24)).astype(int))
    if bass:
        bins = np.r_[np.arange(5, 28), [41, 60, 101, 142, 171, 211, 247, 261, 283, 325, 402, 451, 578, 640, 803]]
    spec = np.zeros(N // 2 + 1, complex)
    phase = np.random.default_rng(seed).random(len(bins))
    spec[bins] = np.exp(2j * np.pi * phase)
    # Reduce crest factor while keeping the tone magnitudes equal.
    for _ in range(50):
        frame = np.fft.irfft(spec)
        limited = np.fft.rfft(np.clip(frame, -2 * frame.std(), 2 * frame.std()))
        spec[bins] = np.exp(1j * np.angle(limited[bins]))
    wave = np.fft.irfft(spec)
    wave *= 10 ** (peak / 20) / abs(wave).max()
    train = np.tile(wave, seconds * 10) * signal.windows.tukey(seconds * RATE, .06)
    return np.r_[np.zeros(RATE), train, np.zeros(RATE)], wave, bins


def db(x):
    return 20 * np.log10(np.maximum(np.abs(x), 1e-14))


def analyze(y, wave, bins, mic):
    if len(y) < N * 4 or np.max(np.abs(y)) >= .999:
        raise ValueError("Check capture length and clipping.")
    f = bins * RATE / N
    if np.any(np.diff(mic[:, 0]) <= 0) or mic[0, 0] > f.min() or mic[-1, 0] < f.max():
        raise ValueError("Check the frequency range and order of the calibration file.")
    cal = np.interp(np.log(f), np.log(mic[:, 0]), mic[:, 1])
    match = signal.correlate(y, wave, mode="valid", method="fft")
    power = np.r_[0, np.cumsum(y * y)]
    cc = match / np.sqrt((power[N:] - power[:-N]) * np.sum(wave * wave) + 1e-20)
    peaks = signal.find_peaks(abs(cc), height=.20, distance=.84 * N)[0]
    gaps = np.diff(peaks)
    stable = np.flatnonzero((abs(gaps[1:] - N) <= 1) & (abs(gaps[:-1] - N) <= 1)) + 1
    if len(stable) < 4:
        raise ValueError("Too few stable cycles. Check playback timing, microphone and level.")
    block = y[peaks[stable, None] + np.arange(N)]
    h = np.fft.rfft(block, axis=1)[:, bins] / np.fft.rfft(wave)[bins]
    response = db(h) - cal
    median = np.median(response, axis=0)
    mad = np.median(abs(response - median), axis=0)
    coherence = abs(h.mean(axis=0)) ** 2 / np.maximum(np.mean(abs(h) ** 2, axis=0), 1e-28)
    return len(stable), np.c_[f, median, mad, db(h.mean(axis=0)) - cal, coherence]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--make", type=Path)
    group.add_argument("--recording", type=Path)
    parser.add_argument("--mic", type=Path)
    parser.add_argument("--out", type=Path)
    parser.add_argument("--peak", type=int, default=-15, choices=range(-40, -11))
    parser.add_argument("--seconds", type=int, choices=range(3, 31), default=7)
    parser.add_argument("--seed", type=int, default=12)
    parser.add_argument("--bass", action="store_true")
    args = parser.parse_args()
    train, wave, bins = stimulus(args.peak, args.seed, args.seconds, args.bass)
    if args.make:
        if args.make.exists():
            parser.error("Choose a new FLAC filename.")
        sf.write(args.make, np.stack([train, train], axis=1), RATE, format="FLAC", subtype="PCM_16")
    else:
        if not args.mic or not args.out or args.out.exists():
            parser.error("Provide a 0 degree --mic file and a new --out CSV filename.")
        rec, rate = sf.read(args.recording, always_2d=True)
        if rate != RATE:
            parser.error("Record at 48 kHz.")
        cycles, values = analyze(rec[:, 0], wave, bins, np.loadtxt(args.mic, skiprows=1))
        print(f"{cycles} accepted cycles. Apply a common bypass offset for relative comparisons.")
        np.savetxt(args.out, values, delimiter=",", fmt="%.5f", comments="",
                   header="hz,transfer_db,mad_db,complex_mean_db,repeat_coherence")
