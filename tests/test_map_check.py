"""Synthetic map-layout smoke tests for the optional authorized reference build."""
import json
import pathlib
import struct
import subprocess
import sys
import tempfile
import unittest

BINARY = pathlib.Path(sys.argv.pop(1)).resolve()

class MapCheckTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = pathlib.Path(self.temp.name)
        self.maps = self.root / "Map"
        self.maps.mkdir()
        self.ini = self.root / "Map.ini"
        # 81x81 zeroed tile bitmap, followed by seven empty object sections.
        self.map_bytes = struct.pack("<i", 81) + bytes((81*81+7)//8) + struct.pack("<7i", *([0]*7))
        (self.maps / "shared.svmap").write_bytes(self.map_bytes)

    def invoke(self, text):
        self.ini.write_text(text, encoding="ascii")
        return subprocess.run([str(BINARY), str(self.ini)], capture_output=True, text=True, timeout=10)

    def test_alias_and_instance_template(self):
        r = self.invoke("[BASE]\nMapCount=2\n[SET_ZONE_0]\nMapName=shared.svmap\n[SET_ZONE_1]\nMapName=shared.svmap\nCreateType=S\n")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("map_templates=2 primary=1 instance_definitions=1", r.stdout)

    def test_reference_json_odd_mask_and_nonempty_sections(self):
        vec = struct.pack("<3f", 1, 2, 3)
        box = vec + struct.pack("<3f", 4, 5, 6)
        data = (struct.pack("<i",81) + bytes((81*81+7)//8) +
                struct.pack("<i",1) + vec + struct.pack("<ii",1,10) +
                struct.pack("<i",0) +
                struct.pack("<i",1) + box + struct.pack("<iii",1,123,5) +
                struct.pack("<iiii",1,2,12,1) + vec + struct.pack("<f",0.5) +
                struct.pack("<i",1) + vec + struct.pack("<iHHi",0,1,60,1) + vec +
                struct.pack("<iiii",1,1,0,0) + box +
                struct.pack("<i",0))
        (self.maps / "shared.svmap").write_bytes(data)
        self.ini.write_text("[BASE]\nMapCount=2\n[SET_ZONE_0]\nMapName=shared.svmap\n"
                            "[SET_ZONE_1]\nMapName=shared.svmap\n", encoding="ascii")
        result = subprocess.run([str(BINARY),"--references-json",str(self.ini)],
                                capture_output=True,text=True,timeout=10)
        self.assertEqual(result.returncode,0,result.stderr)
        report = json.loads(result.stdout)
        self.assertIs(report["nativeBehaviorVerified"],False)
        self.assertEqual([m["id"] for m in report["maps"]],[0,1])
        for m in report["maps"]:
            self.assertEqual(m["maskBytes"],821)
            self.assertEqual(m["consumedBytes"],len(data))
            self.assertEqual(m["doors"],1)
            self.assertEqual(m["bindGroups"],1)
            self.assertEqual(m["npcs"],[{"npcType":2,"npcId":12}])
            self.assertEqual(m["monsterAreas"],[{"monsters":[{"mobId":123,"count":5}]}])
            self.assertEqual(m["portals"],[{"targetMapId":1}])

    def test_missing_and_empty_configuration(self):
        self.assertNotEqual(self.invoke("[BASE]\nMapCount=0\n").returncode, 0)
        self.assertNotEqual(self.invoke("[BASE]\nMapCount=1\n").returncode, 0)

    def test_external_file(self):
        (self.root / "outside.svmap").write_bytes(self.map_bytes)
        self.assertNotEqual(self.invoke("[BASE]\nMapCount=1\n[SET_ZONE_0]\nMapName=../outside.svmap\n").returncode, 0)
        (self.maps / "external.svmap").symlink_to(self.root / "outside.svmap")
        self.assertNotEqual(self.invoke("[BASE]\nMapCount=1\n[SET_ZONE_0]\nMapName=external.svmap\n").returncode, 0)

    def test_truncated_map(self):
        (self.maps / "shared.svmap").write_bytes(b"\x01")
        self.assertNotEqual(self.invoke("[BASE]\nMapCount=1\n[SET_ZONE_0]\nMapName=shared.svmap\n").returncode, 0)

if __name__ == "__main__":
    unittest.main()
