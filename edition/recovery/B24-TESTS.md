# B24 · Update and mute verification

18 December 2026 · Muse Radio S3 · 8 MiB layout B · Local build only

[Operator and release guide](OTA.md) · [Flash layout](layout-b.csv) · [Emulator tests](lab/github_lab.py)

| Component | Size in bytes | Space remaining | SHA-256 |
| --- | ---: | ---: | --- |
| B24 player | 4,141,120 | 1,101,760 | `657ec4deb779b54a2da77b23ffd26dd504472b4671382d937b2b5b3cbcc726e0` |
| Recovery | 1,250,272 | 846,880 | `82d54aee2b3583abd88e97416e02e0e5a3b82e3bb22858d173b5225c4c2e4aa1` |

### Real hardware

- The B23 backup matched the device across all 8 MiB. The wired upgrade verified Recovery, OTA selection, player, layout, NVS and moved filesystem before restart.
- The USB configurator and local Wi-Fi API both reported 2.0-squeezelite-b24. Station 3 was FIP, AAC at 48 kHz. Initial and final volume were 44/100.
- The Wi-Fi API showed idle before the first check and no_release with HTTP 404 after it on both starts. There was no compatible public release. The radio did not offer the older app. Radio buffer events, missing buffers and short writes stayed at zero at the sampled times.
- A USB console command invoked the radio mute handler. A restart via the local API kept playback at zero. Unmuting restored 44. There was no external microphone measurement.

### Network and emulation

- The HTTPS probe running under esp-emu downloaded the public beta 22 asset from GitHub after redirects. All 4,150,432 bytes matched SHA-256 `fcd6f280eafb9f99d3f7162c644f5cc1b7f2e223d2699dbb6d67c10c37a1303a`. The probe does not install firmware.
- A separate isolated release server fed the signed B24 to a B23 test player. Missing and forged records were rejected. A physical control simulation confirmed that deferral and timeout fetched no binary. The second station-dial press selected Recovery.
- The Recovery test used the synthetic LittleFS network list. Corrupt download restored the intact player. Interrupting the verified write and booting the captured flash triggered a retry. The installed player matched B24 byte for byte. It booted muted, retained the preset and restored 64 on unmute.
- The migration model covered 3,126 sector interruptions per starting version for r35 and beta 22. Representative boots, a damaged player and local Recovery entry and exit passed again.

### Remaining field test

The existing GitHub repository received no publication. A real prompt and actual over-the-air installation from a later stable release still need a signed compatible GitHub release. The B24 device correctly ignores its own revision. The test button events were emulated. Physical screen legibility, analog audio and a power cut on actual hardware were not assessed.
