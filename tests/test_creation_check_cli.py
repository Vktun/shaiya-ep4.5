#!/usr/bin/env python3
"""No database or files needed: invalid arguments must fail before SQL."""
import subprocess
import sys
import unittest

EXE=sys.argv.pop(1)
class CreationCli(unittest.TestCase):
    def test_invalid(self):
        for args in ([], ["--disposable-sql-test"], ["--unknown","42","TestHero","Map.ini","0","0","0","0"],
                     ["--disposable-sql-test","0","TestHero","Map.ini","0","0","0","0"],
                     ["--disposable-sql-test","42","Test Hero","Map.ini","0","0","0","0"],
                     ["--disposable-sql-test","42","TestHero","Map.ini","4","0","0","0"],
                     ["--disposable-sql-test","42","TestHero","Map.ini","0","0","4","0"],
                     ["--disposable-sql-test","42","TestHero","Map.ini","0","0","0","0","256"]):
            with self.subTest(args=args):
                r=subprocess.run([EXE,*args],capture_output=True,timeout=3)
                self.assertEqual(r.returncode,2)
                self.assertIn(b"Usage:",r.stderr)

if __name__=="__main__":
    unittest.main()
