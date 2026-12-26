# Preparing signed WROVER player updates offline

For the production channel, use the [MnCast release procedure](../../RELEASE.md). This guide covers the ESP-EMU bench tool for Muse Luxe, Muse Proto and the original MnCast. For each selected model it extracts the player, signs its manifest and verifies both files with a separately supplied public key. It never uploads files, creates a GitHub release or opens a device. All examples use disposable test keys.

## Build and check

Run these commands from `edition` with Python 3.11 or newer and `cryptography` installed. The release host was tested with `cryptography` 42.0.5. The build additionally needs the [WROVER toolchain](../../README.md).

Keep the test private key outside the repository. The test bench uses a P-256 private key in unencrypted PKCS#8 PEM and its public key in DER SubjectPublicKeyInfo format. Supply the trusted public key from the build environment. Do not select a key from a downloaded package. Existing S3 key material and manifests belong to a separate update system.

The default workflow builds, prepares and verifies all three players. The build directory contains one `emulation/<board>/` folder per model. The new output directory receives six files. Recovery and assembly use a separate, explicit model selection.

```powershell
$ErrorActionPreference = 'Stop'
$build = 'F:/w64g'
$n = 65
$pub = 'F:/wrkeys/test.der'
$key = 'F:/wrkeys/test.pem'
$out = "F:/wrover-lab/b$n-candidate"

python -B wrover/ota/host/test_release.py -v
if ($LASTEXITCODE) { throw 'Offline tests failed' }

python -B wrover/build.py $build --version $n --public $pub
if ($LASTEXITCODE) { throw 'Build failed' }

python -B wrover/ota/host/release.py prepare --images "$build/emulation" --key $key --public $pub --out $out
if ($LASTEXITCODE) { throw 'Preparation failed' }

python -B wrover/ota/host/release.py verify --assets $out --public $pub --version $n
if ($LASTEXITCODE) { throw 'Independent verification failed' }
```

For a private HTTPS fixture, supply its test CA with `--fixture <path-to-ca.pem>` on the **build** command. That produces a lab-only application. Do not distribute any image from this experiment. Use a fresh output directory for each preparation.

For a single model, add the same `--board` option to **all three** commands. For example, `--board muse-proto` builds and verifies only the Proto pair. The other choices are `muse-luxe` and `mangacast-wrover`. Omitting the option during verification requires files for every model. The [fault tests](../README.md#repeat-the-private-test) need another model's signed offer, so use the default set for those.

The signing command reads the integer `version` from each `bench.json`. All selected models must agree. Changing a filename or editing only the JSON cannot relabel a player. Preparation checks the 4 MiB source layout, blank settings, flash and application hashes, ESP32 header, project, embedded model, version, OTA marker, public key and target partition budget. A single-player source build can have ample space and still exceed the smaller OTA slot. An oversized application must be rebuilt. Never truncate a player.

## Output files

| Board | Signed manifest | Player only | Eight-byte target |
|---|---|---|---|
| Muse Luxe | `muse-luxe.ota` | `muse-luxe.bin` | `W64-LUXE` |
| Muse Proto | `muse-proto.ota` | `muse-proto.bin` | `W64-PROT` |
| MnCast | `mangacast-wrover.ota` | `mangacast-wrover.bin` | `W64-MNCA` |

The player comes from the source image at `0x10000`. The output contains no bootloader, partition table, Recovery or settings. Only the matching [signed Recovery layout](../rescue/lab.csv) can install it at the destination slot. The 4 MiB virtual flash, the player file and the manifest serve different purposes.

## Assemble an initial 4 MiB ESP-EMU image

This separate command combines a verified player with a **trusted local** Recovery build. The signed manifest authenticates only the player. The assembler checks the Recovery project, board, public key, download URL, ESP image checksums and layout. Choose a Recovery built from the same source revision with the same public key and HTTPS configuration.

The following example continues with the GitHub-mode lab assets above. Choose the same `$board` for Recovery and assembly. For the Proto-only example, set `$board = 'muse-proto'`. Use `--fixture` for both player and Recovery builds and select `artifacts/fixture` for isolated HTTPS tests. Run a fixture only inside the disconnected emulator namespace.

```powershell
$board = 'muse-luxe'
$stage = 'F:/wrgr'
$image = "F:/wrover-lab/b$n-$board.img"
python -B wrover/ota/configure.py $stage --board $board --public $pub
if ($LASTEXITCODE) { throw 'Recovery build failed' }
python -B wrover/ota/host/assemble.py --assets $out --public $pub --recovery "$stage/artifacts/github/$board" --board $board --version $n --out $image
if ($LASTEXITCODE) { throw 'Virtual flash assembly failed' }
```

By default NVS is erased. For migration tests add `--nvs path/to/converted.bin` from the [synthetic migration fixture](../../migrate/fixture.py) and [converter](../../migrate/migrate.py). Supply exactly 16 KiB of converted test settings with two pages left empty. Only the `mw64` and `muse_audio` namespaces are accepted. If Wi-Fi has been provisioned, use the lab credentials `raspiaudio-lab` and `emulation-only`. Never use a hardware dump or personal credentials.

The output filename must be new. The first selector at `0xd000` sets OTA sequence 1 to valid, selecting the verified player in `ota_0`. The second selector stays erased. Factory Recovery starts at `0x10000` and occupies up to `0xb0000` bytes (704 KiB). The player starts at `0xc0000` and occupies up to `0x340000` bytes (3.25 MiB). Test power cuts and a successful upgrade on separate disposable copies. The initial image and all subsequent updates stay in the emulator.

## Intended channel layout

The CLI checks the model-specific update URL embedded in each player and prints target locations without making requests. A test CA build prints the isolated test server instead. All selected models must use the same channel. The intended GitHub base path is `https://github.com/RASPIAUDIO/MuseRadio-DEMO/releases/download`.

1. The immutable build tag `wrover-b<N>` holds the verified `<board>.bin` for each model.
2. The stable channel tag `wrover-updates` holds the signed `<board>.ota` for each model. Update the channel only after every matching immutable player has been independently verified.
3. Keep both WROVER tags out of GitHub **Latest**. The S3 update path uses that feed. Never overwrite an existing versioned player. Choose a higher unused number for a new build.

The tool verifies signatures and revision consistency offline. It cannot determine which revisions already exist or are installed. Downgrade checks belong to the update client. A valid signature alone does not qualify a build for real hardware.

## Manifest layout

The manifest is exactly 121 bytes. All integers use little-endian order.

| Offset | Bytes | Contents |
|---:|---:|---|
| 0 | 8 | Board-specific target |
| 8 | 4 | Unsigned revision |
| 12 | 4 | Unsigned application length |
| 16 | 32 | SHA-256 digest of the complete player |
| 48 | 1 | DER signature length |
| 49 | 72 | DER-encoded ECDSA P-256 signature followed by zero padding |

The signature covers the first 48 bytes with SHA-256. Verification checks the exact length and padding, the supplied public key, board, revision, application length and digest. The offline tests use temporary keys, mutate each byte of a manifest and exercise mismatched keys, images, targets and revisions.
