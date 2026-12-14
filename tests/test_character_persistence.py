import copy
import importlib.util
import pathlib
import tempfile
import unittest

path = pathlib.Path(__file__).resolve().parents[1] / "scripts/verify_character_persistence.py"
spec = importlib.util.spec_from_file_location("verify_character_persistence", path)
v = importlib.util.module_from_spec(spec)
spec.loader.exec_module(v)


class PersistenceTests(unittest.TestCase):
    def snapshot(self, money):
        core = dict.fromkeys(v.CORE, 1)
        core["Money"] = money
        return {"version":v.VERSION,"identity":[1,2,1],"core":core,
                "groups":{k:v.collection(["Item"],[(1,)]) for k in v.TABLES}}

    def test_order_and_duplicates(self):
        self.assertEqual(v.collection(["A"],[(2,),(1,)]),v.collection(["A"],[(1,),(2,)]))
        self.assertNotEqual(v.collection(["A"],[(1,),(1,)]),v.collection(["A"],[(1,)]))

    def test_actual_change_and_relog(self):
        before, after, relog = self.snapshot(1),self.snapshot(2),self.snapshot(2)
        expected = {"core":{"Money":2},"unchanged_groups":["inventory"]}
        self.assertEqual(v.verify(before,after,relog,expected),[])
        self.assertTrue(v.verify(before,before,before,expected))
        self.assertTrue(v.verify(before,after,before,expected))
        with self.assertRaises(ValueError):
            v.verify(after,after,after,expected)

    def test_identity_and_unchanged(self):
        before,after,relog=self.snapshot(1),self.snapshot(2),self.snapshot(2)
        expected={"core":{"Money":2},"unchanged_groups":["bank"]}
        after["groups"]["bank"]=v.collection(["A"],[(3,)])
        relog["groups"]["bank"]=copy.deepcopy(after["groups"]["bank"])
        self.assertTrue(v.verify(before,after,relog,expected))
        relog["identity"]=[2,2,1]
        with self.assertRaises(ValueError):
            v.verify(before,after,relog,expected)

    def test_unlisted_changes_are_rejected(self):
        before,after,relog=self.snapshot(1),self.snapshot(2),self.snapshot(2)
        expected={"core":{"Money":2}}
        after["core"]["HP"]=relog["core"]["HP"]=0
        after["groups"]["skills"]=relog["groups"]["skills"]=v.collection(["A"],[(8,)])
        problems=v.verify(before,after,relog,expected)
        self.assertTrue(any("HP" in p for p in problems))
        self.assertTrue(any("skills" in p for p in problems))

    def test_explicit_group_mutation(self):
        before,after,relog=self.snapshot(1),self.snapshot(1),self.snapshot(1)
        target=v.collection(["Item"],[(2,)])
        after["groups"]["inventory"]=relog["groups"]["inventory"]=target
        expected={"core":{},"groups":{"inventory":target}}
        self.assertEqual(v.verify(before,after,relog,expected),[])
        with self.assertRaises(ValueError):
            v.verify(before,after,relog,dict(expected,unchanged_groups=["inventory"]))

    def test_empty_schema_and_invalid_digest(self):
        self.assertNotEqual(v.collection(["A"],[]),v.collection(["B"],[]))
        before,after,relog=self.snapshot(1),self.snapshot(2),self.snapshot(2)
        relog["groups"]["bank"]["sha256"]="z"*64
        with self.assertRaises(ValueError):
            v.verify(before,after,relog,{"core":{"Money":2}})

    def test_coordinate_tolerance(self):
        self.assertTrue(v.matches("1.001",{"value":1,"tolerance":0.002},"PosX"))
        self.assertFalse(v.matches("1.02",{"value":1,"tolerance":0.002},"PosX"))
        with self.assertRaises(ValueError):
            v.matches(1,{"value":1,"tolerance":1},"PosX")

    def test_private_non_overwrite(self):
        with tempfile.TemporaryDirectory() as directory:
            path=pathlib.Path(directory)/"evidence.json"
            v.reserve(path,self.snapshot(1))
            self.assertEqual(path.stat().st_mode&0o777,0o600)
            with self.assertRaises(FileExistsError):
                v.reserve(path,self.snapshot(2))


if __name__ == "__main__":
    unittest.main()
