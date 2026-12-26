"""Verify the linked ESP32 size probe offline. Run after platformio run."""
from pathlib import Path
import struct
import subprocess

out = Path(__file__).resolve().parent / '.pio/build/size_probe'
cache = (out / 'CMakeCache.txt').read_text(encoding='utf-8')
nm = next(row.split('=', 1)[1] for row in cache.splitlines() if row.startswith('CMAKE_NM:FILEPATH='))
symbols = subprocess.check_output([nm, '--defined-only', out / 'firmware.elf'], text=True)
names = {row.split()[-1] for row in symbols.splitlines() if row.split()}
required = {
    'esp_wifi_init', 'esp_wifi_set_mode', 'esp_wifi_connect',
    'lwip_socket', 'lwip_connect', 'lwip_recv',
    'esp_ota_begin', 'esp_ota_write', 'esp_ota_end', 'esp_ota_set_boot_partition',
    'mbedtls_sha256_starts', 'mbedtls_sha256_update', 'mbedtls_sha256_finish',
}
if required - names:
    raise SystemExit('Missing linked functions: ' + ', '.join(sorted(required - names)))
raw = (out / 'firmware.bin').read_bytes()
partitions = (out / 'partitions.bin').read_bytes()
if raw[0] != 0xe9 or raw[12:14] != bytes(2):
    raise SystemExit('Expected an ESP32 classic image')
if struct.pack('<HBBII', 0x50aa, 0, 0, 0x10000, 0xb0000) not in partitions:
    raise SystemExit('Wrong partition layout')
print(f'Wi-Fi, TCP, SHA-256, OTA symbols present. Application {len(raw):,} bytes, '
      f'{0xb0000 - len(raw):,} bytes free in 704 KiB.')
if len(raw) >= 0xb0000:
    raise SystemExit('Application must be smaller than 720,896 bytes.')
