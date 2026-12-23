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
                     ["--wait-for-button", "Off"], ["--name", "J1-001=A"], ["--wire", "J1-001,J2-005"]):
            self.call("hipot", self.src, *args, "--output", self.dst, ok=False)
        self.call("hipot", self.src, "--output", self.src, ok=False)
        self.call("export", self.src, self.dst, ok=False)
        self.call("hipot", Path(source).with_name("example.txt"), "--output", self.dst, ok=False)
        self.assertFalse(self.dst.exists())
        self.assertEqual(self.src.read_bytes(), sample)

    def test_extended_range_is_read_only(self):
        self.src.write_bytes(sample.replace(b"200 V", b"1.75 kV"))
        self.assertTrue(self.call("hipot", self.src)["readOnly"])
        self.call("hipot", self.src, "--dw-voltage", "100", ok=False)
        self.call("hipot", self.src, "--output", self.dst, ok=False)
        self.assertFalse(self.dst.exists())


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]], verbosity=2)
