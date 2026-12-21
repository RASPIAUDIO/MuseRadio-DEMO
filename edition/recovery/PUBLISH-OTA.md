# Publishing a Muse Radio OTA update

The Muse checks the **Latest** release of [RASPIAUDIO/MuseRadio-DEMO](https://github.com/RASPIAUDIO/MuseRadio-DEMO/releases). Every compatible radio can see the offer. Installation requires confirmation on the radio. The [USB installer](https://apps.raspiaudio.com/SerialConfig/?device=muse-s3) has its own release process.

## Check the starting point

- Use a Muse Radio ESP32-S3 with 8 MiB flash and signed Recovery B from B24 or later. Check `layout` and `firmware` at `http://<radio-ip>/api/system`. Earlier layouts need USB migration. See [the B25 test record](B25-TESTS.md) for a previous update.
- Check existing tags, drafts and deployed versions. Choose a strictly higher number and never reuse it. For example, after B34 use 35 if still available. Keep the two asset names fixed.
- Review and commit the source, public trust header and release notes. Exclude private keys, local test credentials, flash backups and build folders. Verify the origin and use the exact source commit that produced the candidate.
- Use the provisioned Windows account on the [build workstation](../../AGENTS.md). Keep a recoverable private backup of the signing key. Never run `--init` for an update. Installed radios trust the existing public key.

## Build and sign

Run these blocks in one PowerShell session at the repository root. Adjust the drive and revision. Use new paths for a retry.

```powershell
$ErrorActionPreference = 'Stop'
$n = 35
$tag = "muse-b-$n"
$repo = 'RASPIAUDIO/MuseRadio-DEMO'
$work = "F:\mb$n"
$build = "$work\build-b\muse_radio_squeezelite"
$out = "F:\mr-recovery\release$n"
$key = "$env:LOCALAPPDATA\MuseRadioOTA\muse-b.dpapi"
if (!(Test-Path -LiteralPath $key -PathType Leaf)) { throw 'Signing key missing' }
if ((Test-Path -LiteralPath $work) -or (Test-Path -LiteralPath $out)) { throw 'Choose fresh paths' }
git ls-files --error-unmatch edition/recovery/prepare.py edition/recovery/ota/MuseTrust.h
if ($LASTEXITCODE) { throw 'Missing OTA sources' }
$changes = git status --porcelain
if ($LASTEXITCODE -or $changes) { throw 'Review and commit the changes first' }
$commit = git rev-parse HEAD
if ($LASTEXITCODE) { throw 'Missing source commit' }
git remote get-url origin
if ($LASTEXITCODE) { throw 'Missing remote' }
Write-Host "Verify $repo and $commit before continuing"
```

```powershell
python edition/recovery/prepare.py $work $n
if ($LASTEXITCODE) { throw 'Build failed' }
python edition/recovery/release.py --key $key --build $build --number $n --out $out
if ($LASTEXITCODE) { throw 'Signing failed' }
if ((Get-Item "$out\muse-b.v1").Length -ne 121) { throw 'Invalid manifest length' }
if ((Get-FileHash "$build\firmware.bin").Hash -ne (Get-FileHash "$out\muse-radio-b.bin").Hash) {
    throw 'Player differs from build'
}
Get-ChildItem -LiteralPath $out -File | Get-FileHash -Algorithm SHA256
```

[prepare.py](prepare.py) stages the layout B build. [release.py](release.py) checks the board, revision, partition table, 5 MiB limit and signing key. It signs the manifest containing the player digest. The OTA changes only the application.

## Validate the exact candidate

Use the [isolated lab](README.md#reproducing-the-lab) and [fixture setup](OTA.md#emulator). Set BUILD to the candidate build directory, RELEASE to the signed output directory, FIXTURE to the simulated starting build and BASELINE to the player pinned to the rescue image. Run [run.sh](lab/run.sh) from an empty disposable directory with synthetic data. Use a separate directory for each rerun.

Confirm that a missing or invalid manifest, timeout and user refusal leave the player unchanged. Check explicit approval, a damaged download, an interrupted write, a cold retry, the running version, presets, mute and volume. Stop on any failure. A private test feed must never be embedded in the public player.

## Publish the OTA

Pushing a public tag exposes its source even while the release is a draft. After review, push the branch and create the annotated tag for the tested commit.

```powershell
git push origin HEAD:refs/heads/codex/muse-radio-recovery-b
if ($LASTEXITCODE) { throw 'Branch push failed' }
git tag -a $tag $commit -m "Muse Radio unified firmware B$n"
if ($LASTEXITCODE) { throw 'Tag unavailable' }
git push origin "refs/tags/$tag"
if ($LASTEXITCODE) { throw 'Tag push failed' }
```

1. [Create a GitHub release](https://github.com/RASPIAUDIO/MuseRadio-DEMO/releases/new) from the existing tag. Verify the commit. Include installation instructions, changes, known limits and the player SHA-256.
2. Upload **muse-b.v1** and **muse-radio-b.bin** directly from the signed directory. Save a draft and verify both assets before publishing. A draft sends no notification.
3. Leave **This is a pre-release** unchecked and select **Set as latest release**. Publish when the version is ready for all compatible devices. Another Latest release without this manifest would break discovery.

## Check the public files

```powershell
$base = "https://github.com/$repo/releases"
$urls = @{
    'muse-b.v1' = "$base/latest/download/muse-b.v1"
    'muse-radio-b.bin' = "$base/download/$tag/muse-radio-b.bin"
}
foreach ($name in $urls.Keys) {
    $tmp = [System.IO.Path]::GetTempFileName()
    try {
        curl.exe --fail --silent --show-error --location --max-time 120 --output $tmp $urls[$name]
        if ($LASTEXITCODE) { throw "Cannot fetch $name" }
        if ((Get-FileHash $tmp).Hash -ne (Get-FileHash "$out\$name").Hash) { throw "Wrong digest for $name" }
        Write-Host "OK $name"
    } finally {
        Remove-Item -LiteralPath $tmp
    }
}
```

On an older compatible test device, send `ota check` over serial or connect Wi-Fi and wait about 30 seconds after boot. Automatic checks repeat daily. On B38 and later, click the station dial on the blue offer, then click it again within 45 seconds on the orange confirmation. On B24–B37, hold the station dial for 1.5 seconds, release, then press again within 12 seconds to confirm. The volume dial defers the update. Keep power connected.

| Status in `/api/system` | Meaning |
|---|---|
| `available` | Check that `update_version` matches the candidate. Approval is pending. |
| `current` | Check `firmware` against the signed revision and `layout` against B. |
| `no_release` or HTTP 404 | Check Latest and the manifest filename. |
| `invalid` | Check the manifest, target and signature. Pause rollout if uncertain. |
| `offline` | Check Wi-Fi and GitHub access. The player retries in about an hour. |

## Update the web installer separately

Pin the same player with `python edition/recovery/pin_image.py "$out\muse-radio-b.bin"` and run `python -m platformio run -d edition/recovery -e rescue`. Verify the pinned digest and partition table. In [the website repository](https://github.com/RASPIAUDIO/raspiaudio.github.io), add versioned player and rescue files to `SerialConfig/firmware/s3`. Update the hashes, installer, tests, cache versions, product card and release links. The player goes at **0x300000** and Recovery at **0x10000**. Never use a legacy 0x400000 destination or the merged factory image. Run `node --test SerialConfig/test-muse-install.mjs`, check the desktop and phone layouts, then publish and compare the public downloads with the staged files.

## If a release fails

Restore the previous compatible Latest release to stop new offers. A device may have cached an offer. Keep the old tagged assets available for cold retries. Installed radios reject lower revisions. To restore known good code, rebuild it with a higher revision and sign again. If a valid image fails to boot, follow [the recovery procedure](README.md#one-time-migration-and-fallback). There is no second player slot for automatic rollback.

[Managing GitHub releases](https://docs.github.com/en/repositories/releasing-projects-on-github/managing-releases-in-a-repository) · [Linking to Latest](https://docs.github.com/en/repositories/releasing-projects-on-github/linking-to-releases)
