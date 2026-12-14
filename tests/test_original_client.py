import json
import struct
import tempfile
import unittest
from pathlib import Path
from scripts.verify_original_client import inspect, SCHEMA


def pe_fixture():
    b = bytearray(1024)
    b[:2] = b"MZ"
    struct.pack_into("<I", b, 60, 0x80)
    b[0x80:0x84] = b"PE\0\0"
    struct.pack_into("<HHIIIHH", b, 0x84, 0x14c, 1, 123, 0, 0, 224, 2)
    opt = 0x98
    struct.pack_into("<H", b, opt, 0x10b)
    struct.pack_into("<I", b, opt + 16, 0x1000)
    struct.pack_into("<II", b, opt + 56, 0x2000, 512)
    struct.pack_into("<H", b, opt + 68, 2)
    sec = opt + 224
    b[sec:sec+5] = b".text"
    struct.pack_into("<IIII", b, sec+8, 512, 0x1000, 512, 512)
    struct.pack_into("<I", b, sec+36, 0x60000020)
    return b


class OriginalClientTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        root = Path(self.tmp.name)
        self.client = root / "client"
        self.client.mkdir()
        self.game = self.client / "Game.exe"
        self.game.write_bytes(pe_fixture())
        (self.client / "Data.sah").write_bytes(b"SAHfixture")
        (self.client / "data.saf").write_bytes(b"fixture")
        self.manifest = root / "expected.json"

    def test_inspect_and_compare(self):
        result = inspect(self.client)
        self.assertEqual(result["status"], "inspection_passed_only")
        self.assertEqual(result["pe"]["machine"], "i386")
        self.assertEqual(result["archive_index"], "not_checked")
        self.assertEqual(result["fingerprints"], "not_compared")
        self.manifest.write_text(json.dumps(result["observed_manifest"]), encoding="utf-8")
        self.assertEqual(inspect(self.client, self.manifest)["fingerprints"], "matches_supplied_manifest")
        (self.client / "data.saf").write_bytes(b"different")
        changed = inspect(self.client, self.manifest)
        self.assertEqual(changed["status"], "inspection_failed")
        self.assertEqual(changed["fingerprints"], "mismatch")
        self.assertIn("EP4.5 version identity", changed["not_verified"])

    def test_pe_rejection(self):
        for offset, value in ((0x84, 0x8664), (0x98, 0x20b), (0x98+224+20, 0xffff)):
            bad = pe_fixture()
            struct.pack_into("<H", bad, offset, value)
            self.game.write_bytes(bad)
            self.assertEqual(inspect(self.client)["status"], "inspection_failed")
        self.game.write_bytes(b"MZ")
        self.assertEqual(inspect(self.client)["status"], "inspection_failed")

    def test_missing_file_and_invalid_manifest(self):
        self.manifest.write_text(json.dumps({"schema": SCHEMA, "sha256": {}}), encoding="utf-8")
        self.assertEqual(inspect(self.client, self.manifest)["status"], "inspection_failed")
        (self.client / "Data.sah").unlink()
        self.assertEqual(inspect(self.client)["status"], "inspection_failed")

    def test_never_run_game(self):
        result = inspect(self.client, assets_tool=self.game)
        self.assertEqual(result["status"], "inspection_failed")
        self.assertIn("locally built", result["errors"][0])

if __name__ == "__main__":
    unittest.main()
