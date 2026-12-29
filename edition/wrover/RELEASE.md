# MnCast WROVER release checklist

This branch builds the original MnCast, board ID `mangacast-wrover`. Use the player in `lab/voice.py` with `--bt-host` for the [B75 automatic update checks and OLED prompts](B75.md). The shared B64 lab command produces a different profile. The public release key is [mncast-release.der](ota/mncast-release.der), SHA-256 `4b1fb58cadbc3fc6ab4885fa18a00f47d122d16e38d78e6b3b0b8aa6fb782f77`. Only the public key belongs in Git.

See [B74 Bluetooth checks](B74.md#verification), [B73 handoff checks](B73.md#verification), [B72 playback checks](B72.md#verification), [B70 pairing checks](B70.md#verification) and the [B69 Bluetooth build profiles](lab/B69.md). The public profile keeps Multiroom hosting and the USB microphone test. Local Hey Jarvis inference does not fit alongside Bluetooth and hosting in this partition.

## Compile and verify

Run in `edition` using Python 3.11, PlatformIO, the [pinned framework](platformio.ini), and Python package `cryptography`. Choose short, empty paths outside the checkout. The build downloads SDK dependencies on first use. Check available disk space first.

```powershell
$board = "mangacast-wrover"
$version = 75
$public = "wrover/ota/mncast-release.der"
python -B wrover/lab/voice.py F:/mn-player --version $version --bt-host --public $public
python -B wrover/ota/configure.py F:/mn-recovery --board $board --public $public
python -B wrover/ota/host/test_release.py -v
```

The player must fit in 0x340000 bytes. Keep Recovery within 0xb0000 bytes. The Wi-Fi player and Recovery must both contain the pinned key and the production GitHub endpoints. Use [the emulator](lab/README.md) with a fresh virtual image and synthetic data for playback and network checks.

## Signing host only

Increment the numeric build version for every new player. Protect the private P-256 signing key separately. Set `MNCAST_SIGNING_KEY` to an external path. A user-scoped Windows DPAPI file with suffix `.dpapi` requires `pywin32` and the original signing profile. The host can also load a PEM on a protected signing machine. Keep a recoverable encrypted backup under maintainer control. Replacing the trust key requires a wired upgrade of both Recovery and player.

```powershell
python -B wrover/ota/host/release.py prepare --images F:/mn-player/emulation --board $board --public $public --key "$env:MNCAST_SIGNING_KEY" --out F:/mn-assets
python -B wrover/ota/host/release.py verify --assets F:/mn-assets --board $board --public $public --version $version
python -B wrover/ota/host/assemble.py --assets F:/mn-assets --board $board --public $public --version $version --recovery "F:/mn-recovery/artifacts/github/$board" --out F:/mn-simulation.bin
```

Never use a merged lab or simulation image on an existing device. It includes a blank settings area. Never upload an image built with a fixture CA, bench key or device settings.

On a test MnCast with a player newer than the live channel, leave audio running for two minutes without clicking **Check GitHub**. Check `/api/system` for one automatic check, the correct signed public version, state `current`, no install offer and no new audio errors. Check again manually over USB. Use the [isolated two-version test](B75.md#engineering-checks) for the actual offer and confirmation before publishing.

## Publish in this order

1. Push the exact source to `release/mncast-wrover`. Keep both WROVER releases out of **Latest** because Muse Radio S3 uses that feed.
2. Publish the immutable `wrover-b<N>` tag with `mangacast-wrover.bin`, the individual USB parts in a ZIP and checksums. Download anonymously and verify against local files.
3. Publish only the matching signed `mangacast-wrover.ota` on the persistent `wrover-updates` release. Preserve assets for all other models. Verify the public binary and the public 121-byte offer together with the command above. Keep previous binaries available for interrupted downloads.
4. Update the [Apps installer](https://github.com/RASPIAUDIO/raspiaudio.github.io/tree/main/SerialConfig) with versioned assets and hashes. Retain the allowlist of previously released MnCast Recovery fingerprints. Test the installer with Node and the settings bridge with Chrome. Check the live HTTPS downloads byte for byte.

| USB part | Offset | Source |
| --- | --- | --- |
| Bootloader | 0x1000 | Recovery build |
| Partition table | 0x8000 | Recovery build |
| OTA selection | 0xd000 | Two sectors from the verified assembly selecting the player |
| Recovery | 0x10000 | Recovery firmware.bin |
| Player | 0xc0000 | Signed release’s exact player binary |

Leave NVS at 0x9000–0xcfff and PHY at 0xf000–0xffff untouched on recognized upgrades. Verify all five parts and compare NVS before and after. Recovery uses a single player slot. An interrupted download can be retried, but this arrangement has no second full player for automatic rollback.
