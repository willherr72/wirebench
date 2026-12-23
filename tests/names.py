"""Name transfer across synthetic Easy-Wire and standalone programs."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

exe = sys.argv[1]
lv = Path(__file__).with_name("example.txt")
hv = Path(__file__).with_name("hipot-example.txt")

# A fictional file for parser tests only. No tester signatures or test profile.
wir = b"""*Synthetic example
(ABCDEF-MULTI
 J1 000001
 J2 000002

WIRE LIST SIGNATURE:TEST-ONLY
CONNECTION RESIS 5.0 ohm
HIPOT VOLTAGE 200 V

1 J1-001 J2-001
2 J1-002 J2-002
  J2-003
CHECK COMPONENTS
1 RESIS J1-006 J2-006 15 ohm 5 %
2 cmpCoilRes("J1-007","J2-007","40",10,0.03)

*Version:4
*TEST PREFERENCES
*EXTERNAL SAFETY SWITCH: ON
*REPORTS
*Ignore J1-015
)
"""
block = b"LABELS\n J1-001=GND_P  \n J2-1 = GND_S\n"
named = wir.replace(b"*Version", block + b"*Version")
source = b"""NETNAMES
BEGIN
  BUS , J1-001
  AUX , J1-002
END

CUSTOM_LABELS
BEGIN
  J2-001, RET
  J1-002, CLK-P
  J1-001, RUN
  J2-010, SPARE
  J4-001, ELSEWHERE
END
"""


class Names(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        self.src = root / "source.TXT"
        self.src.write_bytes(source)
        self.dst = root / "result.txt"
        self.wir = root / "program.WiR"
        self.wir.write_bytes(named)
        self.out = root / "new.WIR"

    def call(self, *args, ok=True):
        p = subprocess.run([exe, *args, "--json"], capture_output=True)
        self.assertEqual(p.returncode, 0 if ok else 1, p)
        return json.loads(p.stdout if ok else p.stderr)

    def test_hipot_fill_vs_replace(self):
        args = ["copy-names", self.src, hv]
        result = self.call(*args)
        self.assertFalse(result["netnames"])
        self.assertEqual(result["updates"], {"J1-001": "RUN-P", "J2-001": "RET-S"})
        self.assertEqual(result["kept"], ["J1-002"])
        self.assertEqual(result["unmatched"], ["J2-010", "J4-001"])
        self.assertFalse(self.dst.exists())
        result = self.call(*args, "--replace", "--include-unused", "--output", self.dst)
        self.assertEqual(result["unmatched"], ["J4-001"])
        self.assertEqual(result["updates"]["J1-002"], "CLK-P")
        self.assertEqual(self.src.read_bytes(), source)
        self.assertEqual(self.dst.read_bytes().split(b"CUSTOM_LABELS")[0], hv.read_bytes().split(b"CUSTOM_LABELS")[0])
        self.assertEqual(self.call("hipot", self.dst)["labels"], result["updates"])
        self.assertEqual(self.call(*args, "--netnames", "--replace")["updates"],
                         {"J1-001": "BUS-P", "J1-002": "AUX-P"})

    def test_low_voltage_and_embedded(self):
        self.src.write_bytes(b"\xef\xbb\xbf" + source.replace(b"\n", b"\r\n"))
        preview = self.call("copy-names", self.src, lv, "--output", self.dst)
        loaded = self.call("check", self.dst)
        self.assertEqual(loaded["labels"], preview["updates"])
        self.assertEqual(loaded["pairs"], self.call("check", lv)["pairs"])
        self.assertIn(b'""J1-001 (RUN-P)""', self.dst.read_bytes())
        self.assertIn(b'""J2-001 (RET-S)""', self.dst.read_bytes())
        for contents in (self.dst.read_bytes(), self.dst.read_bytes().split(b"CUSTOM_LABELS")[0]):
            self.src.write_bytes(contents)
            self.assertEqual(self.call("copy-names", self.src, lv)["updates"], loaded["labels"])
        self.assertEqual(self.call("copy-names", self.dst, self.dst)["updates"], {})
        self.src.write_bytes(b"NETNAMES\nBEGIN\n GND, J2-001\nEND\n")
        self.assertEqual(self.call("copy-names", self.src, lv)["updates"], {"J2-001": "GND-S"})

    def test_invalid_sources_do_not_write(self):
        for bad in (b"", b"PROGRAM\x00", b"x" * 1048577, b"J1-001, A\nJ1-1, A",
                    b"CUSTOM_LABELS\nBEGIN\n J1-001, A", source + source,
                    b"J1-001, THROUGH\nJ1-002, THRU", b"J1-001, WRONG-S", b"J1-001, BAD!",
                    b"J1-001, A\nnot a label", b"J1-001, ",
                    b'INSTRUCTIONS\nBEGIN\nCUSTOMCOMPONENT, cmpCoilRes, """J1-001 (BAD-P)""\nEND\n' + source):
            self.src.write_bytes(bad)
            self.call("copy-names", self.src, lv, "--output", self.dst, ok=False)
            self.assertFalse(self.dst.exists())
        self.src.write_bytes(b"J1-25=GND\nJ2-025, GND\n")
        self.assertEqual(self.call("copy-names", self.src, lv)["updates"], {"J1-025": "GND-P", "J2-025": "GND-S"})
        self.call("copy-names", self.src, lv, "--output", self.out, ok=False)
        self.call("copy-names", self.src, lv, "--output", self.src, ok=False)
        self.assertFalse(self.out.exists())

    def test_standalone_round_trip(self):
        for newline in (b"\n", b"\r\n"):
            contents = named.replace(b"\n", newline)
            self.wir.write_bytes(contents)
            result = self.call("wir", self.wir, "--output", self.out)
            self.assertEqual(self.out.read_bytes(), contents)
            self.out.unlink()
            self.assertEqual(result["rows"], ["J1-001", "J1-002", "J1-006", "J1-007"])
            self.assertEqual(result["columns"], ["J2-001", "J2-002", "J2-003", "J2-006", "J2-007"])
            self.call("wir", self.wir, "--name", "J1-001=CASE", "--name", "J2-001=",
                      "--name", "J1-006=R_1", "--output", self.out)
            expected = named.replace(block, b"LABELS\n J1-001=CASE  \nJ1-006 = R_1\n")
            self.assertEqual(self.out.read_bytes(), expected.replace(b"\n", newline))
            self.assertEqual(self.wir.read_bytes(), contents)
            self.out.unlink()

    def test_standalone_add_remove_and_copy(self):
        self.assertEqual(self.call("copy-names", self.wir, hv)["updates"],
                         {"J1-001": "GND_P-P", "J2-001": "GND_S-S"})
        self.call("wir", self.wir, "--name", "J1-001=", "--name", "J2-001=", "--output", self.out)
        self.assertEqual(self.out.read_bytes(), wir)
        self.out.unlink()
        self.wir.write_bytes(wir)
        self.call("copy-names", self.src, self.wir, "--output", self.out)
        self.assertEqual(self.out.read_bytes(),
                         wir.replace(b"*Version", b"LABELS\nJ1-001 = RUN\nJ1-002 = CLK-P\nJ2-001 = RET\n*Version"))
        self.assertEqual(self.call("wir", self.out)["labels"]["J1-002"], "CLK-P")
        self.call("wir", self.wir, "--output", self.dst, ok=False)
        self.call("wir", self.wir, "--output", self.wir, ok=False)
        self.assertFalse(self.dst.exists())

    def test_standalone_refuses_bad_edits_and_other_formats(self):
        for label in ("1NEG", "J1-1", "j2-01", "J1-001", "bad name", "A" * 31, "Gnd_S", "X\n)"):
            self.call("wir", self.wir, "--name", "J1-001=" + label, "--output", self.out, ok=False)
        self.call("wir", self.wir, "--name", "J1-015=BAD", "--output", self.out, ok=False)
        self.call("wir", lv, "--output", self.out, ok=False)
        for bad in (b"\x00" + named, named[:-2], named + b"extra", named.replace(block, block + block),
                    named.replace(block, block + b"J2-001=OTHER\n"), named.replace(b"GND_P", b"bad name"),
                    named.replace(b"\n", b"\r\n", 1), named.replace(b"WIRE LIST SIGNATURE:", b"OTHER:")):
            self.wir.write_bytes(bad)
            self.call("wir", self.wir, "--output", self.out, ok=False)
        self.assertFalse(self.out.exists())


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]], verbosity=2)
