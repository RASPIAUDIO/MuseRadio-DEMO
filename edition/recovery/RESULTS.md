# Muse Radio S3 · B23 lab results

18 December 2026 · Private test · No release or installer changes

| Image | Bytes | Free bytes | SHA-256 |
| --- | ---: | ---: | --- |
| Factory Recovery | 995,296 | 1,101,856 | `ce280d8217a737a1ae6d70c7b34aeb0dc5560a3b60c3017412732c78155e8059` |
| OTA0 player | 4,133,632 | 1,109,248 | `ba5e615522b099f41a60f1c37ec69e80fc009d9ee7a495f46af9ed95137c3d4e` |

### Emulation

- r35 and beta 22, same 8 MiB legacy layout. Two interruptions per written sector, 2,996 cases per starting image. Checked byte preservation and reversibility in a model. Representative cold boots ran with the real S3 loader under esp-emu.
- Corrupt selector, absent or damaged player, interrupted install and long press on volume exercised. Invalid length and hash rejected before application erase. Captured flash during the emulated write, booted that snapshot, re-uploaded and verified Wi-Fi, web API, custom stations and URL.
- The one-time table rewrite is vulnerable to power loss. An erased table failed boot. A partial write into a partition label could stall boot logging. Forced UART download with esptool recovered both examples while the old app and settings were still present. Use the full unit backup if later writes have started.
- The upload test uses a simulated Wi-Fi client. The normal Recovery AP image was booted in emulation and installed on the board. A physical phone connection to that AP, a physical power cut and a full physical rollback remain untested.

### Hardware

- Original office beta 22 dev. First backup read at 921600 baud rejected after a short frame. Retried at 460800 with 64 blocks and verified the complete 8 MiB before writing. Retained the original loader and NVS, copied LittleFS plus dump, verified each step before selecting OTA0.
- Native USB and local Wi-Fi reported B23 lab. FIP preset 3 resumed in AAC at 48 kHz. Six samples over 31 seconds showed zero DMA gaps, missing radio buffers and short writes. No acoustic check.
- The previous runtime volume was zero. The backup held 44/100 on disk and the radio restarted at 44. Preserve mute across service restarts before making a general installer.
- This experiment validates the space budget and service path. See [the operating notes](README.md) before further testing.
