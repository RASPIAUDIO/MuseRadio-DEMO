# B56 · Sharing a live station

Previous engineering test of the embedded Sendspin server on a Muse Radio. This comparison build occupied 5,115,104 of 5,242,880 application bytes, leaving 127,776 bytes. Application SHA-256 `7487b50936701ff83ba1a40e58ac9cb0dea1771d75fed1aba0614b2bca89c922`.

The [next build](B56-ENDURANCE.md) pauses detection automatically while sending audio. The diagnostic request parameter described below was removed.

## Live results

The receiver reported zero loss, jump and gap events in all four runs. All sessions were stopped deliberately. With wake detection enabled, the leader still moved its playback cursor eleven times across two runs. With detection temporarily suspended it made zero such corrections. Treat the feature as experimental. A second physical radio is needed to verify absolute alignment.

| Station | Hey Jarvis | Sent | Mean CPU 0 / 1 | Min. sampled free internal RAM | Realignments | Short writes | Missed wake frames |
|---|---|---:|---:|---:|---:|---:|---:|
| FIP · AAC 48 kHz | On | 50.0 s | 100 / 99.2% | 44,351 B | 7 | 0 | 1,624 |
| FIP · AAC 48 kHz | Suspended | 48.6 s | 61.9 / 85.0% | 44,183 B | 0 | 0 | 0 |
| RFI · MP3 44.1 kHz | On | 31.2 s | 100 / 83.9% | 44,895 B | 4 | 1 | 414 |
| RFI · MP3 44.1 kHz | Suspended | 31.9 s | 50.9 / 68.3% | 42,459 B | 0 | 0 | 0 |

| Station | Hey Jarvis | Usable windows | Median measurement offset | P95 variation about median |
|---|---|---:|---:|---:|
| FIP | On | 33 / 51 | 39 ms | 19.6 ms |
| FIP | Suspended | 33 / 47 | 44 ms | 3.0 ms |
| RFI | On | 30 / 30 | 41.5 ms | 32.1 ms |
| RFI | Suspended | 31 / 31 | 47 ms | 1.0 ms |

The strongest lead is contention on the host Muse while decoding a station, serving PCM and running wake detection. A longer repeat with two physical radios and the same content would test drift and fixed offsets. Keep any suspension of wake detection explicit and restore it automatically on exit.

The final readback confirmed the application, boot data, NVS and filesystem. After testing, the radio was back on FIP at 36, sharing off, detection running and 70,451 internal bytes free. The minimum since boot was 38,675 bytes. The stored presets and settings checked over Wi-Fi and USB matched the pre-test snapshot.

An earlier USB check showed nonzero PCM at the receiver while the Windows endpoint showed mute. The group tap precedes local volume and mute. Stop sharing explicitly to end transmission. USB was excluded from the live station comparison.

## Test setup

- A real ESP32-S3 Muse ran the server, opened the station and decoded the audio. The second player received timed stereo PCM. It did not open the station URL. LMS did not coordinate playback.
- The full ESP32-S3 emulator ran at about 45% of real time on this PC. It connected to the hardware but could not sustain a live stream. The complete firmware pair therefore runs on virtual clocks in a separate regression test.
- For live trials the receiver used the firmware's Sendspin C++ player library compiled for the host, with a timed output queue modelling I2S. A restricted TCP relay connected the Muse to the test player inside WSL. This setup tests one physical radio and one software player. It cannot certify two physical units.
- Volume stayed at 36 with the Balanced profile. Each station was tested first with local detection enabled and then with the optional `pause_wake=1` diagnostic in the group start request. It suspends wake processing only while feeding that session. Normal sharing keeps detection enabled. This switch does not change the stored wake word.
- Timing uses two independent checks. Receiver counters track losses and gaps. On the leader, a realignment means the requested delay changed by more than 50 ms and the local playback cursor was moved. A clean receiver counter alone cannot prove that the two outputs stayed together.

## Changes under test

The live trials exposed a session allocation check that rejected the running radio. The initial 60 KiB internal RAM check remains in place. The second check reserves 36 KiB plus 10 KiB. Smaller 40 ms send blocks, a higher-priority audio worker and a direct PCM16 path reduce work in the send path. The leader now snapshots the last audio tick before reading the clock. This avoids unsigned underflow when another core publishes a block between reads. Source changes, sample-rate changes and audio timeouts have distinct diagnostics.

## Virtual regression

Two complete B56 guests ran the same final application on coordinated virtual clocks with a 48 kHz MP3 fixture, wake enabled and two connections. Both returned to their own stations after disconnection. The [pair harness](lab/b56_pair.py) and [comparison script](lab/b56_compare.py) passed. These virtual CPU figures should never be used to predict hardware headroom.

| Connection | Matched digital windows | Median absolute lag | P95 | Maximum |
|---|---:|---:|---:|---:|
| Initial pairing | 23 / 23 | 2.17 ms | 4.91 ms | 8.15 ms |
| Reconnect | 22 / 23 | 2.69 ms | 3.98 ms | 4.04 ms |

## Live measurement method

[Device counters](lab/b56_station_runs.csv) include a solo baseline before each group. Compare the cumulative wake and buffer counters with that baseline. A missed wake processing frame is distinct from a missing audio frame. The first sampled group point defines time zero. Durations use the last published frame count divided by the station output rate.

[Timing windows](lab/b56_station_windows.csv) compare short-time level envelopes from the physical speaker at the UMIK-1 and the software receiver's scheduled output. The host clock mapping was sampled before and after each trial. The measurement uses 1 ms levels, a 5 ms smoother, subtraction of an 80 ms moving average and normalized cross-correlation within ±350 ms. Full two-second windows start 250 ms into the overlap and advance by one second. Correlations below 0.25 are excluded and left blank.

The reported timing variation is the 95th percentile of the absolute deviation from each run's own median offset. The median includes a simulated output queue, speaker, propagation and microphone capture timing. The UMIK stream reported 22 ms of input latency. The offsets cannot establish the absolute delay between two real Muse speakers. Windows overlap, and the live content differs between passes.
