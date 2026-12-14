import copy
import hashlib
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from scripts import verify_character_persistence as persistence
from scripts.verify_original_client import REQUIRED, SCHEMA
from scripts.verify_online_evidence import make_plan, verify_run, STAGES, OBS_SCHEMA


class OnlineEvidenceTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.hashes = {k: hashlib.sha256(k.encode()).hexdigest() for k in REQUIRED}
        self.manifest = {"schema": SCHEMA, "sha256": self.hashes}
        self.client = {"status": "inspection_passed_only", "errors": [],
                       "fingerprints": "matches_supplied_manifest",
                       "observed_manifest": self.manifest,
                       "pe": {"machine": "i386", "format": "PE32"},
                       "files": {k: {"sha256": v, "bytes": 100} for k,v in self.hashes.items()}}
        self.before = {"version": persistence.VERSION, "identity": [42, 73, 1],
                       "core": dict.fromkeys(persistence.CORE, 0),
                       "groups": {k: {"count": 0, "sha256": "0"*64} for k in persistence.TABLES}}
        self.before["core"].update(Level=1, MapID=7, Exp=10)
        self.expected = {"core": {"MapID": 7, "PosX": 2, "PosZ": 3, "Exp": 20}}
        self.after = copy.deepcopy(self.before)
        self.after["core"].update(PosX=2, PosZ=3, Exp=20)
        for key, value in (("client", self.client), ("trusted", self.manifest), ("before", self.before),
                           ("expected", self.expected), ("after", self.after), ("relog", self.after)):
            self.write(key, value)
        self.common = tuple(self.path(k) for k in ("client", "trusted", "before", "expected"))
        self.write("plan", make_plan(*self.common))
        self.observations = {"schema": OBS_SCHEMA, "identity": [42,73,1],
                             "plan_sha256": hashlib.sha256(self.path("plan").read_bytes()).hexdigest(),
                             "stages": [{"stage": s, "result": "observed", "note": "synthetic fixture"} for s in STAGES]}
        self.write("observations", self.observations)

    def path(self, key):
        return self.root / (key+".json")

    def write(self, key, value):
        self.path(key).write_text(json.dumps(value), encoding="utf-8")

    def verify(self):
        return verify_run(self.path("plan"), *self.common, self.path("after"),
                          self.path("relog"), self.path("observations"))

    def test_consistent_not_playable(self):
        result = self.verify()
        self.assertEqual(result["status"], "supplied_evidence_consistent_only")
        self.assertEqual(result["operator_observations"], "self_reported_not_authenticated")
        self.assertIn("actual attack and kill causality", result["not_verified"])

    def test_no_movement_or_no_reward(self):
        for key, value in (("PosX",0),("Exp",10)):
            expected = copy.deepcopy(self.expected)
            expected["core"][key] = value
            if key == "PosX":
                expected["core"]["PosZ"] = 0
            self.write("expected",expected)
            with self.assertRaises(ValueError):
                make_plan(*self.common)

    def test_plan_change_and_client_mismatch(self):
        self.path("expected").write_text(json.dumps(self.expected, indent=2), encoding="utf-8")
        with self.assertRaises(ValueError):
            self.verify()
        self.write("expected",self.expected)
        self.client["fingerprints"]="not_compared"
        self.write("client",self.client)
        with self.assertRaises(ValueError):
            make_plan(*self.common)

    def test_missing_or_reordered_observations(self):
        self.observations["stages"].pop()
        self.write("observations",self.observations)
        with self.assertRaises(ValueError):
            self.verify()
        self.observations["stages"].append({"stage":STAGES[-1],"result":"observed","note":"fixture"})
        self.observations["stages"][0],self.observations["stages"][1]=self.observations["stages"][1],self.observations["stages"][0]
        self.write("observations",self.observations)
        with self.assertRaises(ValueError):
            self.verify()

    def test_relog_and_unexpected_changes(self):
        self.after["core"]["Exp"]=10
        self.write("relog",self.after)
        self.assertEqual(self.verify()["status"],"assertions_failed")
        self.after["core"]["Exp"]=20
        self.after["core"]["Money"]=5
        self.write("after",self.after)
        self.write("relog",self.after)
        self.assertEqual(self.verify()["status"],"assertions_failed")

    def test_prepare_cli_no_overwrite(self):
        script=Path(__file__).resolve().parents[1]/"scripts/verify_online_evidence.py"
        args=[sys.executable,str(script),"prepare"]
        for k,p in zip(("client-report","trusted-manifest","before","expected"),self.common):
            args.extend(["--"+k,str(p)])
        args+=["--output",str(self.path("new"))]
        self.assertEqual(subprocess.run(args,capture_output=True,timeout=5).returncode,0)
        self.assertEqual(subprocess.run(args,capture_output=True,timeout=5).returncode,2)

if __name__=="__main__":
    unittest.main()
