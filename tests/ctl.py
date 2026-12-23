"""Drive the built Linux client through a real tty. No tester or privileges required."""
import array
import fcntl
import json
import os
import pty
import select
import signal
import subprocess
import sys
import termios
import time
import unittest

EXE = os.path.abspath(sys.argv.pop(1))
START = [("", "*")]
EXIT = [("EXIT", "T")]


def identified(model="4250"):
    return START + [("IDEN", "T\r\n"), ("STAT", f"(SIGNATURE {model} 128)\r\n"),
                    ("VERS", "T"), ("STAT", "(2026.1)")]


class NativeCtl(unittest.TestCase):
    def talk(self, options, exchanges, error=""):
        master, slave = pty.openpty()
        self.addCleanup(os.close, master)
        self.addCleanup(os.close, slave)
        before = termios.tcgetattr(slave)
        cmd = [EXE, "ctl", options[0], os.ttyname(slave), *options[1:]]
        with subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as proc:
            try:
                for expected, reply in exchanges:
                    line = bytearray()
                    while not line.endswith(b"\r"):
                        self.assertTrue(select.select([master], [], [], 4)[0], expected)
                        line += os.read(master, 1024)
                    self.assertEqual(line, (expected + "\r").encode())
                    if not expected:
                        # TCGETS2: read back the kernel's input and output speeds at handshake.
                        buf = array.array("I", [0] * 11)
                        fcntl.ioctl(slave, 0x802C542A, buf)
                        rate = 9600 if "--rs232" in options else 0xBADBEEF
                        self.assertEqual(list(buf[-2:]), [rate, rate])
                    if reply is None:
                        proc.send_signal(signal.SIGINT)
                        continue
                    packet = reply.encode()
                    if len(packet) > 4:
                        os.write(master, packet[:3])
                        time.sleep(0.002)
                        packet = packet[3:]
                    if packet:
                        os.write(master, packet)
                out, err = proc.communicate(timeout=5)
            finally:
                if proc.poll() is None:
                    proc.kill()
            self.assertEqual(termios.tcgetattr(slave), before)
            self.assertFalse(select.select([master], [], [], 0)[0], "extra CTL commands")
            self.assertEqual(proc.returncode, int(bool(error)), err)
            if error:
                self.assertFalse(out)
                self.assertIn(error, json.loads(err)["error"])
            else:
                self.assertFalse(err)
                return json.loads(out)

    def test_usb_probe(self):
        data = self.talk(["probe"], identified() + [("GETV", "T"), ("STAT", "(1500)")] + EXIT)
        self.assertEqual((data["model"], data["firmware"], data["getv"]), ("4250", "2026.1", "1500"))

    def test_no_hv_query_on_4200(self):
        data = self.talk(["probe", "--rs232"], identified("4200") + EXIT)
        self.assertNotIn("getv", data)

    def test_rejected_capability(self):
        data = self.talk(["probe"], identified() + [("GETV", "F"), ("STAT", "(unknown)")] + EXIT)
        self.assertEqual(data["getvAck"], "F")

    def test_scripts_and_adapters(self):
        listing = 'ONE.CMP\r\nTWO.CMP'
        for response in [[('F_LI("*.cmp")', f"({listing})")],
                         [('F_LI("*.cmp")', 'T'), ('STAT', f"({listing})")]]:
            self.assertEqual(self.talk(["scripts"], identified() + response + EXIT)["components"], listing)
        self.assertEqual(self.talk(["adapters"], identified() + [("A_GE", "T"), ("STAT", "(D507F1 64)")] +
                                   EXIT)["adapters"], "D507F1 64")

    def test_wirelists(self):
        data = self.talk(["programs"], identified() + [("M_LI", "T"), ("STAT", "(1 X\r\n2 Y)")] + EXIT)
        self.assertEqual(data["memory"], "1 X\r\n2 Y")
        wirelist = 'X\r\n1 cmpExample(")")\r\n2 cmpTest(3,5)'
        data = self.talk(["read", "4"], identified() + [("M_GE(4)", "T"), ("STAT", f"({wirelist})")] + EXIT)
        self.assertEqual(data["wirelistStatus"], wirelist)

    def test_mval(self):
        for content in ["2\r\n0,A,B,6.3\r\n1,C,D,1024\r\n", "(2\n0,A,B,6.3\n1,C,D,1024)"]:
            data = self.talk(["values"], identified() + [("MVAL(1)", "T"), ("STAT", content)] + EXIT)
            self.assertEqual(data["previousTestValues"][1], {"from":"C","to":"D","type":"1","value":"1024"})
        for ack, content, err in [("F","(unavailable)","SPC"), ("T","(2\n0,A,B,0)","count"),
                                  ("T","(1\n0,A,B,)","record")]:
            self.talk(["values"], identified() + [("MVAL(1)", ack), ("STAT", content)] + EXIT, err)

    def test_spot_preserves_above_threshold_reading(self):
        data = self.talk(["resistance", "J1-001", "J2-013", "--unpowered"],
                         identified() + [("RESI(J1-001 J2-013)", "F"), ("STAT", "(6.4 ohm)")] + EXIT)
        self.assertEqual((data["thresholdAck"], data["rawStatus"]), ("F", "6.4 ohm"))
        self.assertNotIn("passed", data)

    def test_no_unrequested_commands(self):
        for args in [["read","3)\rH_TE"], ["resistance","J1-001","J2-002"],
                     ["resistance","J1-001","J1-001","--unpowered"],
                     ["resistance","J1-001","J2-003\r","--unpowered"], ["H_TE"], ["run"], ["CHTE"]]:
            self.talk(args, [], "Invalid arguments")
        self.talk(["probe"], [("", "?")], "handshake")
        self.talk(["probe"], START + [("IDEN","T"), ("STAT","(1100R+ 128)")] + EXIT, "identity")
        self.talk(["probe"], START + [("IDEN","T"), ("STAT","(1100H+ 4250)")] + EXIT, "identity")
        self.talk(["probe"], START + [("IDEN","?")] + EXIT, "acknowledgement")
        self.talk(["probe"], identified("4200") + [("EXIT","F")], "confirm EXIT")

    def test_interrupt_exits_remote_mode(self):
        self.talk(["programs"], identified() + [("M_LI", None)] + EXIT, "interrupted")

    def test_measurement_timeout_no_repeat(self):
        self.talk(["resistance","J1-001","J2-001","--unpowered"],
                  identified() + [("RESI(J1-001 J2-001)", "")] + EXIT, "Timed out")


if __name__ == "__main__":
    unittest.main(verbosity=2)
