# Muse Radio B58 · Multiroom pairing tests

## Reproduction on B57

Two ESP32-S3 emulators used a private network. A separate aiosendspin 12.1.1 server reproduced the idle connection reported by Music Assistant. The client admitted that connection before the two front panels opened Multiroom. A delayed response on the initial connection made the first pairing fail with group error 111 before the six-digit prompt. No audio frames were sent. Without the added delay the same setup could instead stay on Connecting.

## Change on the sender

Request pairing directly for the already discovered player when the first inactive connection loses arbitration. Check the client ID before calling Sendspin. Allow one recovery from a lost pairing connection before the first code request. Preserve the regular code check, cancellation and authorization. Handle temporary transport failures separately.

## Results

| Scenario | Sender | Receiver | Last frame count | Group failures |
|---|---|---|---:|---:|
| Idle server on both, first pairing | B58 | B58 | 297,216 | 0 |
| Remembered pair | B58 | B58 | 296,064 | 0 |
| Idle server on receiver | B58 | B57 | 312,192 | 0 |
| First transport connection dropped | B58 | B58 | 327,168 | 0 |
| First pairing without existing server | B57 | B57 | 216,576 | 0 |
| Idle server connected after pairing | B57 | B57 | 211,968 | 0 |

The receiver reported paired, playing and clock synchronized at every sampled playback point. Front panel runs used private emulation controls. An incorrect digit kept audio off and allowed cancellation. The standard image was also tested with manual pairing, a missing initial token and receiver loss. This test used aiosendspin in place of a full Music Assistant installation. Two physical radios still need an acoustic test.

## Workaround for B57

Temporarily stop the Sendspin server before first pairing. Keep Sendspin enabled on the radios. Pair through Settings → Multiroom and leave the roles unchanged. Restart the server. In the emulator the saved pair could reconnect while that server was connected.

## Standard build

The application occupies 5,123,264 bytes of its 5 MiB partition, leaving 119,616 bytes free. The signed OTA player and the USB player use this same binary. The emulation controls are absent from this build.
