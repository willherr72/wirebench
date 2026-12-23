# Cirris 4200 / 4250 on Linux

Wirebench has an experimental native CTL client and a separate standalone Lua prototype. Linux pseudo-terminal tests exercise the compiled program. Neither the USB driver on a real tester nor the on-device Lua runtime has been verified yet. The Qt editor works offline with supported low-voltage programs and Cirris 4250 DC HiPot text files.

## First bench session

Use an idle tester in standalone local mode. Close other controllers, disconnect the device under test and leave the fixture empty. The probe briefly takes remote control. It sends no measurement, program start or configuration command.

1. Run `wirebench ctl ports` before and after plugging in the powered tester's USB Type B port. Check the new device against the actual cable. This command only lists names. Paths under `/dev/serial/by-id` can be aliases for the same port.
2. Run `wirebench ctl probe /dev/ttyACM0` with the verified device in place of the example path. If USB creates no serial device, record the new entry in `lsusb`. A separate RS-232 connection is another option. For example, `wirebench ctl probe /dev/ttyUSB0 --rs232` selects 9600 8N1 for a USB-to-RS-232 adapter attached to the tester's serial port.
3. Save the JSON identity, firmware and any error text. Check that the front panel is back in local mode. Stop if a command times out or the identity is unexpected. Confirm local control on the tester before proceeding.
4. Use the inspection commands below to locate a known standalone, low-voltage sample from this station. A sample with a custom component would establish the point syntax, script path and binding. Keep an unchanged copy of the original program and script.

| Command after `wirebench ctl` | Request | Interpretation |
| --- | --- | --- |
| `probe PORT` | `IDEN`, `VERS`, then `GETV` on a 4250 | Scanner capability is separate from the configured test voltage, installed options and interlock state. Check `getvAck`. |
| `adapters PORT` | `A_GE` | Adapter signatures and strapping. The four-character command table and the example spelling `A_GET` differ. |
| `scripts PORT` | `F_LI("*.cmp")` | Component files in the current tester directory. Absence here does not establish licensing. |
| `programs PORT` | `M_LI` | Memory inventory. |
| `read PORT SLOT` | `M_GE` | Raw status for a positive memory location. Verify the actual slot. The outer CTL status parentheses are removed. Treat this as inspection data, never as a restorable backup. |
| `values PORT` | `MVAL(1)` | Previous test only. Requires SPC enabled and Values ON for that test. Data may be stale. Types, point names and values are preserved as strings. |
| `preview INPUT.txt` | None | Offline proposed component calls and labels from a validated LV Learn file. |
| `resistance PORT J1-001 J2-001 --unpowered` | `RESI` | **Applies measurement current.** Only for a separately verified, passive, unpowered reference fixture. The first pin is the source. |

The CTL controller commands take an explicit port and accept `--rs232`. The separate Lua receiver below uses its own serial settings. Disconnect external supplies. Confirm point assignments and fixture suitability before any measurement. A spot check returns the original threshold flag and status text. An F can mean a resistance above threshold, an open or the CALC setting. It is insufficient to classify a coil or an open. This command has no programmable dwell.

The [CTL User Guide](https://cirris.com/download/cirris-test-language/) (2021.4.0, pp. 5–9, 18–28, 30, 37, 43, 45, 49) gives the 4200 Series USB selector as `0xBADBEEF` (195935983). Wirebench sets it through Linux termios2 and checks the speed returned by the kernel. This is a USB line-coding value. Physical RS-232 uses ordinary baud settings. The client sends a carriage return, requires a fresh asterisk handshake, then requests one reply at a time using STAT. It attempts EXIT on completion, interruption or error after a successful handshake. A failed connection can leave the tester in remote mode. The detailed asterisk example lists older models, and the guide gives no 42xx identity example. Unexpected replies stop the session without attempting a different command sequence.

## Individual cmpCoilRes readings

Wirebench 0.3 includes a prototype for a dedicated result channel. The 4200 Series manual (§§2.3, 26.2) describes standalone scripting and two configurable serial ports. Cirris's [firmware notes](https://cirris.com/4200-firmware-updater-version-history-notes/) mention SetSerialParams and WriteToSerial on this series. Its [standalone scripting reference](https://cirris.com/download/cirris-1100-series-and-touch-1-scripting-manual/) documents the following mechanics on older testers. Exact firmware behavior still needs bench verification.

| Stage | Source in the Lua manual | Prototype behavior |
| --- | --- | --- |
| LV start | DoOnTestEvent, pp. 14–15 | Event 2 initializes the serial port, sends BEGIN and starts a new batch. |
| Each component | .test, p. 28 and Global Variable Space, p. 53 | WBCOIL.CMP records the final value, verdict, error text, pin direction, expected value, tolerance and settle time in shared `components[]` strings. It preserves the tester's component return convention. |
| Pin identity | GetPinLabel, p. 84 | Numeric point arguments are resolved with the default-label option. Physical point names are compared to the program, including order. |
| End of test | DoOnTestEvent and GetCableStatus, pp. 14, 77 | Event 3 sends the buffered rows and the separate cable status. In continuous mode this event can wait for cable removal. The event script clears its data after the run. |
| Transport | SetSerialParams, p. 147 and WriteToSerial, pp. 169–170 | WBREAD.LUA defaults to com1 at 115200 8N1. There is no serial transmission inside the measurement loop. |

The CTL guide lists standard measurement types for MVAL, which requires SPC and Values ON. The standalone Lua reference also describes GetComponentDetails with detail 6 for a recent measurement, but its component list does not establish custom script support. Capturing the resistance where the component computes it avoids both dependencies and a second electrical reading. The receiver works offline without an SPC system or a database.

### Try the receiver

First verify the loading of a standalone low-voltage wirelist with an approved passive fixture. This is experimental and intended for bench evaluation. Keep the production Easy-Wire script and program unchanged. The Learn text is used on Linux for matching. A separate standalone .wir on the tester must contain the same checks and bind **both** WBCOIL.CMP as Components and WBREAD.LUA as TestEvents. The installed copies live under `~/.local/share/wirebench/` for a local user installation. Do not replace an existing event script without reviewing its behavior. The prototype reserves shared component slots 1 through 627 while active. It supports up to 625 directed checks.

1. Confirm the firmware, scripting option, adapter mapping and point syntax on a known standalone LV program. Verify the required instrument-to-PC serial cable pinout for the actual hardware. Choose one port for Lua under System Settings → Local Printer/Serial. Keep this port free of CTL and automatic printing. The tester's USB CTL connection and the result port are separate. A Linux USB-to-RS-232 adapter may appear as `/dev/ttyUSB0`. The com1 mapping and baud setting need confirmation.
2. Check the draft with `wirebench ctl preview LEARN.txt`. Confirm that pins, step order, labels, units and timing match the tester. Use a new trace name and start listening before starting the local test. For example, run the following with the matching file and verified serial device.

```sh
wirebench ctl capture /dev/ttyUSB0 LEARN.txt --trace bench-001.wb1
```

3. Start the approved LV test on the tester. The host opens the result port read-only, without CTL handshake or start commands. It waits up to 120 seconds for BEGIN and 180 more for the whole report. If a test is incomplete, check the saved trace, tester screen, event bindings and serial settings. A failed capture can leave a partial trace. Trace files include test details and may contain the tester serial number.
4. To check saved bytes offline, run `wirebench ctl decode bench-001.wb1 LEARN.txt`. Compare known values, an intentional out-of-tolerance pair, an open and a repeat run with the station's readings. A replay is marked `source: replay`. The receiver validates the content but cannot establish freshness, fixture identity or release approval. The run counter is local to one script session.

### Interpreting the JSON

| Exit | Meaning |
| --- | --- |
| 0 | Full capture, all component checks passed and the tester reported a good cable. |
| 1 | Invalid input, interrupted, incomplete, corrupt or inconsistent transfer. No usable result is returned. |
| 2 | Valid report with a failed cable. Inspect `componentFailures` and the individual rows. A different test may have failed even if all coils passed. |
| 3 | An instrument or measurement error. The report contains `diagnostics` with a null reading for the error. The whole batch is withheld from `measuredValues`. |

A successful transfer on either a passing or failing cable includes `measuredValues` rows with the numeric resistance as text, the physical pins, step, expected setting, tolerance, settle time, signal names and status. The receiver preserves actual resistance even for an INF check. The script's threshold is strictly above 680000 Ω in magnitude. Instrument faults are separate from failed tolerances. Missing pin labels fall back to physical names. Labels come from the local file. The transmitted tester serial number and wirelist signature, when available, are for comparison by the operator.

WB1 is a Wirebench-specific ASCII format. Each line contains a pipe-delimited payload followed by a pipe, decimal Fletcher-16 of the payload and CRLF. BEGIN includes a run number, tester serial and wirelist signature. ROW includes the run, step, source, sink, expectation, percent, seconds, measured ohms, verdict and reason. END includes the run, total and tester code (0 or -99). ABORT rejects the batch. The receiver checks each row against the LV definition and recalculates the verdict. A checksum detects accidental line corruption. There is no authentication or automatic retry.

## What to verify for cmpCoilRes

The [4200 Series user manual](https://cirris.com/download/4200-series-user-manual/) (§§12.3, 15.3, 26.2) directs standalone users to the [Cirris Lua scripting manual](https://cirris.com/download/cirris-1100-series-and-touch-1-scripting-manual/). That guide describes an earlier tester generation. Its component examples and low-level API (pp. 12, 25–28, 113–117) are the basis for this prototype. Firmware compatibility remains a bench question.

* Keep current selection, settling and voltage acquisition on the tester. Wirebench's component uses the actual current returned by LowLevelCmd(5) and divides signed volts by amperes. The CTL S_CU example only acknowledges a setting. Nominal current, Linux scheduling and an immediate RESI reading cannot establish equivalence.
* The standalone candidate `WBCOIL.CMP` preserves the five arguments, direction, per-attempt settle and inclusive percentage limits. It treats an absolute reading strictly above 680000 Ω as open. It uses the documented global abs and format functions, independent point tags and an explicit open flag.
* The range search changes the current setting. The prototype disconnects points before searching, uses the documented reset to restore defaults, and reports invalid current, failed routing, failed voltage reads and reset errors as failures. The simulator checks that a zero current reading is reported as an instrument fault even for an INF check. Never score the candidate's error sentinel independently of the error text.
* `wirebench ctl preview FILE` proposes CHECK COMPONENTS entries. Quoted point syntax is provisional. A real standalone .wir needs the correct adapter signatures, nets, settings, preferences and SCRIPT binding. An Easy-Wire import .txt contains different structures and a Windows script path. The preview deliberately omits the executable wirelist. The CLI has no upload command.
* Compare known shorts, finite references, opens and out-of-tolerance cases with the existing station, including orientation and all settling times. Check the raw voltage, calibrated current, elapsed time, pass/fail and reset behavior. Confirm that MVAL actually includes the custom measurements, their point IDs and reliable error information. Its documented type list ends at standard components. Compare any available custom data with the dedicated Lua result channel.

On a powered-off tester, the vendor documents USB mass storage under the volume “4200 SERIES”. Section 15.3 describes program files. The CTL guide (pp. 14 and 28) describes the hidden `~Cirris/Data/~memloc001.wir` slot naming. A read-only copy is useful if CTL cannot retrieve the complete wirelist.

## Standalone wirelist files

The [4200 Series manual](https://cirris.com/download/4200-series-user-manual/) §§15.3.1–15.3.2 shows numbered groups, continuation lines, components and labels. It explains how the tester uses the net list for continuity, isolation and HiPot checks. `wirebench wir FILE.wir --json` reads a local copy. Review `canEditNets`, `nets` and `netChanges` before saving a draft. Component tests and script calls stay separate from the net list.

Wirebench preserves the recorded signature fields. Its offline checks compare edited groups and labels after parsing the new file. They cannot establish that the tester accepts the signatures, that the adapter mapping is correct or that the resulting voltage groups are safe. Verify the wiring and protection settings with the approved test plan and intended tester. The included practice file uses fictional signatures and is for offline use only.

## High voltage

The [4200](https://cirris.com/4200-2/) is LV only. The [4250](https://cirris.com/product/4250/) supports dielectric withstand and insulation resistance up to 1500 V DC as standard, with 2000 V DC and 1000 V AC options. GETV reports scanner capability. The 2021 CTL examples predate some current options, so keep the raw reply.

The CTL matrix lists H_TE for an entire assembly and H_NE for a net on the 4250. CHTE distinguishes LV-only from combined and HV-only execution. The older S_HI switch command is listed for the 1000H+ only. None of these test or switch commands is exposed in Wirebench. There is no unrestricted command console.

Use `wirebench hipot FILE.txt` or open the file in the desktop app for [offline review and editing](https://github.com/willherr72/wirebench#edit-a-cirris-4250-dc-hipot-program). The parser accepts the 4250 DC J1/J2 wire-only profile. It checks repeated settings against the Standard Settings block, groups pins joined by explicit WIRE steps, and shows the wait-for-button and safety-switch fields. Use `--json` for the group members, pin labels, limits and flags. The `wireCount` field counts WIRE instructions. Several instructions can describe a single connected net, and the file cannot establish how many physical conductors or splices are present. These values come exclusively from the file. A cmpCoilRes pair matrix cannot establish safe HiPot nets or exclude components.

A settings edit changes only the selected `DW_VOLTAGE`, `DW_CURRENT`, `DW_DWELL`, `IR_VOLTAGE`, `IR_RESISTANCE` and `IR_TESTTIME` values and the corresponding cells in the DC Standard Settings profile. Other entries, including `DW_REALCURRENT`, soak and ramp settings, and safety preferences, remain as imported. The JSON `settings` object uses V, µA, ms and MΩ. Top-level display values retain the file's units. The standard DC ranges come from the [4200 Series User Manual](https://cirris.com/download/4200-series-user-manual/) §10.3.

Connection edits work on explicit J1-to-J2 instructions. The `wires` array lists the ordered pairs, and `nets` contains the connected groups after recomputing all paths. A second path can leave a group connected after a wire is removed. Compare `netChanges` and `changes` against the drawing. Review any `unusedLabels` before release. Labels are stored in `CUSTOM_LABELS` and leave the physical endpoints in WIRE steps intact. A name on an unconnected pin does not create a net.

These exports have been tested offline. Verify how the intended station imports and displays every edited value before release. A file can contain disabled wait-for-button or safety-switch flags. The editor preserves and displays them. It cannot verify the actual protection circuit, connected hardware or appropriate limits for a particular assembly.

Before considering a remote start, require an approved assembly-specific program, trained operators, isolation from energized points, and verification of start, guarding, interlock, abort and discharge behavior on the exact tester, firmware and fixture. The 4200 Series manual (§§1.4, 8, 15.3.3) describes per-program preferences and the external safety switch. Get manufacturer confirmation of remote-mode behavior. Follow [Cirris's safety guidance](https://cirris.com/ideas-for-improving-hipot-safety/). A successful GETV reply or software checkbox cannot establish that it is safe to energize a fixture.

## Offline tests

Run `bin/test -V` with Python 3 and Lua 5.1 installed. The tests exercise all three editors and read-only range handling, emulate serial devices, and compare recorded Lua results against synthetic checks. The fixture models resistance, nominal current levels and a simple voltage cap. It injects faults separately. It cannot test calibration, transients, settling, relay behavior, standalone script loading or real serial responses.
