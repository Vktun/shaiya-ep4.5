"""Argument rejection tests; never open SQL or require assets."""
import pathlib
import subprocess
import sys
import unittest

BINARY = pathlib.Path(sys.argv.pop(1)).resolve()

class CharacterCheckCliTests(unittest.TestCase):
    def test_invalid_arguments(self):
        for args in ([], ["--serve", "1", "1", "Map.ini"],
                     ["--disposable-sql-test", "0", "1", "Map.ini"],
                     ["--disposable-sql-test", "1", "2147483648", "Map.ini"],
                     ["--disposable-sql-test", "1", "1", "Map.ini", "256"],
                     ["--disposable-sql-test", "1", "1"],
                     ["--disposable-sql-test", "1x", "1", "Map.ini"],
                     ["--disposable-actor-test", "0", "1", "Map.ini"],
                     ["--disposable-actor-test", "1", "1", "Map.ini", "0"],
                     ["--disposable-actor-test", "1", "1"]):
            with self.subTest(args=args):
                r = subprocess.run([str(BINARY), *args], capture_output=True, text=True, timeout=10)
                self.assertEqual(r.returncode, 2, r.stderr)
                self.assertIn("Usage:", r.stderr)

if __name__ == "__main__":
    unittest.main()
