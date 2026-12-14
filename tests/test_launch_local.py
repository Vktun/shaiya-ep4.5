import json
import os
from pathlib import Path
import sqlite3
import tempfile
import unittest
from unittest.mock import patch

from scripts.launch_local import config, runtime_environment, preflight, command
from scripts.preflight_ep45 import DATA_FILES


class Cursor:
    def __init__(self, rows):
        self.rows = rows

    def execute(self, sql, *args):
        assert sql.startswith("SELECT ")

    def fetchmany(self, size):
        return self.rows[:size]


class Db:
    def __init__(self, rows):
        self.rows = rows
        self.closed = False

    def cursor(self):
        return Cursor(self.rows)

    def close(self):
        self.closed = True


class LaunchTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.db = self.root / "accounts.sqlite"
        with sqlite3.connect(self.db) as conn:
            conn.execute("CREATE TABLE accounts(username,user_uid,enabled)")
            conn.execute("INSERT INTO accounts VALUES('TestUser',42,1)")
            conn.execute("INSERT INTO accounts VALUES('Disabled',43,0)")
        self.db.chmod(0o600)
        self.cfg = self.root / "launch.json"

    def read(self, value):
        self.cfg.write_text(json.dumps(value))
        return config(self.cfg)

    def test_login_options(self):
        value = self.read({"mode":"login","accounts":"accounts.sqlite","login_port":30800})
        self.assertEqual(value["accounts"], self.db)
        self.assertEqual(command(value,self.db,None,Path("/probe")),
                         ["/probe","--isolated-test",str(self.db),"30800"])
        for extra in ({"login_port":0},{"login_port":True},{"password":"secret"},{"mode":"live"}):
            with self.assertRaises(ValueError):
                self.read(dict({"mode":"login","accounts":"accounts.sqlite","login_port":30800},**extra))

    def test_runtime_configuration(self):
        env = {"ETERNITY_DB_USER":"fixture","ETERNITY_DB_PASSWORD":"fixture"}
        resolved = runtime_environment(env)
        self.assertEqual(resolved["ETERNITY_DB_SERVER"],"127.0.0.1")
        self.assertEqual(resolved["ETERNITY_DB_DATABASE"],"PS_GameDefs")
        for extra in ({"ETERNITY_DB_SERVER":"remote"},
                      {"ETERNITY_DB_DATABASE":"Wrong"},{"ETERNITY_DB_PORT":"0"}):
            with self.assertRaises(ValueError):
                runtime_environment(dict(env,**extra))

    @patch("scripts.launch_local.check", return_value={"errors":[]})
    def test_preflight_validates_enabled_identities(self, check):
        value = self.read({"mode":"login","accounts":"accounts.sqlite","login_port":30800})
        db = Db([(42,"TestUser")])
        self.assertEqual(preflight(value,{},lambda env:db),(self.db.resolve(),None,1))
        self.assertTrue(db.closed)
        db = Db([(42,"Other")])
        with self.assertRaises(ValueError):
            preflight(value,{},lambda env:db)
        self.assertTrue(db.closed)

    @patch("scripts.launch_local.check", return_value={"errors":[]})
    def test_roster_missing_assets_refuses_before_sql(self, check):
        value = self.read({"mode":"roster","accounts":"accounts.sqlite","map_ini":"Map.ini","database_id":1})
        with self.assertRaises(ValueError):
            preflight(value,{},lambda env:self.fail("SQL must not open"))
        for name in DATA_FILES:
            (self.root/name).write_bytes(b"fixture")
        (self.root/"Map").mkdir()
        (self.root/"Map/1.svmap").write_bytes(b"fixture")
        db = Db([(42,"TestUser")])
        database,map_ini,count = preflight(value,{},lambda env:db)
        self.assertEqual(count,1)
        self.assertEqual(command(value,database,map_ini,Path("/probe")),
                         ["/probe","--isolated-roster",str(database),str(map_ini),"1"])

    @patch("scripts.launch_local.check", return_value={"errors":["fixture missing"]})
    def test_metadata_failure(self, check):
        value = self.read({"mode":"login","accounts":"accounts.sqlite","login_port":30800})
        db = Db([(42,"TestUser")])
        with self.assertRaises(ValueError):
            preflight(value,{},lambda env:db)
        self.assertTrue(db.closed)


if __name__ == "__main__":
    unittest.main()
