# AirPlay 2 on Muse Radio S3

The sources below were originally adapted for MnCast S31. The original notes are preserved as provenance. The S31 results and paths refer to that separate project. See the [Muse Radio test notes](../../docs/network-audio-preview.md) for measurements on S3.

The Muse port integrates the receiver with the ES8388 audio path, handles stream interruption and timeout, and uses PSRAM for control tasks. The original receiver and selected v0.3.0 changes have distinct license notices. See [LICENSE](LICENSE), [LICENSE-v0.3.0](LICENSE-v0.3.0) and [the upstream exception](LICENSE-EXCEPTION-v0.3.0).

## Original integration notes

Source: https://github.com/rbouteiller/airplay-esp32
Pinned revision: 811d5f8af750096683dcec7c95d1cbc08c2f7601
License: upstream non-commercial license, retained in LICENSE.

Selected RTSP/HAP, clocks, audio receive/decode and plist sources are vendored.
The original board drivers, Wi-Fi manager, web server and DSP are not imported.
MnCast must keep its existing output/DSP and source arbitration.

Local changes: ESP-IDF 6.1 PSA AES/RSA adaptation; shared libsodium signing
extension; existing mDNS ownership; MnCast audio adapter. See Git diff against
the pinned upstream for the exact changes. Startup clock acquisition, initial
FLUSH handling and diagnostics are also adapted. Short encrypted AP2 ALAC/AAC
and legacy AP1 ALAC tests now pass on S31; full qualification remains pending.
See docs/AIRPLAY2-PORT.md and validation/evidence/airplay2/build9-summary.json
for the evidence and its limits. Build 10 additionally tracks PTP sample source
identity and retains a fresh matching-master lock at the first RTSP anchor;
nine AP1/AP2 reconnect cycles passed. Compilation alone does not validate AirPlay 2.

## Selected v0.3.0 timing fixes

- The PTP clock implementation now comes from upstream tag `v0.3.0`
  (`35be6fc`, PR #181 and follow-ups). It retains a fresh lock for the same
  master across tracks, follows confirmed clock steps, rejects delayed
  samples, and serializes packet and session state. The S31 port still
  matches the PTP domain and rejects truncated timing packets.
- AirPlay 2 realtime FLUSH keeps incoming audio while the sender prepares
  the next anchor (PR #180, commit `d657222`). A timestamp in the RTSP
  RTP-Info header excludes audio from before the flush. The existing
  AirPlay 1 and buffered TCP seek paths are used for their respective
  transports.
- The upstream timeline/render engine and its TCP seek, drift correction
  and DAC fade changes are outside this backport. The MnCast output
  adapter, I²S/DSP and source arbitration retain their existing code.

The imported PTP files and their host tests use the GPL-3.0-or-later
terms of the upstream v0.3.0 tag. The legacy license above describes
the other vendored AirPlay sources at the original pinned revision.
Run `python3 test/airplay2_ptp/run.py` on Linux or WSL to compile the
firmware PTP source with host shims and run the clock/session regression
suite with address and undefined-behavior sanitizers.

Later changes normalize seek comparisons to the same clock instant, capture
actual pause duration, preserve display ownership on pause, and serialize RTSP
replacement against shared-state cleanup. A five-minute buffered ALAC test
passes without verbose diagnostics; enabling heavy UART diagnostics caused
11 late-frame drops in the comparison run. See the port document for hashes,
individual positive/negative test evidence and remaining qualification limits.
