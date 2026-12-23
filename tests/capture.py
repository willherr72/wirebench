"""Simulate the complete standalone event -> serial -> Wirebench path on Linux."""
import json
import os
from pathlib import Path
import pty
import select
import signal
import subprocess
import sys
import tempfile
import termios
import unittest

ROOT = Path(__file__).resolve().parents[1]
EXE = str(Path(sys.argv.pop(1)).resolve())
PROGRAM = str(Path(sys.argv.pop(1)).resolve())
PAIRS = json.loads(subprocess.check_output([EXE, "check", PROGRAM, "--json"]))["pairs"]
CASES = "".join("\t".join(p[k] for k in ("from", "to", "expected", "tolerance", "settle")) + "\n" for p in PAIRS)


def simulated(mode):
    return subprocess.check_output(["lua5.1", ROOT/"tests/report.lua", mode],
                                   input=CASES.encode(), timeout=10)


def modified(packet, field, replacement):
    # Recompute the checksum to exercise semantic checks independently of the link.
    fields = packet.split(b"|")[:-1]
    fields[field] = replacement
    text = b"|".join(fields)
    a = b = 0
    for c in text:
        a = (a + c) % 255
        b = (b + a) % 255
    return text + b"|" + str(b * 256 + a).encode() + b"\r\n"


class Report(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.good = simulated("good")

    def decode(self, data, code=0):
        with tempfile.NamedTemporaryFile() as f:
            f.write(data)
            f.flush()
            run = subprocess.run([EXE, "ctl", "decode", f.name, PROGRAM], capture_output=True, timeout=5)
        self.assertEqual(run.returncode, code, run.stderr)
        if code == 1:
            self.assertFalse(run.stdout)
            return json.loads(run.stderr)["error"]
        return json.loads(run.stdout)

    def test_all_pairs_and_settling(self):
        result = self.decode(self.good)
        self.assertEqual(result["source"], "replay")
        self.assertEqual(result["testerSerial"], "SIMULATE")
        self.assertEqual(result["status"], "PASS")
        self.assertEqual(len(result["measuredValues"]), len(PAIRS))
        for index, (row, pair) in enumerate(zip(result["measuredValues"], PAIRS), 1):
            self.assertEqual(row["step"], index)
            self.assertEqual((row["from"], row["to"]), (pair["from"], pair["to"]))
            self.assertEqual(row["settle"], float(pair["settle"]))
            self.assertEqual(row["tolerance"], float(pair["tolerance"]))
            self.assertEqual(row["status"], "PASS")
            expected = 900000 if pair["expected"] == "INF" else float(pair["expected"])
            self.assertAlmostEqual(float(row["measuredValue"]), expected)

    def test_nonnominal_readings_survive(self):
        rows = self.decode(simulated("offset"))["measuredValues"]
        for row in rows:
            if row["expected"] != "INF" and row["tolerance"] >= 1:
                self.assertAlmostEqual(float(row["measuredValue"]), float(row["expected"]) * .995)

    def test_only_faulty_pair_fails_even_with_matching_resistances(self):
        result = self.decode(simulated("bad"), 2)
        self.assertEqual(result["componentFailures"], 1)
        rows = result["measuredValues"]
        self.assertEqual(rows[0]["status"], "FAIL")
        self.assertTrue(any(row["measuredValue"] == rows[0]["measuredValue"] and row["status"] == "PASS"
                            for row in rows[1:]))

    def test_instrument_error_is_not_a_measurement(self):
        data = self.decode(simulated("fault"), 3)
        self.assertEqual(data["status"], "ERROR")
        self.assertNotIn("measuredValues", data)
        self.assertIsNone(data["diagnostics"][0]["measuredValue"])
        self.assertIn("current", data["diagnostics"][0]["errorMessage"])

    def test_cable_verdict_independent_of_coils(self):
        data = self.decode(simulated("other-failure"), 2)
        self.assertEqual((data["componentFailures"], data["status"]), (0, "FAIL"))
        self.assertIn("disagrees", self.decode(simulated("conflict"), 1))

    def test_abort_cleanup_and_bad_writes(self):
        for mode in ("no-shared", "restart", "lost-row", "setup-failure", "short-write"):
            with self.subTest(mode=mode):
                self.decode(simulated(mode), 1)

    def test_corrupt_or_incomplete(self):
        lines = self.good.splitlines(keepends=True)
        for broken in (self.good[:-1], self.good + self.good,
                       self.good.replace(b"PASS", b"FAIL", 1), b"".join(lines[1:]),
                       b"".join(lines[:1] + lines[2:]), b"".join(lines[:-2] + lines[-1:]),
                       b"".join(lines[:2] + lines[1:]), b"X"*500):
            self.decode(broken, 1)

    def test_wrong_program_run_or_result(self):
        lines = self.good.splitlines(keepends=True)
        for field, value in [(2,b"2"), (3,b"101"), (4,b"J1-099"), (5,b"J2-099"),
                             (6,b"991"), (7,b"11"), (8,b"0.04"), (9,b"NaN"),
                             (9,b"1e999"), (9,b"900000"), (10,b"FAIL")]:
            with self.subTest(field=field, value=value):
                self.decode(lines[0] + modified(lines[1], field, value) + b"".join(lines[2:]), 1)

    def test_receive_only_port(self):
        master, slave = pty.openpty()
        self.addCleanup(os.close, master)
        self.addCleanup(os.close, slave)
        before = termios.tcgetattr(slave)
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        path = Path(temp.name)/"session.wb1"
        for cancel in (False, True):
            cmd = [EXE, "ctl", "capture", os.ttyname(slave), PROGRAM]
            if not cancel:
                cmd += ["--trace", str(path)]
            with subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as proc:
                try:
                    self.assertTrue(select.select([proc.stderr], [], [], 5)[0])
                    self.assertIn(b"Listening", proc.stderr.readline())
                    self.assertEqual(termios.tcgetattr(slave)[4:6], [termios.B115200] * 2)
                    if cancel:
                        os.write(master, self.good[:7])
                        proc.send_signal(signal.SIGINT)
                    else:
                        data = self.good
                        while data:
                            self.assertTrue(select.select([], [master], [], 3)[1])
                            data = data[os.write(master, data[:37]):]
                    out, err = proc.communicate(timeout=5)
                finally:
                    if proc.poll() is None:
                        proc.kill()
            self.assertFalse(select.select([master], [], [], 0)[0], "unexpected transmission from host")
            self.assertEqual(termios.tcgetattr(slave), before)
            if cancel:
                self.assertEqual(proc.returncode, 1)
                self.assertFalse(out)
                self.assertIn(b"interrupted", err)
            else:
                self.assertEqual(proc.returncode, 0, err)
                decoded = json.loads(out)
                self.assertEqual(decoded["source"], "serial")
                self.assertEqual(path.read_bytes(), self.good)
                existing = subprocess.run(cmd, capture_output=True, timeout=3)
                self.assertEqual(existing.returncode, 1)
                self.assertIn(b"new filename", existing.stderr)
                self.assertEqual(path.read_bytes(), self.good)
                self.assertEqual(decoded["measuredValues"], self.decode(self.good)["measuredValues"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
