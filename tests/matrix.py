"""Offline authoring with synthetic HD-25 programs."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


exe = sys.argv.pop(1)
example = Path(__file__).with_name("example.txt")


class Matrix(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def call(self, *args, ok=True):
        result = subprocess.run([exe, *args, "--json"], capture_output=True)
        self.assertEqual(result.returncode, 0 if ok else 1, result)
        return json.loads(result.stdout if ok else result.stderr)

    def test_build_then_extend(self):
        start = self.root / "first.txt"
        end = self.root / "second.txt"
        info = self.call("new", start, "--matching", "1-12,5,100,0.03",
                         "--add-grid", "1-12,1-12,INF,20,0.06", "--name", "J1-001=BUS")
        self.assertTrue(info["exampleSetup"])
        self.assertEqual((info["count"], info["open"], info["continuity"]), (144, 132, 12))
        original = start.read_bytes()
        self.call("export", start, end, "--extend", "13-15,13-15,120,2,0.1")
        complete = self.call("check", end)
        self.assertEqual((complete["count"], complete["missing"], complete["differentLabels"]), (225, 0, 0))
        self.assertEqual(start.read_bytes(), original)
        before = [line for line in original.splitlines() if b"CUSTOMCOMPONENT," in line]
        after = [line for line in end.read_bytes().splitlines() if b"CUSTOMCOMPONENT," in line]
        self.assertEqual(after[:144], before)
        diff = self.call("compare", start, end)
        self.assertEqual(len(diff["values"]), 81)
        self.assertTrue(all(row["before"] == "" for row in diff["values"]))
        self.assertFalse(diff["codes"] or diff["other"] or diff["names"])

    def test_station_setup_without_donor_steps(self):
        demo = example.read_bytes().replace(b"\r\n", b"\n").replace(b"CoilCheck.cmp", b"Fixture.cmp")
        donor = self.root / "station.txt"
        donor.write_bytes(demo.replace(b"\n", b"\r\n"))
        built = self.root / "built.txt"
        info = self.call("new", built, "--setup", donor, "--add-pair", "J1-025,J2-013,23.0,10,.02")
        self.assertFalse(info["exampleSetup"])
        self.assertEqual(info["count"], 1)
        data = built.read_bytes()
        self.assertIn(b"Fixture.cmp", data)
        self.assertEqual(data.count(b"\n"), data.count(b"\r\n"))
        self.assertEqual(self.call("check", built)["pairs"][0]["expected"], "23.0")

    def test_expand_around_existing_position_25(self):
        end = self.root / "full.txt"
        # This Learn fixture already has 1-12 and 25 on both sides.
        self.call("export", example, end, "--extend", "13-25,13-25,17,8,.02")
        info = self.call("check", end)
        self.assertEqual((info["count"], info["missing"]), (625, 0))
        self.assertEqual(info["rows"][-1], "J1-025")
        self.assertEqual(info["columns"][-1], "J2-025")
        old = [line for line in example.read_bytes().splitlines() if b"CUSTOMCOMPONENT," in line]
        new = [line for line in end.read_bytes().splitlines() if b"CUSTOMCOMPONENT," in line]
        self.assertEqual(old, new[:169])
        self.assertTrue(all(b"LABEL, cmpCoilRes(.." in step for step in new[169:]))

    def test_only_explicit_new_checks(self):
        sparse = self.root / "sparse.txt"
        self.call("new", sparse, "--matching", "1-2,5,100,.02")
        out = self.root / "next.txt"
        for option, spec in [("--pair", "J1-001,J2-002,10,5,0.1"),
                             ("--add-pair", "J1-001,J2-001,10,5,0.1"),
                             ("--extend", "26,,10,5,0.1"), ("--extend", "3,,10,101,0.1")]:
            self.call("export", sparse, out, option, spec, ok=False)
            self.assertFalse(out.exists())
        self.call("new", out, "--setup", sparse, ok=False)
        self.assertFalse(out.exists())
        self.call("export", sparse, out, "--extend", ",13-14,120,2,0.1",
                  "--add-pair", "J1-001,J2-002,10,5,0.1")
        info = self.call("check", out)
        self.assertEqual((info["count"], info["missing"], info["open"]), (7, 1, 0))


if __name__ == "__main__":
    unittest.main()
