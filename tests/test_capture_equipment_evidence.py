import importlib.util
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import hashlib
import json

PATH = Path(__file__).resolve().parents[1] / "scripts/capture_equipment_evidence.py"
spec = importlib.util.spec_from_file_location("capture", PATH)
capture = importlib.util.module_from_spec(spec)
spec.loader.exec_module(capture)


class CaptureTest(unittest.TestCase):
    def test_gate(self):
        with patch.object(capture, "capture") as action:
            with self.assertRaises(SystemExit):
                capture.main(["--output", ".local/test"])
            action.assert_not_called()

    def test_mock_capture_and_refusals(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            binary = root / "fixture.exe"
            binary.write_bytes(b"synthetic test; not an original binary")
            expected = hashlib.sha256(binary.read_bytes()).hexdigest()
            target = root / ".local/equip"

            def fake_call(cmd, **kwargs):
                if cmd[0] == "git":
                    return capture.PIN + "\n"
                if "--version" in cmd:
                    return "mock objdump\n"
                start = next(v.split("=")[1] for v in cmd if v.startswith("--start-address="))
                return f"  {int(start, 16):x}: 90 nop\n"

            with patch.object(capture, "ROOT", root), patch.object(capture, "EXPECTED", expected), patch.object(capture.subprocess, "check_output", side_effect=fake_call):
                with self.assertRaises(ValueError):
                    capture.capture(root / "outside", binary, "objdump")
                capture.capture(target, binary, "objdump")
                manifest = json.loads((target / "manifest.json").read_text())
                self.assertEqual(len(manifest["functions"]), len(capture.FUNCTIONS))
                for entry in manifest["functions"]:
                    self.assertEqual(entry["sha256"], hashlib.sha256(
                        (target / entry["file"]).read_bytes()).hexdigest())
                with self.assertRaises(ValueError):
                    capture.capture(target, binary, "objdump")
                with patch.object(capture.subprocess, "check_output", return_value="bad\n"):
                    with self.assertRaises(ValueError):
                        capture.capture(root / ".local/bad", binary, "objdump")
                self.assertFalse((root / ".local/bad").exists())
                binary.write_bytes(b"changed")
                with self.assertRaises(ValueError):
                    capture.capture(root / ".local/wrong_hash", binary, "objdump")


if __name__ == "__main__":
    unittest.main()
