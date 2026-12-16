# Installing the r35 network preview

This build targets the RASPIAUDIO Muse Radio S3 with 8 MiB of flash and 8 MiB of PSRAM. The [r35 file](../bin/MuseRadio-S3-r35-app.bin) contains the application only. It has no bootloader, partition table, saved credentials or station database.

## Updating an existing network preview

1. Close the USB configurator and serial monitor. Put the radio in bootloader mode using the hidden BOOT button inside the headphone jack during power-up. Select the radio’s bootloader port. The examples below use esptool 5 and a placeholder port `COMx`.
2. Read the installed partition table and run the [preflight check](../tools/check_r35.py) from the root of this checkout. The checker reads local files only. It checks the download against the published SHA-256, checks the chip target and compares the partition entries to [the preview layout](../partitions-network-preview.csv).

```sh
python -m esptool --chip esp32s3 --port COMx read-flash 0x8000 0xC00 installed-table.bin
python tools/check_r35.py installed-table.bin
```

3. Continue only if the check passes. If the device restarted after the read, enter bootloader mode again. Write the application at the start of the 4 MiB app slot.

```sh
python -m esptool --chip esp32s3 --port COMx write-flash 0x400000 bin/MuseRadio-S3-r35-app.bin
```

4. Wait for verification and reboot. The serial port can change. Reconnect in the USB configurator, check the firmware version and confirm your presets under **System → Radio Settings**.

## First install or a different layout

> [!WARNING]
> The older layout uses a different application address. An app-only update cannot migrate it. Initializing a filesystem replaces saved stations, Wi-Fi credentials and other local settings. Back up the device before changing its layout.

For developers setting up a blank, matching board, build the complete project and its default filesystem using the same profile. PlatformIO supplies the bootloader, partition table and firmware addresses. Use the USB bootloader port for both uploads, re-entering BOOT mode as needed.

```sh
python -m platformio run -e muse_radio_network_preview
python -m platformio run -e muse_radio_network_preview -t buildfs
python -m platformio run -e muse_radio_network_preview -t upload --upload-port COMx
python -m platformio run -e muse_radio_network_preview -t uploadfs --upload-port COMx
```

After startup, use the on-screen setup QR code or the USB configurator. The r35 hardware test used an app-only update on an existing preview radio. A fresh factory installation was not part of that test.
