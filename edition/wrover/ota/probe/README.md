# ESP32 WROVER recovery size probe

This is a build-only size measurement for a 704 KiB factory partition. **Do not flash it.** Its volatile entry flag defaults to false. It has no provisioning UI, real endpoint, trusted manifest, download protocol, update policy or recovery workflow.

It links the ESP-IDF 5.5 station and event loop, IPv4 DHCP, TCP read with timeouts, streaming SHA-256, OTA begin/write/abort/end and boot partition selection. The CMake component list includes PlatformIO's `__pio_env`. Wi-Fi client support retains WPA2 and WPA3. SoftAP, Enterprise, IPv6 and logging are disabled. The build uses size optimisation, silent assertions and nano formatting.

From the edition folder, copy the probe into a fresh short directory to avoid mixing generated SDK settings with the real player. Run the following in PowerShell.

```powershell
$probe = 'F:/w64rec/new-probe'
New-Item -ItemType Directory -Path $probe
Copy-Item -Path 'wrover/ota/probe/*' -Destination $probe -Recurse
Set-Location $probe
python -m platformio run -e size_probe -j 10
python measure.py
```

The check reads the ESP32 chip identifier, partition entry, linked symbols and the actual application image size. It does not open a serial port. A fit proves only that these libraries and call paths fit together. Signed metadata, transfer framing and failure handling still need a separate budget and tests.

PlatformIO 6.1.19 with ESP-IDF 5.5.4 produced a **530,192-byte** `firmware.bin`, leaving **190,704 bytes** under the 720,896-byte ceiling. Static RAM was 28,956 bytes. PlatformIO's percentage uses the larger OTA slot and its generated `firmware.factory.bin` puts the probe there. Only the standalone application binary is relevant to this size test.
