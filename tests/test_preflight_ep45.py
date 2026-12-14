import hashlib
import tempfile
import unittest
from pathlib import Path
from scripts.preflight_ep45 import check, DATABASES, DATA_FILES

class PreflightTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        root = Path(self.temp.name)
        self.backups, self.data, self.client = [root / x for x in ("backups", "data", "client")]
        for folder in (self.backups, self.data, self.client):
            folder.mkdir()
        for name in DATABASES:
            (self.backups / name).write_bytes(b"fixture")
        for name in DATA_FILES:
            (self.data / name).write_bytes(b"fixture")
        (self.data / "Map").mkdir()
        (self.data / "Map/1.svmap").write_bytes(b"fixture")
        (self.client / "game.exe").write_bytes(b"fixture")

    def run_check(self, hashes=False):
        return check(self.backups, self.data, self.client, hashes)

    def test_valid_layout_is_not_playable(self):
        result = self.run_check(True)
        self.assertEqual(result["status"], "layout_passed_only")
        self.assertEqual(result["map_count"], 1)
        self.assertIn("login and actual gameplay", result["not_verified"])
        self.assertEqual(result["files"]["client"][0]["sha256"], hashlib.sha256(b"fixture").hexdigest())

    def test_missing_backup_and_extension_warning(self):
        (self.backups / "PS_GameData").rename(self.backups / "PS_GameData.bak")
        result = self.run_check()
        self.assertEqual(result["status"], "layout_failed")
        self.assertTrue(any("PS_GameData" in e for e in result["errors"]))
        self.assertTrue(result["warnings"])

    def test_case_and_empty_map(self):
        (self.data / "Map.ini").rename(self.data / "map.ini")
        (self.data / "Map/1.svmap").write_bytes(b"")
        result = self.run_check()
        self.assertEqual(result["status"], "layout_failed")
        self.assertTrue(any("case differs" in e for e in result["errors"]))
        self.assertTrue(any("svmap" in e for e in result["errors"]))

    def test_named_map_alias_and_guild_config(self):
        (self.data / "Map/1.svmap").rename(self.data / "Map/shared.svmap")
        self.assertEqual(self.run_check()["status"], "layout_passed_only")
        (self.data / "GuildHouse.ini").unlink()
        self.assertEqual(self.run_check()["status"], "layout_failed")

    def test_symlink_is_rejected(self):
        (self.client / "link").symlink_to(self.backups / "PS_GameData")
        result = self.run_check()
        self.assertEqual(result["status"], "layout_failed")
        self.assertTrue(any("symbolic link" in e for e in result["errors"]))

if __name__ == "__main__":
    unittest.main()
