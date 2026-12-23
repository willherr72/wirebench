"""Replay validated Learn pairs as ideal resistance cases, never as test results."""
import json
from pathlib import Path
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
exe, file, *reference = sys.argv[1:]
program = json.loads(subprocess.check_output([exe, "check", file, "--json"]))
draft = json.loads(subprocess.check_output([exe, "ctl", "preview", file]))
calls = [f'{i} cmpCoilRes("{p["from"]}","{p["to"]}","{p["expected"]}",{p["tolerance"]},{p["settle"]})'
         for i, p in enumerate(program["pairs"], 1)]
assert draft["checkComponents"] == calls
assert draft["count"] == program["count"]
cases = "".join("\t".join(pair[k] for k in ("from", "to", "expected", "tolerance", "settle")) + "\n"
                for pair in program["pairs"])
subprocess.run(["lua5.1", root/"tests/coils.lua", root/"standalone/WBCOIL.CMP", *reference],
               input=cases, text=True, check=True, timeout=10)
