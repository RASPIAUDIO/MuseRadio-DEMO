"""Offline test vectors. All keys and player fixtures are disposable."""
from contextlib import redirect_stdout
from functools import reduce
from io import StringIO
from operator import xor
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import assemble
import release as ota


def esp_image(project, payload, minimum):
    # Synthetic ESP32 application descriptor and single segment, never executable.
    header = bytearray(24)
    header[0:2] = b"\xe9\x01"
    header[23] = 1
    segment = bytearray(256)
    segment[0:4] = b"2T\xcd\xab"
    segment[16] = ord("1")
    segment[48:48+len(project)] = project
    segment.extend(payload)
    segment.extend(b"\0" * max(0, minimum - len(segment)))
    segment.extend(b"\0" * (-len(segment) % 4))
    image = header + ota.struct.pack("<II", 0x3f400020, len(segment)) + segment
    image.extend(b"\0" * (15 - len(image) % 16))
    image.append(reduce(xor, segment, 0xef))
    return bytes(image) + ota.sha256(image).digest()


def table(layout):
    entries = bytearray(b"\xff" * 0xc00)
    for i, (name, entry) in enumerate(layout.items()):
        ota.struct.pack_into("<HBBII16sI", entries, i*32, 0x50aa, *entry, name.encode(), 0)
    return entries


class ReleaseTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.images, self.assets = self.root / "build", self.root / "assets"
        self.key = ota.ec.generate_private_key(ota.ec.SECP256R1())
        self.public = self.key.public_key()
        self.pem = self.root / "test.pem"
        self.pem.write_bytes(self.key.private_bytes(
            ota.ser.Encoding.PEM, ota.ser.PrivateFormat.PKCS8, ota.ser.NoEncryption()))
        self.der = self.root / "test.der"
        self.der.write_bytes(ota.spki(self.public))
        self.board = "muse-luxe"

    def app(self, board, version=65, marker=None, extra=b"", origin=ota.BASE):
        segment = bytearray(f"{board}\0".encode())
        segment.extend(f"2.0-squeezelite-b{version}-wrover\0".encode())
        segment.extend((marker or f"mwota:{board}:{version}\0").encode())
        segment.extend(f"{origin}/wrover-updates/{board}.ota\0".encode())
        segment.extend(self.der.read_bytes() + extra)
        return esp_image(b"muse_wrover_lab", segment, ota.PLAYER_MIN)

    def fixture(self, board, version=65, origin=ota.BASE):
        folder = self.images / board
        folder.mkdir(parents=True)
        flash = bytearray(b"\xff" * ota.FLASH)
        flash[0x8000:0x8c00] = table(ota.SOURCE)
        app = self.app(board, version, origin=origin)
        flash[0x10000:0x10000+len(app)] = app
        meta = dict(board=board, version=version, psram=ota.FLASH, emulator_only=True, signed_ota=True,
                    chip="esp32", https_fixture=origin == ota.FIXTURE,
                    application_offset=0x10000, application_bytes=len(app),
                    application_free=ota.FLASH-0x10000-len(app),
                    application_sha256=ota.sha256(app).hexdigest(),
                    virtual_flash_sha256=ota.sha256(flash).hexdigest())
        (folder / "virtual-4M.bin").write_bytes(flash)
        (folder / "bench.json").write_text(ota.json.dumps(meta))
        return folder

    def test_roundtrip(self):
        for board in ota.TARGETS:
            self.fixture(board)
        with redirect_stdout(StringIO()):
            ota.main(["prepare", "--public", str(self.der), "--key", str(self.pem),
                      "--images", str(self.images), "--out", str(self.assets)])
            ota.main(["verify", "--public", str(self.der), "--assets", str(self.assets),
                      "--version", "65"])
        self.assertEqual(len(list(self.assets.iterdir())), 2 * len(ota.TARGETS))
        for board, tag in ota.TARGETS.items():
            raw = (self.assets / f"{board}.bin").read_bytes()
            manifest = (self.assets / f"{board}.ota").read_bytes()
            self.assertTrue(raw == self.app(board), "Player changed during extraction")
            self.assertEqual(len(manifest), 121)
            self.assertEqual(ota.struct.unpack("<8sII32s", manifest[:48]),
                             (tag, 65, len(raw), ota.sha256(raw).digest()))
            self.public.verify(manifest[49:49+manifest[48]], manifest[:48],
                               ota.ec.ECDSA(ota.hashes.SHA256()))
        with self.assertRaises(ValueError):
            ota.prepare(self.images, self.assets, ota.TARGETS, self.public, self.pem)

    def test_isolated_channel(self):
        self.fixture(self.board, origin=ota.FIXTURE)
        self.fixture("mangacast-wrover")
        self.fixture("muse-proto")
        with patch.object(ota, "sign") as sign:
            with self.assertRaisesRegex(ValueError, "Cannot mix"):
                ota.prepare(self.images, self.assets, ota.TARGETS, self.public, self.pem)
            sign.assert_not_called()
        transcript = StringIO()
        with redirect_stdout(transcript):
            ota.prepare(self.images, self.assets, [self.board], self.public, self.pem)
        self.assertIn("Never publish", transcript.getvalue())
        self.assertIn(ota.FIXTURE, transcript.getvalue())
        self.assertNotIn(ota.BASE, transcript.getvalue())

    def recovery(self, board, origin, spki=None, layout=None):
        boot = esp_image(b"", b"boot", 512)
        rescue = esp_image(b"mw_rescue", f"MW: Recovery %s\n\0{board}\0".encode() +
                           f"{origin}/wrover-b%u/{board}.bin\0".encode() +
                           (spki or self.der.read_bytes()), 1024)
        (self.root / "bootloader.bin").write_bytes(boot)
        (self.root / "partitions.bin").write_bytes(table(layout or assemble.LAYOUT))
        (self.root / "firmware.bin").write_bytes(rescue)
        return rescue

    def test_virtual_image(self):
        for i, board in enumerate(ota.TARGETS):
            origin = (ota.BASE, ota.FIXTURE, ota.FIXTURE)[i]
            self.fixture(board, origin=origin)
            assets = self.assets / board
            with redirect_stdout(StringIO()):
                ota.prepare(self.images, assets, [board], self.public, self.pem)
            rescue = self.recovery(board, origin)
            out = self.root / f"{board}.img"
            args = ["--assets", str(assets), "--public", str(self.der), "--recovery", str(self.root),
                    "--board", board, "--version", "65", "--out", str(out)]
            expected = b"\xff" * 0x4000
            if i:
                nvs = self.root / "converted.bin"
                expected = assemble.nvs.build({("mw64", "ssid"): "raspiaudio-lab",
                                               ("mw64", "pass"): "emulation-only",
                                               ("mw64", "volume"): 36})
                nvs.write_bytes(expected)
                args.extend(["--nvs", str(nvs)])
            with redirect_stdout(StringIO()):
                assemble.main(args)
            data = out.read_bytes()
            self.assertEqual(len(data), 0x400000)
            self.assertTrue(data[0x9000:0xd000] == expected)
            self.assertEqual(data[0xd000:0xd020], b"\1\0\0\0" + b"\xff"*20 +
                             b"\2\0\0\0" + bytes.fromhex("9a984347"))
            self.assertEqual(set(data[0xd020:0x10000]), {255})
            self.assertTrue(data[0x10000:0x10000+len(rescue)] == rescue)
            player = (assets / f"{board}.bin").read_bytes()
            self.assertTrue(data[assemble.PLAYER:assemble.PLAYER+len(player)] == player)
            with self.assertRaises(ValueError):
                assemble.assemble(assets, self.public, self.root, board, 65, out)

    def test_reject_migration_mixups(self):
        self.fixture(self.board)
        with redirect_stdout(StringIO()):
            ota.prepare(self.images, self.assets, [self.board], self.public, self.pem)
        out = self.root / "test.bin"
        for kwargs in ({"board": "mangacast-wrover"}, {"origin": ota.FIXTURE},
                       {"spki": b"another key"}, {"layout": ota.SOURCE}):
            self.recovery(**{"board": self.board, "origin": ota.BASE, **kwargs})
            with self.assertRaises(ValueError):
                assemble.assemble(self.assets, self.public, self.root, self.board, 65, out)
            self.assertFalse(out.exists())
        self.recovery(self.board, ota.BASE)
        nvs = self.root / "bad.bin"
        for raw in (b"", b"\0" * 0x4000, assemble.nvs.build({("mw-update", "writing"): 1}),
                    assemble.nvs.build({("mw64", "ssid"): "outside-lab"})):
            nvs.write_bytes(raw)
            with self.assertRaises(ValueError):
                assemble.assemble(self.assets, self.public, self.root, self.board, 65, out, nvs)
            self.assertFalse(out.exists())

    def test_recovery_geometry(self):
        source = Path(__file__).resolve().parents[1] / "rescue" / "lab.csv"
        regions = {}
        for line in source.read_text().splitlines():
            if line.strip() and not line.startswith("#"):
                name, _, _, start, size = line.split(",")
                regions[name] = (int(start, 0), int(size, 0))
        self.assertEqual(regions, {k: v[2:] for k, v in assemble.LAYOUT.items()})

    def test_bad_esp_images(self):
        good = self.app(self.board)
        for index in (0, 1, 12, 23, 28, 32, 80, -33):
            blob = bytearray(good)
            blob[index] ^= 1
            # A matching footer alone cannot establish that the image is structurally usable.
            blob[-32:] = ota.sha256(blob[:-32]).digest()
            with self.subTest(index=index), self.assertRaises(ValueError):
                ota.check_player(bytes(blob), self.board, 65, self.public)
        with self.assertRaises(ValueError):
            ota.check_player(good[:ota.PLAYER_MIN-1], self.board, 65, self.public)

    def test_reject_invalid_wire_data(self):
        app = self.app(self.board)
        good = ota.sign(self.board, 65, app, self.key)
        for offset in range(121):
            altered = bytearray(good)
            altered[offset] ^= 1
            with self.subTest(offset=offset), self.assertRaises(ValueError):
                ota.verify(self.board, 65, app, bytes(altered), self.public)
        other = ota.ec.generate_private_key(ota.ec.SECP256R1()).public_key()
        for board, revision, data, manifest, public in (
                (self.board, 65, app, good, other),
                ("mangacast-wrover", 65, app, good, self.public),
                (self.board, 66, app, good, self.public),
                (self.board, 65, app, good[:120], self.public),
                (self.board, 65, app, good + b"\0", self.public),
                (self.board, 65, app[:-1], good, self.public)):
            with self.assertRaises(ValueError):
                ota.verify(board, revision, data, manifest, public)

    def test_reject_build_confusion(self):
        app = self.app(self.board)
        for data in (app[:-1] + bytes([app[-1] ^ 1]),
                     self.app(self.board, 66),
                     self.app(self.board, marker="mwota:mangacast-wrover:65\0"),
                     self.app(self.board, extra=b"2.0-squeezelite-b64-wrover\0"),
                     self.app("mangacast-wrover"),
                     self.app(self.board, extra=b"x" * ota.PLAYER_MAX)):
            with self.assertRaises(ValueError):
                ota.check_player(data, self.board, 65, self.public)
        for number in [63, 65.0, False, "65", 1000000]:
            with self.subTest(number=number), self.assertRaises(ValueError):
                ota.check_version(number)
        other = ota.ec.generate_private_key(ota.ec.SECP256R1()).public_key()
        with self.assertRaises(ValueError):
            ota.check_player(app, self.board, 65, other)
        with self.assertRaises(ValueError):
            ota.load_private(self.pem, other)
        with self.assertRaises(ValueError):
            ota.spki(ota.ec.generate_private_key(ota.ec.SECP384R1()).public_key())

    def test_reject_mixed_builds_before_signing(self):
        folder = self.fixture(self.board)
        self.fixture("mangacast-wrover", 66)
        self.fixture("muse-proto")
        with patch.object(ota, "sign") as sign:
            with self.assertRaises(ValueError):
                ota.prepare(self.images, self.assets, ota.TARGETS, self.public, self.pem)
            sign.assert_not_called()
        self.assertFalse(self.assets.exists())
        original = ota.json.loads((folder / "bench.json").read_bytes())
        for field, value in (("version", 66), ("application_bytes", 1), ("application_offset", 0),
                             ("virtual_flash_sha256", ""), ("application_sha256", ""),
                             ("emulator_only", False), ("signed_ota", False), ("board", "other"),
                             ("https_fixture", True)):
            (folder / "bench.json").write_text(ota.json.dumps({**original, field: value}))
            with self.subTest(field=field), self.assertRaises(ValueError):
                ota.read_player(self.images, self.board, self.public)


if __name__ == "__main__":
    unittest.main()
