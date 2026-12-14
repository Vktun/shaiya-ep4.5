import tempfile
import unittest
from pathlib import Path
from unittest.mock import Mock, patch
from scripts.export_world_catalog import collect, map_catalog, mob_catalog


class WorldCatalogTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.ini = self.root / "Map.ini"
        (self.root / "Map").mkdir()
        for name in ("0.svmap", "shared.svmap"):
            (self.root / "Map" / name).write_bytes(b"fixture")
        self.ini.write_text("[BASE]\nMapCount=3\n[SET_ZONE_1]\nMapName=shared.svmap\n"
                            "[set_zone_2]\nmapname=shared.svmap\n")

    def test_maps_and_aliases(self):
        self.assertEqual(map_catalog(self.ini), [
            {"id":0,"file":"0.svmap"},{"id":1,"file":"shared.svmap"},{"id":2,"file":"shared.svmap"}])
        for text in ("[BASE]\nMapCount=0\n", "[BASE]\nMapCount=513\n",
                     "[BASE]\nMapCount=1\n[SET_ZONE_0]\nMapName=../outside.svmap\n",
                     "[BASE]\nMapCount=2\n", "[BASE]\nMapCount=1\n[base]\nMapCount=1\n"):
            self.ini.write_text(text)
            with self.assertRaises(ValueError):
                map_catalog(self.ini)

    @patch("scripts.export_world_catalog.inspect", return_value=({"Mobs":{"MobID"}}, {}))
    def test_ids(self, inspect):
        cursor = Mock()
        cursor.fetchmany.return_value = [(123,), (8,)]
        self.assertEqual(mob_catalog(cursor), [8,123])
        cursor.execute.assert_called_once_with("SELECT TOP (100001) [MobID] FROM [PS_GameDefs].[dbo].[Mobs] ORDER BY [MobID]")
        for rows in ([], [(1,),(1,)], [(True,)], [(-1,)], [(None,)]):
            cursor.fetchmany.return_value = rows
            with self.assertRaises(ValueError):
                mob_catalog(cursor)

    @patch("scripts.export_world_catalog.inspect", return_value=({}, {}))
    def test_missing_metadata(self, inspect):
        cursor = Mock()
        with self.assertRaises(ValueError):
            mob_catalog(cursor)
        cursor.execute.assert_not_called()

    @patch("scripts.export_world_catalog.mob_catalog", return_value=[123])
    def test_collect_closes_connection(self, mobs):
        db = Mock()
        report = collect(self.ini, {}, lambda env: db)
        self.assertEqual(report["mapIds"], [0,1,2])
        self.assertEqual(report["mobIds"], [123])
        self.assertIs(report["nativeBehaviorVerified"], False)
        db.close.assert_called_once()
        self.ini.write_text("[BASE]\nMapCount=0")
        with self.assertRaises(ValueError):
            collect(self.ini, {}, lambda env: self.fail("SQL must not open"))


if __name__ == "__main__":
    unittest.main()
