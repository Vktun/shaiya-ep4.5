import unittest
from scripts.check_sql_contract import check, requirements


class MetadataFixture:
    def __init__(self, stage):
        self.spec = requirements(stage)
        self.calls = []
        self.omit = set()
        self.override = {}
        self.denied = set()

    def execute(self, sql):
        assert sql.startswith("SELECT "), "Only metadata SELECT allowed"
        self.calls.append(sql)
        catalog = next(c for c in self.spec if "[" + c + "].sys." in sql)
        if catalog in self.denied:
            raise RuntimeError("Fixture metadata denied")
        spec = self.spec[catalog]
        if ".sys.tables AS t" in sql:
            self.rows = [(table, col) for table, cols in spec["tables"].items()
                         for col in cols if (catalog, table, col) not in self.omit]
        else:
            self.rows = []
            for name, count in spec["procedures"].items():
                if (catalog, name) in self.omit:
                    continue
                count, output = self.override.get(
                    name, (count, name == "usp_Read_User_CashPoint_NCash"))
                self.rows.extend([(name, i, output and i == 1)
                                  for i in range(1, count + 1)] or [(name, None, None)])
        return self

    def fetchall(self):
        return self.rows


class SqlContractTests(unittest.TestCase):
    def test_login_without_md5(self):
        cursor = MetadataFixture("login")
        result = check(cursor, "login")
        self.assertEqual(result["status"], "metadata_passed_only")
        self.assertEqual(len(result["checked"]), 2)
        self.assertTrue(all("PS_UserData" in sql for sql in cursor.calls))
        self.assertFalse(any("md5" in sql.lower() for sql in cursor.calls))

    def test_roster_and_selection(self):
        for stage in ("roster", "selection"):
            result = check(MetadataFixture(stage), stage)
            self.assertEqual(result["status"], "metadata_passed_only")
            self.assertIn("TCP and gameplay", result["not_verified"])
        self.assertTrue(check(MetadataFixture("selection"), "selection")["warnings"])

    def test_missing_columns_and_procedures(self):
        cursor = MetadataFixture("roster")
        cursor.omit = {("PS_UserData", "Users_Master", "UserUID"),
                       ("PS_GameData", "usp_Create_Char_R")}
        result = check(cursor, "roster")
        self.assertEqual(result["status"], "metadata_failed")
        self.assertEqual(len(result["errors"]), 2)

    def test_bad_arity_and_output(self):
        cursor = MetadataFixture("selection")
        cursor.override = {"usp_Create_Char_R": (35, False),
                           "usp_Read_User_CashPoint_NCash": (3, False)}
        result = check(cursor, "selection")
        self.assertEqual(len(result["errors"]), 2)

    def test_denied_catalog_is_not_success(self):
        cursor = MetadataFixture("roster")
        cursor.denied.add("PS_GameDefs")
        result = check(cursor, "roster")
        self.assertEqual(result["status"], "metadata_failed")
        self.assertTrue(any("PS_GameDefs" in e for e in result["errors"]))


if __name__ == "__main__":
    unittest.main()
