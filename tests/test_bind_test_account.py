import json
from pathlib import Path
import sqlite3
import tempfile
import unittest
from unittest.mock import patch

from scripts.bind_test_account import (
    bind, load_manifest, local_available, plan, private_store, verify_identity,
)


class Cursor:
    def __init__(self, rows):
        self.rows = rows
        self.calls = []

    def execute(self, sql, *args):
        assert sql.startswith("SELECT UserUID, UserID ")
        assert "Pw" not in sql
        self.calls.append(args)
        return self

    def fetchmany(self, size):
        return self.rows[:size]


class BindingTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.db = self.root / "accounts.sqlite"
        with sqlite3.connect(self.db) as conn:
            conn.execute("CREATE TABLE accounts(username TEXT, user_uid INTEGER)")
        self.db.chmod(0o600)

    def test_exact_sql_identity(self):
        cursor = Cursor([(42, "TestUser")])
        verify_identity(cursor, "TestUser", 42)
        self.assertEqual(cursor.calls, [(42, "TestUser")])
        for rows in ([], [(42, "testuser")], [(43, "TestUser")],
                     [(42, "TestUser"), (43, "TestUser")], [(42, "TestUser ")],
                     [(42, "TestUser"), (42, "TestUser")]):
            with self.assertRaises(ValueError):
                verify_identity(Cursor(rows), "TestUser", 42)

    def test_private_store(self):
        self.assertEqual(private_store(self.db), self.db.resolve())
        self.db.chmod(0o644)
        with self.assertRaises(ValueError):
            private_store(self.db)
        self.db.chmod(0o600)
        link = self.root / "alias.sqlite"
        link.symlink_to(self.db)
        with self.assertRaises(ValueError):
            private_store(link)

    def test_manifest_rejects_secrets_and_duplicates(self):
        manifest = self.root / "manifest.json"
        for records in ([{"username":"TestUser","uid":42,"password":"bad"}],
                        [{"username":"TestUser","uid":42},{"username":"testuser","uid":43}],
                        [{"username":"a","uid":42},{"username":"b","uid":42}]):
            manifest.write_text(json.dumps(records))
            with self.assertRaises(ValueError):
                load_manifest(manifest)
        manifest.write_text('[{"username":"TestUser","uid":42}]')
        self.assertEqual(load_manifest(manifest), [{"username":"TestUser","uid":42}])

    def test_plan_no_writes_and_local_conflicts(self):
        cursor = Cursor([(42, "TestUser")])
        records = [{"username":"TestUser","uid":42}]
        self.assertEqual(plan(cursor, self.db, records), [{"uid":42,"status":"ready_to_bind"}])
        with sqlite3.connect(self.db) as conn:
            self.assertEqual(conn.execute("SELECT COUNT(*) FROM accounts").fetchone()[0], 0)
            conn.execute("INSERT INTO accounts VALUES('testuser',43)")
        with self.assertRaises(ValueError):
            local_available(self.db, "TestUser", 42)
        self.assertEqual(plan(cursor, self.db, records)[0]["status"], "blocked")

    @patch("scripts.bind_test_account.subprocess.run")
    def test_bind_uses_existing_cli_with_stdin(self, run):
        run.return_value.returncode = 0
        cursor = Cursor([(42, "TestUser")])
        bind(cursor, self.db, Path("/fixture/ep45-account"), "TestUser", 42,
             read_password=lambda _: "TestPass123")
        self.assertEqual(len(cursor.calls), 2)
        args, kwargs = run.call_args
        self.assertNotIn("TestPass123", args[0])
        self.assertEqual(kwargs["input"], "TestPass123\n")
        self.assertEqual(args[0][-3:], ["create", "TestUser", "42"])

    @patch("scripts.bind_test_account.subprocess.run")
    def test_mismatch_never_runs_cli(self, run):
        with self.assertRaises(ValueError):
            bind(Cursor([(42,"Other")]), self.db, Path("/fixture/ep45-account"),
                 "TestUser",42,read_password=lambda _: "TestPass123")
        run.assert_not_called()


if __name__ == "__main__":
    unittest.main()
