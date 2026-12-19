# Muse Radio B25 · Wi-Fi update verification

18 December 2026 · [GitHub release](https://github.com/RASPIAUDIO/MuseRadio-DEMO/releases/tag/muse-b-25) · [Publication guide](PUBLISH-OTA.md)

B25 exercises the signed update path using the same player features as B24. Only units with the signed Recovery B layout can use this release. The original USB installer remains separate.

| Asset | Bytes | SHA-256 |
|---|---:|---|
| muse-b.v1 | 121 | `42e0582ef04dc8399a4d1864b42409a4da8095b126000ca15636b7c4e69305c1` |
| muse-radio-b.bin | 4,137,632 | `9ffe3fc8d9932f03e30c9f56508b10c1118108e92e9443fee089720dadf9d55e` |

The player leaves 1,105,248 bytes in the 5 MiB slot. Both public downloads matched the signed local package. GitHub reported tag `muse-b-25` as Latest.

## Real Muse Radio

The B24 unit received the signed offer over Wi-Fi following `ota check`. USB and Wi-Fi both reported `available`, HTTP 200 and revision 25. The preset, source and volume were unchanged at the check. The unit remained on B24 awaiting physical confirmation. These observations establish discovery only.

## Emulated installation

- The isolated update fixture rejected missing and forged metadata. Neither timeout nor explicit deferral fetched the binary. Explicit approval selected Recovery. A damaged download returned to the intact player.
- An interrupted write after 512 KiB resumed on a cold boot. The installed player matched B25 byte for byte. Use the synthetic LittleFS seed with Lab FM and the custom URL. An earlier run used a Wi-Fi-only seed and failed its missing-station assertion.
- A separate emulator run used the actual production B24 Recovery and player with an approved B25 request from the simulated controls and synthetic Wi-Fi settings. Recovery fetched the public B25 asset over HTTPS, verified it, wrote it and selected the player. The resulting flash matched the signed binary and preserved Recovery and LittleFS.
- The resulting B25 booted muted, served the expected station list and custom URL, and restored volume 64 on unmute. The power interruption and button presses were simulated.

## Physical acceptance checklist

Hold TUNE for 1.5 seconds, release, then press it briefly within 12 seconds. Keep power connected. After restart check `firmware = 2.0-squeezelite-b25`, `layout = B`, preset, volume and mute. Listen for normal playback. Run `ota check` again and expect `current` while B25 is Latest.
