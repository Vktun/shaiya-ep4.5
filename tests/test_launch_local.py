import json
import os
from pathlib import Path
import sqlite3
import tempfile
import unittest
from unittest.mock import patch, Mock

from scripts.launch_local import (config, runtime_environment, preflight, command,
                                  run_resource_audit, run_world_resource_check)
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

    def audit_fixture(self, policy="report"):
        for name in (*DATA_FILES, "ParsecProbe.dll", "Item.SData", "catalog.json"):
            (self.root / name).write_bytes(b"fixture")
        (self.root / "Map").mkdir(exist_ok=True)
        (self.root / "Map/0.svmap").write_bytes(b"fixture")
        return self.read({"mode":"roster","accounts":"accounts.sqlite","map_ini":"Map.ini",
                          "database_id":1,"resource_audit":{"policy":policy,
                          "probe":"ParsecProbe.dll","items":"Item.SData","catalog":"catalog.json",
                          "maps":[{"id":0,"file":"0.svmap"}]}})

    def test_resource_audit_report_and_require(self):
        value = self.audit_fixture()
        runner = Mock(return_value=Mock(returncode=1,stdout=json.dumps(
            {"nativeBehaviorVerified":False,"mapSource":"parsec-diagnostic","issues":[{"kind":"missing-item"}]})))
        with patch.dict(os.environ, {"ETERNITY_DB_PASSWORD":"secret"}):
            self.assertEqual(run_resource_audit(value,self.root/"Map.ini",runner),1)
        args, kwargs = runner.call_args
        self.assertIn(str(self.root/"NpcQuest.SData"),args[0])
        self.assertEqual(args[0][-3:],["--map","0",str(self.root/"Map/0.svmap")])
        self.assertNotIn("ETERNITY_DB_PASSWORD",kwargs["env"])
        value["resource_audit"]["policy"] = "require"
        with self.assertRaises(ValueError):
            run_resource_audit(value,self.root/"Map.ini",runner)
        runner.return_value.returncode = 0
        runner.return_value.stdout = '{"nativeBehaviorVerified":false,"mapSource":"parsec-diagnostic","issues":[]}'
        self.assertEqual(run_resource_audit(value,self.root/"Map.ini",runner),0)

    def test_resource_audit_aliases(self):
        value = self.audit_fixture()
        value["resource_audit"]["maps"].append({"id":1,"file":"0.svmap"})
        # Re-read through the actual config validator.
        raw = json.loads(self.cfg.read_text())
        raw["resource_audit"]["maps"] = value["resource_audit"]["maps"]
        value = self.read(raw)
        runner = Mock(return_value=Mock(returncode=0,stdout='{"nativeBehaviorVerified":false,"mapSource":"parsec-diagnostic","issues":[]}'))
        self.assertEqual(run_resource_audit(value,self.root/"Map.ini",runner),0)
        self.assertEqual(runner.call_args.args[0][-6:],["--map","0",str(self.root/"Map/0.svmap"),
                                                      "--map","1",str(self.root/"Map/0.svmap")])

    def test_reference_audit_requires_permission_and_uses_fixed_checker(self):
        self.audit_fixture()
        raw = json.loads(self.cfg.read_text())
        options = raw["resource_audit"]
        del options["maps"]
        options["map_source"] = "reference"
        value = self.read(raw)
        runner = Mock(return_value=Mock(returncode=0,stdout=json.dumps(
            {"nativeBehaviorVerified":False,"mapSource":"authorized-reference","issues":[]})))
        checker = self.root / "ep45-map-check"
        checker.write_bytes(b"fixture")
        checker.chmod(0o700)
        with patch("scripts.launch_local.executable",return_value=checker) as find:
            with self.assertRaises(ValueError):
                run_resource_audit(value,self.root/"Map.ini",runner)
            runner.assert_not_called()
            find.assert_not_called()
            self.assertEqual(run_resource_audit(value,self.root/"Map.ini",runner,
                                                 authorized_reference=True),0)
            self.assertEqual(runner.call_args.args[0][-5:],
                             ["--reference-map-check",str(checker),"--map-ini",
                              str(self.root/"Map.ini"),"--authorized-reference"])
            self.assertEqual(find.call_args.args[0].name,"ep45-map-check")
            runner.return_value.stdout = '{"nativeBehaviorVerified":false,"mapSource":"parsec-diagnostic","issues":[]}'
            with self.assertRaises(ValueError):
                run_resource_audit(value,self.root/"Map.ini",runner,authorized_reference=True)
        options["maps"] = [{"id":0,"file":"0.svmap"}]
        with self.assertRaises(ValueError):
            self.read(raw)

    def test_reference_audit_blocks_before_sql(self):
        self.audit_fixture()
        raw = json.loads(self.cfg.read_text())
        del raw["resource_audit"]["maps"]
        raw["resource_audit"]["map_source"] = "reference"
        value = self.read(raw)
        with self.assertRaises(ValueError):
            preflight(value,{},lambda env:self.fail("SQL must not open"))

    def test_resource_audit_failure_and_incomplete_mapping(self):
        value = self.audit_fixture()
        runner = Mock(return_value=Mock(returncode=2,stdout=""))
        with self.assertRaises(ValueError):
            run_resource_audit(value,self.root/"Map.ini",runner)
        (self.root/"Map/1.svmap").write_bytes(b"fixture")
        runner.reset_mock()
        with self.assertRaises(ValueError):
            run_resource_audit(value,self.root/"Map.ini",runner)
        runner.assert_not_called()

    def test_resource_audit_gate_precedes_sql(self):
        value = self.audit_fixture("require")
        with patch("scripts.launch_local.run_resource_audit",side_effect=ValueError("findings")):
            with self.assertRaises(ValueError):
                preflight(value,{},lambda env:self.fail("SQL must not open"))

    def world_fixture(self):
        for name in (*DATA_FILES, "SequenceItemCreate.ini"):
            (self.root / name).write_bytes(b"fixture")
        (self.root / "Map").mkdir(exist_ok=True)
        (self.root / "Map/0.svmap").write_bytes(b"fixture")
        return self.read({"mode":"roster","accounts":"accounts.sqlite",
                          "map_ini":"Map.ini","database_id":1,"world_resources":{
                              "mob_max_id":123,"mob_skill_max_id":45,"item_server_id":2,
                              "item_start_id":0,"item_object_serial":1,"random_seed":4294967295}})

    def test_world_resource_config_strict(self):
        self.world_fixture()
        raw = json.loads(self.cfg.read_text())
        valid = dict(raw["world_resources"])
        for key, bad in (("mob_max_id",0),("mob_skill_max_id",65536),
                         ("item_server_id",True),("random_seed",-1),
                         ("item_object_serial",4294967296),("item_start_id","0")):
            raw["world_resources"] = dict(valid, **{key:bad})
            with self.assertRaises(ValueError):
                self.read(raw)
        raw["world_resources"] = dict(valid, executable="/arbitrary")
        with self.assertRaises(ValueError):
            self.read(raw)
        raw["world_resources"] = dict(valid)
        del raw["world_resources"]["random_seed"]
        with self.assertRaises(ValueError):
            self.read(raw)
        with self.assertRaises(ValueError):
            self.read({"mode":"login","accounts":"accounts.sqlite","login_port":30800,
                       "world_resources":valid})

    def test_world_resource_requires_explicit_authorization(self):
        value = self.world_fixture()
        runner = Mock()
        with patch("scripts.launch_local.executable") as find:
            with self.assertRaises(ValueError):
                run_world_resource_check(value,self.root/"Map.ini",{},runner)
            find.assert_not_called()
            runner.assert_not_called()
        with self.assertRaises(ValueError):
            preflight(value,{},lambda env:self.fail("SQL must not open"))

    def test_world_resource_command_and_failure(self):
        value = self.world_fixture()
        env = {"ETERNITY_DB_USER":"fixture","ETERNITY_DB_PASSWORD":"secret"}
        runner = Mock(return_value=Mock(returncode=0))
        checker = self.root/"ep45-world-resource-check"
        with patch("scripts.launch_local.executable",return_value=checker) as find:
            self.assertTrue(run_world_resource_check(value,self.root/"Map.ini",env,runner,
                                                      authorized_reference=True))
            self.assertEqual(find.call_args.args[0].name,"ep45-world-resource-check")
            argv, kwargs = runner.call_args
            self.assertEqual(argv[0],[str(checker),"--authorized-reference",str(self.root/"Map.ini"),
                                     "123","45","2","0","1","4294967295"])
            self.assertNotIn("secret",argv[0])
            self.assertEqual(kwargs["env"]["ETERNITY_DB_PASSWORD"],"secret")
            self.assertEqual(kwargs["env"]["ETERNITY_DB_DATABASE"],"PS_GameDefs")
            runner.return_value.returncode = 1
            with self.assertRaises(ValueError):
                run_world_resource_check(value,self.root/"Map.ini",env,runner,authorized_reference=True)
            runner.reset_mock()
            with self.assertRaises(ValueError):
                run_world_resource_check(value,self.root/"Map.ini",dict(env,ETERNITY_DB_SERVER="remote"),
                                         runner,authorized_reference=True)
            runner.assert_not_called()
            (self.root/"SequenceItemCreate.ini").unlink()
            with self.assertRaises(ValueError):
                run_world_resource_check(value,self.root/"Map.ini",env,runner,authorized_reference=True)
            runner.assert_not_called()

    @patch("scripts.launch_local.check", return_value={"errors":[]})
    def test_world_resource_load_after_identity_check(self, check):
        value = self.world_fixture()
        db = Db([(42,"TestUser")])
        with patch("scripts.launch_local.run_world_resource_check",
                   side_effect=lambda *a,**kw:self.assertTrue(db.closed)) as run:
            self.assertEqual(preflight(value,{},lambda env:db,authorized_reference=True)[2],1)
            run.assert_called_once()
        db = Db([(42,"Other")])
        with patch("scripts.launch_local.run_world_resource_check") as run:
            with self.assertRaises(ValueError):
                preflight(value,{},lambda env:db,authorized_reference=True)
            run.assert_not_called()

    @patch("scripts.launch_local.check", return_value={"errors":["fixture missing"]})
    def test_metadata_failure(self, check):
        value = self.read({"mode":"login","accounts":"accounts.sqlite","login_port":30800})
        db = Db([(42,"TestUser")])
        with self.assertRaises(ValueError):
            preflight(value,{},lambda env:db)
        self.assertTrue(db.closed)


if __name__ == "__main__":
    unittest.main()
