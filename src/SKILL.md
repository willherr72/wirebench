---
name: wirebench
description: Inspect and edit low-voltage Learn text exports on Linux.
---

Use `wirebench check INPUT --json` before editing. Use `wirebench export INPUT NEW.txt --name J1-001=GND --name J2-001=GND --pair J1-001,J2-001,5,100,0.03 --json` with the requested edits only. The example values illustrate ohms, percent and seconds. Keep physical pins and measurement direction intact. Check the new file, unnamed pins, missing pairs and changed limits. Treat it as a candidate for review and station verification. These file commands work offline. The separate `wirebench ctl preview INPUT` command drafts standalone Lua calls offline. Hardware access is outside the editing workflow.

For a supported wire-only 4250 DC HiPot file use `wirebench hipot INPUT --json` for offline review. Treat the settings as file contents only. Never infer HiPot nets from resistance checks.
