"""Name transfer and net edits across synthetic Easy-Wire and standalone programs."""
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

    def test_compare_hipot_and_standalone(self):
        self.call("hipot", hv, "--dw-voltage", "250", "--add-wire", "J1-001,J2-002",
                  "--name", "J1-001=BUS", "--output", self.dst)
        diff = self.call("compare", hv, self.dst)
        self.assertFalse(diff["identical"])
        self.assertEqual({row["field"] for row in diff["values"]}, {"DW_VOLTAGE", "WIRE"})
        self.assertEqual(diff["names"], [{"field": "J1-001", "before": "", "after": "BUS-P"}])
        self.assertEqual(diff["other"], [])
        self.assertEqual(diff["codes"], [])
        self.dst.write_bytes(hv.read_bytes().replace(b"COMPONENT_RESISTANCE , 5.00 MOhm",
                                                     b"COMPONENT_RESISTANCE , 6.00 MOhm"))
        diff = self.call("compare", hv, self.dst)
        self.assertEqual(diff["values"], [{"field": "COMPONENT_RESISTANCE",
                                           "before": "5.00 MOhm", "after": "6.00 MOhm"}])
        self.call("wir", self.wir, "--set-net", "1=J1-001,J2-006", "--output", self.out)
        diff = self.call("compare", self.wir, self.out)
        self.assertEqual(diff["values"], [{"field": "Net 1", "before": "J1-001, J2-001",
                                           "after": "J1-001, J2-006"}])
        self.assertEqual(diff["names"], [])
        self.out.write_bytes(named.replace(b"15 ohm", b"16 ohm"))
        diff = self.call("compare", self.wir, self.out)
        self.assertFalse(diff["identical"])
        self.assertEqual(diff["values"], [])
        self.assertIn("components", diff["scope"])
        self.call("compare", hv, self.wir, ok=False)
        self.assertEqual(self.wir.read_bytes(), named)

    def test_compare_learn_preserves_imported_codes(self):
        self.call("export", lv, self.dst, "--name", "J1-001=BUS")
        edited = self.dst.with_name("edited.txt")
        self.call("export", self.dst, edited, "--pair", "J1-001,J2-001,12,8,0.04")
        diff = self.call("compare", self.dst, edited)
        self.assertEqual(diff["values"], [{"field": "J1-001-J2-001", "before": "5 Ω  ±100%   0.03 s",
                                           "after": "12 Ω  ±8%   0.04 s"}])
        self.assertEqual(diff["codes"], [])
        self.assertEqual(diff["names"], [])
        self.assertTrue(self.call("compare", edited, edited)["identical"])

    def test_compare_metadata_without_measurement_changes(self):
        data = lv.read_bytes().replace(b"CoilCheck.cmp", b"Other.cmp").replace(b"\r\n", b"\n")
        self.dst.write_bytes(data if b"\r\n" in lv.read_bytes() else data.replace(b"\n", b"\r\n"))
        diff = self.call("compare", lv, self.dst)
        self.assertFalse(diff["identical"])
        self.assertEqual(diff["values"], [])
        self.assertEqual({row["field"] for row in diff["other"]}, {"Component script", "Line endings"})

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
        original = self.call("check", lv)
        self.assertEqual(loaded["pairs"][0]["stepLabel"], "cmpCoilRes(..1TWR1S..)")
        self.assertEqual(len(loaded["pairs"]), len(original["pairs"]))
        for pair, before in zip(loaded["pairs"], original["pairs"]):
            self.assertEqual(pair["stepLabel"], pair["generatedLabel"])
            for key in ("from", "to", "expected", "tolerance", "settle"):
                self.assertEqual(pair[key], before[key])
        self.assertIn(b'""J1-001 (RUN-P)""', self.dst.read_bytes())
        self.assertIn(b'""J2-001 (RET-S)""', self.dst.read_bytes())
        for contents in (self.dst.read_bytes(), self.dst.read_bytes().split(b"CUSTOM_LABELS")[0]):
            self.src.write_bytes(contents)
            self.assertEqual(self.call("copy-names", self.src, lv)["updates"], loaded["labels"])
        self.assertEqual(self.call("copy-names", self.dst, self.dst)["updates"], {})
        self.src.write_bytes(b"NETNAMES\nBEGIN\n GND, J2-001\nEND\n")
        self.assertEqual(self.call("copy-names", self.src, lv)["updates"], {"J2-001": "GND-S"})

    def test_export_preserves_codes_until_regenerated(self):
        data = lv.read_bytes().replace(b"\n", b"\r\n")
        data = data.replace(b"LABEL, J1-001-J2-001", b"LABEL, cmpCoilRes(..ABC123..)")
        self.src.write_bytes(data)
        args = ["--name", "J1-001=GND", "--name", "J2-001=GND",
                "--pair", "J1-001,J2-001,330.5,10,0.12"]
        kept = self.call("export", self.src, self.dst, *args)
        self.assertEqual(kept["pairs"][0]["stepLabel"], "cmpCoilRes(..ABC123..)")
        self.assertEqual(kept["pairs"][0]["generatedLabel"], "cmpCoilRes(..P1EX1B..)")
        self.assertEqual(len(kept["labelChanges"]), 168)
        out = self.dst.with_name("regenerated.txt")
        result = self.call("export", self.src, out, "--regenerate-labels", *args)
        self.assertEqual(len(result["labelChanges"]), 169)
        self.assertEqual(out.read_bytes(), self.dst.read_bytes().replace(b"..ABC123..", b"..P1EX1B.."))
        self.assertEqual(self.src.read_bytes(), data)
        self.assertEqual(self.call("check", out)["labelChanges"], [])
        self.assertEqual(self.call("check", out)["pairs"][0]["stepLabel"], "cmpCoilRes(..P1EX1B..)")
        self.call("export", self.src, out, "--regenerate-labels", ok=False)

    def test_explicit_regeneration_only_changes_instruction_labels(self):
        result = self.call("export", lv, self.dst, "--regenerate-labels")
        self.assertEqual(result["pairs"][0]["stepLabel"], "cmpCoilRes(..KZJY8V..)")
        self.assertEqual(result["pairs"][1]["stepLabel"], "cmpCoilRes(..2FBYBT..)")
        self.assertEqual(result["edited"], 0)
        data = self.dst.read_bytes()
        for pair in result["pairs"]:
            label = pair["stepLabel"]
            self.assertRegex(label, r"^cmpCoilRes\(\.\.[0-9A-FHJKLMNPR-Z]{6}\.\.\)$")
            data = data.replace(label.encode(), (pair["from"] + "-" + pair["to"]).encode())
        self.assertEqual(data, lv.read_bytes())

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

    def test_wirelist_net_changes(self):
        for newline in (b"\n", b"\r\n"):
            before = named.replace(b"\n", newline)
            self.wir.write_bytes(before)
            initial = self.call("wir", self.wir)
            self.assertTrue(initial["canEditNets"])
            self.assertEqual(initial["nets"], [
                {"number": 1, "pins": ["J1-001", "J2-001"]},
                {"number": 2, "pins": ["J1-002", "J2-002", "J2-003"]}])
            # A same-side bus and component pins. No component is rewritten.
            args = ["wir", self.wir, "--set-net", "1=J1-001,J1-002,J2-003",
                    "--remove-net", "2", "--set-net", "3=J1-006,J2-006", "--name", "J2-001=RET"]
            preview = self.call(*args)
            self.assertFalse(self.out.exists())
            self.assertEqual(len(preview["netChanges"]), 3)
            self.assertEqual(len(preview["changes"]), 1)
            saved = self.call(*args, "--output", self.out)
            self.assertEqual(preview["nets"], saved["nets"])
            reopened = self.call("wir", self.out)
            self.assertEqual(reopened["nets"], saved["nets"])
            self.assertEqual(reopened["labels"]["J2-001"], "RET")
            expected = named.replace(b"1 J1-001 J2-001\n2 J1-002 J2-002\n  J2-003",
                                     b"1  J1-001  J1-002  J2-003\n3  J1-006  J2-006").replace(b"GND_S", b"RET")
            self.assertEqual(self.out.read_bytes(), expected.replace(b"\n", newline))
            self.assertEqual(self.wir.read_bytes(), before)
            self.out.unlink()

    def test_wirelist_swap_and_comment_preservation(self):
        contents = wir.replace(b"1 J1-001 J2-001", b"1 J1-1 J2-01  * header\n* keep")
        contents = contents.replace(b"2 J1-002 J2-002", b"4 J1-002 J2-002").replace(b"  J2-003", b"  J2-003 * tail")
        self.wir.write_bytes(contents)
        self.call("wir", self.wir, "--set-net", "1=J1-001,J2-001", "--output", self.out)
        self.assertEqual(self.out.read_bytes(), contents)
        self.out.unlink()
        self.call("wir", self.wir, "--set-net", "1=J1-001,J2-002", "--set-net", "2=J1-006,J2-006",
                  "--set-net", "4=J1-002,J2-001", "--output", self.out)
        output = self.out.read_bytes()
        self.assertIn(b"1  J1-001  J2-002  * header\n* keep\n2  J1-006  J2-006\n4  J1-002  J2-001", output)
        self.assertIn(b"* tail\nCHECK COMPONENTS", output)
        self.assertNotIn(b"LABELS", output)
        self.assertEqual(output.split(b"CHECK COMPONENTS")[1], contents.split(b"CHECK COMPONENTS")[1])

    def test_wirelist_net_validation(self):
        for value in ("1=J1-001", "1=J1-001,J1-1", "1=J1-001,J2-003", "0=J1-001,J2-001",
                      "1=J1-001,J3-001", "1=J1-001,J2-025", "1=J1-001,GND_P", "1=J1-001,,J2-001",
                      "1=J1-001,J2-001 *", "1=J1-001,J2-001\n)", "x=J1-001,J2-001"):
            self.call("wir", self.wir, "--set-net", value, "--output", self.out, ok=False)
        for options in (["--remove-net", "1", "--remove-net", "2"], ["--remove-net", "6"],
                        ["--set-net", "2=J1-001,J2-001", "--remove-net", "2"]):
            self.call("wir", self.wir, *options, "--output", self.out, ok=False)
        self.assertFalse(self.out.exists())
        self.assertEqual(self.wir.read_bytes(), named)

    def test_wirelist_ambiguous_nets_still_allow_labels(self):
        for replacement in (b"", b"1 J1-001 J2-001\n2 J2-1 J1-002\n",
                            b"1 J1-001 J2-001\n2 J3-005 J4-020\n", b"1 J1-001 J2-001\nUNKNOWN NET\n",
                            b"1 J1-001 J2-001\n2 J2-002\n", b"1 J1-001 J2-001 2 J1-002 J2-002\n"):
            contents = named.replace(b"1 J1-001 J2-001\n2 J1-002 J2-002\n  J2-003\n", replacement)
            self.wir.write_bytes(contents)
            info = self.call("wir", self.wir)
            self.assertFalse(info["canEditNets"])
            self.assertEqual(info["nets"], [])
            self.call("wir", self.wir, "--set-net", "1=J1-001,J2-001", "--output", self.out, ok=False)
            self.call("wir", self.wir, "--name", "J1-001=NEW", "--output", self.out)
            self.assertEqual(self.out.read_bytes(), contents.replace(b"GND_P", b"NEW"))
            self.out.unlink()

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
