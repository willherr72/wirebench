"""Exercise the public command with synthetic, offline 4250 files."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

exe, source = sys.argv[1:]
sample = Path(source).read_bytes()


class Hipot(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.src = Path(folder.name) / "input.txt"
        self.dst = self.src.with_name("draft.txt")
        self.src.write_bytes(sample)

    def call(self, *args, ok=True):
        p = subprocess.run([exe, *args, "--json"], capture_output=True)
        self.assertEqual(p.returncode, 0 if ok else 1, p)
        return json.loads(p.stdout if ok else p.stderr)

    def test_edit_all_settings(self):
        for end in (b"\n", b"\r\n"):
            data = sample.replace(b"\n", end)
            self.src.write_bytes(data)
            args = ["hipot", self.src, "--dw-voltage", "250", "--dw-current", "300", "--dw-dwell", "125",
                    "--ir-voltage", "175", "--ir-resistance", "25.5", "--ir-time", "15"]
            preview = self.call(*args)
            self.assertEqual(len(preview["changes"]), 6)
            self.assertFalse(self.dst.exists())
            result = self.call(*args, "--output", self.dst)
            self.assertEqual(result["changes"], preview["changes"])
            self.assertEqual(self.src.read_bytes(), data)
            out = self.dst.read_bytes()
            for key, value in [("DW_VOLTAGE", "250 V"), ("DW_CURRENT", "300 uA"), ("DW_DWELL", "125 ms"),
                               ("IR_VOLTAGE", "175 V"), ("IR_RESISTANCE", "25.5 MOhm"), ("IR_TESTTIME", "15 ms")]:
                self.assertIn(b"    " + key.encode() + b" , " + value.encode() + end, out)
            self.assertIn(b"Standard Settings,  DC,  250 V,  300 uA,  125 ms,  175 V,  25.5 MOhm,  15 ms,", out)
            self.assertEqual(out.count(end), data.count(end))
            self.assertEqual(out.split(b"INSTRUCTIONS")[1].split(b"HIPOT_PARAMETERS")[0],
                             data.split(b"INSTRUCTIONS")[1].split(b"HIPOT_PARAMETERS")[0])
            self.assertEqual(out.split(b"CUSTOM_LABELS")[1], data.split(b"CUSTOM_LABELS")[1])
            for line in data.splitlines():
                if not line.strip().startswith((b"DW_VOLTAGE ", b"DW_DWELL ", b"DW_CURRENT ", b"IR_TESTTIME ",
                                                b"IR_VOLTAGE ", b"IR_RESISTANCE ", b"Standard Settings,")):
                    self.assertIn(line + end, out)
            copy = self.call("hipot", self.dst)
            self.assertEqual(copy["settings"], preview["settings"])
            self.assertFalse(copy["changes"])
            self.call("hipot", self.src, "--output", self.dst, ok=False)
            self.assertEqual(self.dst.read_bytes(), out)
            self.dst.unlink()

    def test_units_and_lossless_copy(self):
        data = (sample.replace(b"200 V", b"0.20 kV").replace(b"100 uA", b"0.1 mA")
                .replace(b"DW_REALCURRENT , 0.1 mA", b"DW_REALCURRENT , 100 uA")
                .replace(b"10 ms", b"0.010 s").replace(b"5.00 MOhm,", b"5000 kOhm,")
                .replace(b"IR_RESISTANCE , 5.00 MOhm", b"IR_RESISTANCE , 5000 kOhm"))
        self.src.write_bytes(data)
        r = self.call("hipot", self.src, "--dw-voltage", "200.0", "--output", self.dst)
        self.assertEqual(r["settings"], dict(dwVoltage="200", dwCurrent="100", dwDwell="10",
                                              irVoltage="150", irResistance="5", irTime="2"))
        self.assertEqual(self.dst.read_bytes(), data)

    def test_ranges_and_wrong_inputs(self):
        for option, low, high in [("--dw-voltage", 50, 1500), ("--ir-voltage", 50, 1500),
                                  ("--dw-current", 100, 1500), ("--dw-dwell", 10, 120000),
                                  ("--ir-resistance", 5, 1000), ("--ir-time", 2, 120000)]:
            for value in (low, high):
                self.call("hipot", self.src, option, str(value))
            for value in (str(low - 1), str(high + 1), str(high) + ".000000001", "1e2", "NaN", "100 V", "-10"):
                self.call("hipot", self.src, option, value, "--output", self.dst, ok=False)
                self.assertFalse(self.dst.exists())
        for args in (["--dw-voltage", "200", "--dw-voltage", "250"], ["--safety-switch", "Off"],
                     ["--wait-for-button", "Off"], ["--wire", "J1-001,J2-005"]):
            self.call("hipot", self.src, *args, "--output", self.dst, ok=False)
        self.call("hipot", self.src, "--output", self.src, ok=False)
        self.call("export", self.src, self.dst, ok=False)
        self.call("hipot", Path(source).with_name("example.txt"), "--output", self.dst, ok=False)
        self.assertFalse(self.dst.exists())
        self.assertEqual(self.src.read_bytes(), sample)

    def test_wires_and_labels(self):
        args = ["--replace-wire", "J1-002,J2-001,J1-003,J2-002",
                "--remove-wire", "J1-025,J2-025", "--add-wire", "J1-001,J2-002",
                "--name", "J1-001=GND", "--name", "J2-002=GND-S", "--name", "J1-002=",
                "--name", "J1-003=RETURN", "--ir-time", "12"]
        preview = self.call("hipot", self.src, *args)
        self.assertFalse(self.dst.exists())
        self.assertEqual(preview["wireCount"], 3)
        self.assertEqual(preview["wires"], ["J1-001,J2-001", "J1-003,J2-002", "J1-001,J2-002"])
        self.assertEqual(preview["nets"], [["J1-001", "J1-003", "J2-001", "J2-002"]])
        self.assertEqual(preview["labels"], {"J1-001": "GND-P", "J1-003": "RETURN-P", "J2-002": "GND-S"})
        self.assertTrue(preview["netChanges"])
        self.call("hipot", self.src, *args, "--output", self.dst)
        self.assertEqual(self.src.read_bytes(), sample)
        data = self.dst.read_bytes()
        self.assertIn(b"    WIRE,   J1-003,  J2-002, 5.0 Ohm\n", data)
        self.assertIn(b"     J1-001, GND-P\n     J1-003, RETURN-P\n     J2-002, GND-S\n", data)
        self.assertNotIn(b"POWER-P", data)
        self.assertNotIn(b"GND", data.split(b"CUSTOM_LABELS")[0])
        copy = self.call("hipot", self.dst)
        for key in ("wires", "labels", "nets", "settings", "waitForButton", "safetySwitch"):
            self.assertEqual(copy[key], preview[key])
        self.assertFalse(copy["changes"])
        self.assertFalse(copy["netChanges"])

    def test_bus_and_disconnected_names(self):
        before = self.call("hipot", self.src)
        merged = self.call("hipot", self.src, "--add-wire", "J1-025,J2-001", "--output", self.dst)
        self.assertEqual(len(merged["nets"]), 1)
        self.assertEqual(merged["nets"][0], ["J1-001","J1-002","J1-025","J2-001","J2-025"])
        split = self.call("hipot", self.dst, "--remove-wire", "J1-025,J2-001")
        self.assertEqual(split["nets"], before["nets"])
        self.assertTrue(split["netChanges"])
        detached = self.call("hipot", self.src, "--remove-wire", "J1-002,J2-001")
        self.assertEqual(detached["labels"], before["labels"])
        self.assertEqual(detached["unusedLabels"], ["J1-002"])
        self.assertTrue(any("J1-002" in line for line in detached["netChanges"]))

    def test_wire_validation(self):
        for args in (["--add-wire", "J1-001,J2-001"], ["--add-wire", "J1-001,J1-002"],
                     ["--add-wire", "J1-026,J2-001"], ["--add-wire", "J2-001,J1-001"],
                     ["--add-wire", "J1-001,J2-002,55 Ohm"], ["--remove-wire", "J1-001,J2-005"],
                     ["--replace-wire", "J1-001,J2-001,J1-002,J2-001"],
                     ["--replace-wire", "J1-024,J2-024,J1-001,J2-003"],
                     ["--remove-wire", "J1-001,J2-001", "--remove-wire", "J1-002,J2-001",
                      "--remove-wire", "J1-025,J2-025"],
                     ["--name", "J2-026=POWER"], ["--name", "J1-001=POWER-P"],
                     ["--name", "J1-001=THRU", "--name", "J1-003=THROUGH"],
                     ["--name", "J1-001=GND-S"], ["--name", "J2-001=GND,P"],
                     ["--name", "J1-001=A", "--name", "J1-001=B"],
                     ["--name", "J1-001=A\n    HIPOTASSEMBLY , Off"]):
            self.call("hipot", self.src, *args, "--output", self.dst, ok=False)
            self.assertFalse(self.dst.exists())
        self.assertEqual(self.src.read_bytes(), sample)

    def test_keep_unmodified_formatting(self):
        raw = sample.replace(b"J1-001,  J2-001, 5.0 Ohm", b"J1-001,    J2-001,   5.00 Ohm")
        raw = raw.replace(b"J1-002, POWER-P", b"J1-002,   POWER-P").replace(b"\n", b"\r\n")
        self.src.write_bytes(raw)
        self.call("hipot", self.src, "--add-wire", "J1-024,J2-005", "--name", "J2-005=RET",
                  "--output", self.dst)
        expected = raw.replace(b"END\r\n\r\nHIPOT_PARAMETERS",
                               b"    WIRE,   J1-024,  J2-005, 5.0 Ohm\r\nEND\r\n\r\nHIPOT_PARAMETERS")
        expected = expected.replace(b"POWER-P\r\n", b"POWER-P\r\n     J2-005, RET-S\r\n")
        self.assertEqual(self.dst.read_bytes(), expected)

    def test_extended_range_is_read_only(self):
        self.src.write_bytes(sample.replace(b"200 V", b"1.75 kV"))
        self.assertTrue(self.call("hipot", self.src)["readOnly"])
        self.call("hipot", self.src, "--dw-voltage", "100", ok=False)
        self.call("hipot", self.src, "--add-wire", "J1-024,J2-004", ok=False)
        self.call("hipot", self.src, "--name", "J1-003=GND", ok=False)
        self.call("hipot", self.src, "--output", self.dst, ok=False)
        self.assertFalse(self.dst.exists())


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]], verbosity=2)
