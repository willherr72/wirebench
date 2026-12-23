---
name: wirebench
description: Inspect and edit low-voltage Learn exports and Cirris 4250 DC HiPot files offline on Linux.
---

For low-voltage files use `wirebench check INPUT --json` before editing. Use `wirebench export INPUT NEW.txt --name J1-001=GND --name J2-001=GND --pair J1-001,J2-001,5,100,0.03 --json` with the requested edits only. The example values illustrate ohms, percent and seconds. Keep physical pins and measurement direction intact. Check the new file, unnamed pins, missing pairs and changed limits. Treat it as a candidate for review and station verification. These file commands work offline. The separate `wirebench ctl preview INPUT` command drafts standalone Lua calls offline. Hardware access is outside the editing workflow.

For a wire-only Cirris 4250 DC HiPot file, use `wirebench hipot INPUT --json`. Check `readOnly`, the nets, and the start and safety flags. Preview requested changes with `--dw-voltage V`, `--dw-current uA`, `--dw-dwell ms`, `--ir-voltage V`, `--ir-resistance MOhm` and `--ir-time ms`. Specify only the requested values. Add `--output NEW.txt` to save a draft. Reopen the draft with `wirebench hipot NEW.txt --json` and verify the changes. Treat these settings as file contents only. Preserve topology and safety preferences. Never infer HiPot nets from resistance checks.
