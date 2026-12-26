"""Offline tests. Optional integration fixtures load only release code sections."""
from argparse import ArgumentParser
import csv
from hashlib import sha256
from pathlib import Path
from struct import pack
import subprocess
import sys
import tempfile
import unittest

import fixture
import legacy
import migrate
import nvs

HERE = Path(__file__).resolve().parent
parser = ArgumentParser(description=__doc__)
parser.add_argument("--catalog", type=Path, help="Local raspiaudio.github.io release tree")
parser.add_argument("--serial", type=Path, help="Optional legacy SerialConfig/firmware directory")
parser.add_argument("--spiffsgen", type=Path)
parser.add_argument("--nvsgen", type=Path, help="Standalone ESP-IDF NVS generator for cross-checks")
args = parser.parse_args() if __name__ == "__main__" else parser.parse_args([])


def mutate(buf, offset):
    return buf[:offset] + bytes([buf[offset] ^ 1]) + buf[offset+1:]


class Storage(unittest.TestCase):
    def test_round_trip(self):
        rows = {("mw64",f"name{i}"): f"Émission nº {i}" for i in range(90)}
        rows.update({("mw64","volume"): 0, ("muse_audio","lms1"): bytes(129)})
        image = nvs.build(rows)
        self.assertEqual(nvs.read(image), rows)
        self.assertEqual(image[8192:], b"\xff"*8192)
        for offset in (5, 28, 32, 64, 128, 4096+128, 0x3008):
            with self.assertRaises(ValueError):
                nvs.read(mutate(image, offset))
        with self.assertRaises(ValueError):
            nvs.build({("mw64",f"url{i}"): "a"*256 for i in range(80)})

    def test_reject_duplicate_and_unfinished(self):
        data = bytearray(nvs.build({("mw64","a"): 1, ("mw64","b"): 2}))
        data[128:160] = data[96:128]
        with self.assertRaises(ValueError):
            nvs.read(data)
        # A committed deletion leaves the entry's bytes behind.
        data[32] &= ~(3 << 4)
        self.assertEqual(nvs.read(data), {("mw64","a"): 1})
        data[32] |= 1 << 4
        with self.assertRaises(ValueError):
            nvs.read(data)

    def test_legacy_presets(self):
        files = {"/nameS": b"Lab\r\nSecond\n", "/linkS": b"http://a/live \nhttps://b/\n",
                 "/volume": b"00", "/station": b"01"}
        for board, maximum in ((legacy.LUXE, b"33"), (legacy.MN, b"21"), (legacy.PROTO, b"15")):
            out, report = {}, {}
            migrate.presets(board, files, out, report)
            self.assertEqual((out["mw64","preset"],out["mw64","volume"]), (1,0))
            self.assertEqual((out["mw64","url0"],report["trimmed_urls"]), ("http://a/live",1))
            migrate.presets(board, dict(files, **{"/volume":maximum}), out, report)
            self.assertEqual(out["mw64","volume"], 100)
            for key, value in (("/volume",b"99"),("/station",b"02"),("/station",b"x1"),
                               ("/linkS",b"http://a\n"),("/nameS",b"Lab\nBad"),
                               ("/linkS",b"http://a\njavascript:void(0)\n"),
                               ("/linkS",b"http://a\nhttp://a:b@lab/a\n")):
                with self.assertRaises(ValueError):
                    migrate.presets(board, dict(files, **{key:value}), {}, {})

    @unittest.skipUnless(args.nvsgen, "provide --nvsgen")
    def test_esp_idf_compatibility(self):
        # The old ESP-IDF CSV generator measures Unicode code points rather
        # than string bytes. Compare ASCII here, test UTF-8 separately.
        values = {("mw64","ssid"):fixture.SSID, ("mw64","volume"):38,
                  ("mw64","name0"):"Lab", ("mw64","eqlegacy"):bytes(range(12)),
                  ("muse_audio","lms1"):bytes(129)}
        with tempfile.TemporaryDirectory(dir=HERE) as name:
            folder = Path(name)
            with (folder/"seed.csv").open("w", newline="", encoding="utf-8") as f:
                out = csv.writer(f)
                out.writerow(["key","type","encoding","value"])
                last = None
                for (ns, key), value in values.items():
                    if last != ns:
                        out.writerow([ns,"namespace","",""])
                        last = ns
                    enc = {str:"string",bytes:"hex2bin",int:"u8"}[type(value)]
                    out.writerow([key,"data",enc,value.hex() if enc=="hex2bin" else value])
            for version in (1, 2):
                subprocess.run([sys.executable, "-B", str(args.nvsgen.resolve()), "generate",
                                "seed.csv","seed.bin","0x4000","--version",str(version)], cwd=folder,
                               stdout=subprocess.DEVNULL, check=True)
                encoded = (folder/"seed.bin").read_bytes()
                self.assertEqual(nvs.read(encoded), values)
                if version == 2:
                    # IDF seals the active page and initializes unused ones.
                    self.assertEqual(encoded[4:4096], nvs.build(values)[4:4096])


@unittest.skipUnless(args.catalog, "provide --catalog for actual released code")
class Catalog(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.images = {(board,fw):fixture.make(args.catalog, board, fw, args.spiffsgen, args.serial)
                      for board,fw in legacy.IMAGES
                      if fw in ("radio","squeezelite") or (args.serial and fw.startswith("serial"))}

    def test_public_layouts(self):
        for (board,fw),(image,exp) in self.images.items():
            with self.subTest(board=board,firmware=fw):
                data, report = migrate.convert(image, board)
                self.assertEqual(len(data), 0x4000)
                self.assertEqual(report["source_sha256"], sha256(image).hexdigest())
                self.assertEqual(report["firmware"], fw)
                self.assertEqual(report["backup_only"], [])
                self.assertNotIn(b"must stay in backup", data)
                self.assertNotIn(b"fake-lab-ap", data)
                vals = nvs.read(data)
                self.assertEqual(vals["mw64","ssid"], fixture.SSID)
                self.assertEqual(vals["mw64","pass"], fixture.PASSWORD)
                self.assertEqual(vals.get(("mw64","volume"),30), exp["volume"])
                self.assertEqual(vals.get(("mw64","profile"),0), exp["profile"])
                self.assertEqual(vals.get(("mw64","optical"),0), exp["optical"])
                if fw == "radio":
                    self.assertEqual(vals["mw64","count"], 19)
                    for i, row in enumerate(exp["presets"]):
                        self.assertEqual(vals["mw64",f"name{i}"], row["name"])
                        self.assertEqual(vals["mw64",f"url{i}"], row["url"])
                else:
                    self.assertEqual(vals["muse_audio","lms1"], pack("<B64s64s",1,b"Lab legacy",b"10.89.0.1"))
                    self.assertEqual(vals["muse_audio","airplay2"], 1)
                    self.assertNotIn(("mw64","url0"), vals)
                    if fw.startswith("serial"):
                        self.assertEqual(vals["mw64","eqlegacy"], pack("<10bBB",-3,1,2,-1,0,0,0,-3,1,0,1,1))
                        self.assertTrue(report["normalized_loudness"])

    def test_damaged_and_wrong_board(self):
        for (board,fw),(image,_) in self.images.items():
            for other in legacy.BOARDS.keys() - {board}:
                with self.assertRaises(ValueError):
                    migrate.convert(image,other,allow_backup_only=True)
            extra = (0x100200,legacy.FS_START[board]+252) if fw=="radio" else (0x150200,0x3f0040)
            for offset in (0x8002,0x9040,0x10000,*extra):
                with self.assertRaises(ValueError):
                    migrate.convert(mutate(image, offset),board,allow_backup_only=True)
            with self.assertRaises(ValueError):
                migrate.convert(image[:-1], board)

    def test_proto_dual_slot(self):
        image = self.images[legacy.PROTO,"radio"][0]
        self.assertEqual(image[0x150000:0x290000], b"\xff"*0x140000)
        for offset in (0xe000, 0xe01c, 0xf000):
            with self.assertRaisesRegex(ValueError, "boot selection"):
                migrate.convert(mutate(image,offset), legacy.PROTO, allow_backup_only=True)
        files = {k[1:]:v for k,v in legacy.spiffs(image[0x290000:]).items()}
        files.update(volume=b"16")
        bad = image[:0x290000]+fixture.filesystem(files,args.spiffsgen,0x170000)
        with self.assertRaisesRegex(ValueError, "out of range"):
            migrate.convert(bad, legacy.PROTO, allow_backup_only=True)
        values = nvs.read(image[0x9000:0xe000])
        values["eeprom","eeprom"] = values["eeprom","eeprom"][:-1]
        bad = image[:0x9000]+nvs.build(values,0x5000)+image[0xe000:]
        with self.assertRaisesRegex(ValueError, "EEPROM"):
            migrate.convert(bad, legacy.PROTO, allow_backup_only=True)

    def test_proto_profile_and_shared_apps(self):
        image = self.images[legacy.PROTO,"squeezelite"][0]
        cfg = nvs.read(image[0x3f0000:])
        for key,val in (("target","muse"), ("dac_config",""), ("rotary_config","A=32"),
                        ("display_config","SH1106"), ("set_GPIO","21=ir"),
                        ("i2c_config","sda=18"), ("spdif_config","bck=5,ws=25,do=4"),
                        ("autoexec1","squeezelite -o SPDIF")):
            bad = image[:0x3f0000]+nvs.build(cfg|{("config",key):val},0x10000)
            with self.assertRaises(ValueError):
                migrate.convert(bad,legacy.PROTO,allow_backup_only=True)
        # Test both sides of the collision even with the two USB apps absent.
        for fw in ("squeezelite","serial","serial-old"):
            if (legacy.PROTO, fw) not in self.images:
                continue
            proto = self.images[legacy.PROTO,fw][0]
            mn = self.images[legacy.MN,fw][0]
            if fw.startswith("serial"):
                self.assertEqual(proto[0x150000:0x3f0000], mn[0x150000:0x3f0000])
            for board,src,foreign in ((legacy.PROTO,proto,mn), (legacy.MN,mn,proto)):
                for bad in (src[:0x3f0000]+foreign[0x3f0000:],
                            foreign[:0x150000]+src[0x150000:]):
                    with self.assertRaises(ValueError):
                        migrate.convert(bad,board,allow_backup_only=True)

    def test_changed_controls_and_capacity(self):
        board = legacy.LUXE
        image = self.images[board,"radio"][0]
        files = {k[1:]:v for k,v in legacy.spiffs(image[0x310000:]).items()}
        files.update(station=b"18", volume=b"00")
        data,_ = migrate.convert(image[:0x310000]+fixture.filesystem(files,args.spiffsgen), board)
        settings = nvs.read(data)
        self.assertEqual((settings["mw64","preset"],settings["mw64","volume"]), (18,0))
        files.update(linkS=b"https://lab/s.mp3\n"*64, nameS=b"Simple\n"*64)
        oversized = image[:0x310000]+fixture.filesystem(files,args.spiffsgen)
        with self.assertRaisesRegex(ValueError, "two NVS pages"):
            migrate.convert(oversized, board, allow_backup_only=True)

    def test_fail_closed_services(self):
        board = legacy.MN
        image = self.images[board,"squeezelite"][0]
        cfg = nvs.read(image[0x3f0000:])

        def altered(**values):
            return image[:0x3f0000]+nvs.build(dict(cfg)|{("config",k):v for k,v in values.items()},0x10000)

        for overrides in (dict(dac_config="model=I2S,bck=5,ws=25,do=26,mute=21:0"),
                          dict(spdif_config="bck=5,ws=25,do=12"), dict(enable_airplay="maybe"),
                          dict(autoexec1="squeezelite -s bad;server"), dict(equalizer="-15,0,0,0,0,0,0,0,0,0"),
                          dict(autoexec1="squeezelite -n x -n y"), dict(autoexec1="squeezelite -n -s lab")):
            with self.assertRaises(ValueError):
                migrate.convert(altered(**overrides),board,allow_backup_only=True)
        changed = altered(autoexec="0",enable_airplay="n",autoexec1="squeezelite -o I2S -n 'Study'",
                          enable_bt_sink="1")
        with self.assertRaisesRegex(ValueError, "backup-only"):
            migrate.convert(changed, board)
        data, report = migrate.convert(changed, board, allow_backup_only=True)
        self.assertEqual(report["backup_only"], ["extra_settings"])
        vals = nvs.read(data)
        self.assertEqual(vals["muse_audio","airplay2"], 0)
        self.assertEqual(vals["muse_audio","lms1"], pack("<B64s64s",0,b"Study",b""))
        self.assertEqual(vals["mw64","optical"], 0)

    def test_cli_no_overwrite_and_redaction(self):
        board = legacy.LUXE
        image = self.images[board,"radio"][0]
        with tempfile.TemporaryDirectory(dir=HERE) as name:
            folder = Path(name)
            source, out = folder/"legacy.bin", folder/"nvs.bin"
            source.write_bytes(image)
            for target, code in ((source,1),(out,0),(out,1)):
                proc = subprocess.run([sys.executable,"-B",str(HERE/"migrate.py"),"--board",board,
                                       "--source",str(source),"--output",str(target)],
                                      text=True,capture_output=True)
                self.assertEqual(proc.returncode,code)
                for secret in (fixture.SSID,fixture.PASSWORD,fixture.BASE):
                    self.assertNotIn(secret, proc.stdout+proc.stderr)
            self.assertEqual(out.read_bytes(),migrate.convert(image,board)[0])
            self.assertEqual(source.read_bytes(),image)


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]], verbosity=2)
