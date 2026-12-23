# Wirebench for Cirris 4200 and 4250 cable testers

Wirebench is a native Linux editor for Cirris cable test programs. Edit low-voltage Learn exports for the Cirris 4200 and 4250, or edit wire connections, pin names and DC HiPot settings in a wire-only Cirris 4250 program. Copy names from an existing program or edit nets and labels in a standalone `.wir` file. The Qt desktop app runs offline on Omarchy without a Windows installation, Wine, a virtual machine or a connected tester.

![Wirebench showing a synthetic resistance matrix](example.png)

## Supported files

| Program | What Wirebench can do |
| --- | --- |
| J1/J2 HD-25 Learn text with `cmpCoilRes` steps | Edit pin names and per-pair values, generate step labels, review changes and export a copy |
| 4250 DC HiPot text with `WIRE` steps and one matching Standard Settings profile | Edit wire connections, name pins, review net changes, adjust six test settings and export a separate draft |
| Standalone 4200 Series `.wir` with numeric J1/J2 points | Experimental. Inspect the program text, edit numbered nets and pin labels, then save a separate `.wir` copy |
| Other Easy-Wire `.txt` exports, including mixed components | Use recognized name sections as a source for copying names. The electrical program remains unsupported for editing |

Wirebench is an independent project unaffiliated with Cirris. Hardware functions are experimental and have only been tested with simulations. See [tester control and compatibility](HARDWARE.md) before opening a port.

## Build and install

On Omarchy or Arch Linux, install the build and test dependencies and run the offline suite. CMake 3.21 or newer, C++17 and Qt 6 are required. Python 3 and Lua 5.1 enable the serial and coil simulations.

```sh
sudo pacman -S --needed git base-devel cmake qt6-base qt6-declarative qt6-svg dbus python lua51 shared-mime-info desktop-file-utils
git clone https://github.com/willherr72/wirebench.git
cd wirebench
bin/test -V
cmake --install build --prefix "$HOME/.local"
update-mime-database "$HOME/.local/share/mime"
update-desktop-database "$HOME/.local/share/applications"
```

Launch **Wirebench** from the app menu or run `build/wirebench` from the checkout. File dialogs use the desktop portal. The desktop entry registers Wirebench for Cirris `.wir` files. Ordinary text file associations stay unchanged. If `xdg-open` treats a wirelist as plain text, use `gio open tester.wir` or `wirebench open tester.wir`.

## Copy names from another program

1. Open the **destination** program and choose **Pin names** (Ctrl+L) → **Copy from file…**. Select a source `.txt` or `.wir`.
2. Check the proposed names against the fixture. Matching uses physical pin IDs such as `J1-001`, regardless of instruction order. The default fills blanks and keeps names already typed. Choose **Replace existing names** to replace matches. HiPot skips pins without wires unless you select **Include unconnected pins**.
3. If the source has both pin labels and `NETNAMES`, choose **Use NETNAMES** to use the net names. Each entry supplies a name for its listed pin only. For example, `RETURN, J1-001` sets the signal for J1-001. Wirebench never guesses which other pins should share it.
4. Choose **Use names** to return to your draft. Check or adjust it, then **Apply names**. One undo reverses the batch. **Review & export** saves a separate copy. Wiring, test limits and script bindings come from the destination.

The reader accepts Easy-Wire `CUSTOM_LABELS`, labels embedded in `cmpCoilRes` instructions, `NETNAMES`, standalone `LABELS`, or a plain text list with one `J1-001, GND` or `J1-001 = GND` per line. A blank source name never erases an existing label. Conflicting assignments and duplicate report names block the copy. Learn and HiPot targets use the normal `-P` and `-S` suffixes. Standalone targets keep the supplied name.

```sh
wirebench copy-names previous.txt learned.txt --json
wirebench copy-names previous.txt learned.txt --output named.txt
wirebench copy-names previous.txt hipot.txt --netnames --replace --include-unused --json
wirebench copy-names previous.txt tester.wir --output labeled.wir
```

Without `--output`, these commands only preview the changes. In JSON, `rows` shows each change, `kept` lists matched pins left alone, and `unmatched` lists pins excluded by the destination or the current options. Confirm the pin mapping before using a different fixture.

## Edit a low-voltage program

1. Open **Wirebench** from the app launcher and choose a Learn text file. **Try Learn example** uses synthetic data for practicing edits.
2. Click **Pin names**. Enter signal names such as `GND` on each connector or use **Copy from file…**. The editor adds `-P` for J1 and `-S` for J2 when absent. **Apply names** updates the component arguments and the ordered `CUSTOM_LABELS` block. Physical pins and test order stay the same.
3. **Fill blanks with PIN numbers** assigns neutral labels such as `PIN01-P`. Replace these with drawing names as needed. Blank pins can leave gaps in a downstream report. Each name must be unique on its side, including after normalizing THROUGH to THRU.
4. Pick a cell to edit its exact expected resistance in ohms, tolerance in percent and settle time in seconds. Use a decimal point without grouping separators or units. Press **Apply** or Enter. Selecting another pair also applies a valid pending edit. Reset or Escape cancels field edits. Undo reverses an applied edit.
5. **Review & export** shows changes from the opened file. Save to a new `.txt` filename. Existing files are protected. Reopen a saved copy to continue from it.

The grid shows `k` for kilohms. A dot means an explicit open check and a dash indicates a missing pair. A star next to a pin number marks a long name. Hover for details. The missing count covers the intersection of rows and columns actually present. Compare the pin selection against the drawing too.

The bundled experimental Lua component treats readings above 680000 Ω as open. An `INF` check uses that rule regardless of the tolerance field. The sample encodes a continuity check as 5 Ω with 100% tolerance. A nominal 0 Ω with a percentage tolerance only matches zero. Wirebench accepts numeric expectations from 0 through 680000 Ω, tolerances from 0 through 100% and nonnegative decimal settle times. These are editor checks. Confirm acceptable measurement times and limits at the station.

### Automatic cmpCoilRes step labels

Learn files use pin pairs such as `J1-001-J2-001` in the instruction's `LABEL` field. Applying a name change or editing a check replaces those placeholders across the matrix with Easy-Wire-style codes. For example, the first check in the bundled example becomes `cmpCoilRes(..63L2HA..)` after naming both ends `GND`. The codes follow further name, resistance, tolerance and settle-time edits in that draft. An unedited file exports byte for byte.

**Step label** shows the selected check's current label. Wirebench preserves six-character codes from an opened file, even if the calculated value differs. Choose **Regenerate** for the selected check or **Review & export → Regenerate all step labels** for the whole matrix. Review lists the label changes after the name and value changes. Undo reverses a batch in one step. **Export copy** writes the local text file for your usual import process.

The calculation is based on observed exports. It uses the exact five arguments, including signal names, quotes, spaces and decimal spelling. For example, `0.03` and `.03` can give different codes. A code alone cannot verify test limits. Wirebench leaves the component script directive, HiPot programs and standalone wirelist signatures alone.

## File compatibility

Cirris describes the [Easy-Wire export package](https://cirris.com/sharing-test-programs-using-easy-wire-export-import/). A program is a `.txt` file. Keep any required connector drawings (`.cgd`) or photographs (`.jpg`) alongside it for Easy-Wire import. Wirebench leaves these companion files untouched. Each program or name source can be up to 1 MiB.

The [example](tests/example.txt) contains synthetic data and a fictional component script path. Use it to try the editor. For station work, start from a compatible export from that station. Wirebench preserves the script directive and uniform LF or CRLF line endings. It never loads or executes the referenced script. The low-voltage editor requires the fixed template, including disabled HiPot settings and zero test voltages. Unknown directives, mixed instructions, duplicate pairs and incomplete files are rejected.

Check the script, pin names, limits and complete set of pairs against your approved program and drawing. Confirm edited programs on the intended station with known good and known faulty samples before release.

## Edit a Cirris 4250 DC HiPot program

Choose **Try HiPot example** to practice on [synthetic data](tests/hipot-example.txt), or **Open** a supported 4250 wire-only Learn text file. The example values are for testing the editor only. Use the approved test specification for your assembly when editing a real program.

![Wirebench displaying the synthetic Cirris 4250 DC HiPot example](hipot.png)

1. Choose **Edit wires** (Ctrl+E) to see individual WIRE instructions in test order. Select a step and change its J1 or J2 endpoint, then choose **Replace** to keep its position. **Add** appends a new step. **Remove** deletes the selected step. Each pair must be unique and at least one step must remain.
2. Review the previous and resulting nets, including any pins that become disconnected. **Apply wires** saves the group of edits as a single undoable change in memory. **Cancel** discards the group. A WIRE instruction joins two pins. A net includes all pins connected through those steps, so changing one step can join or split entire groups.
3. Choose **Pin names** (Ctrl+L) to edit labels for J1 and J2 pins 001–025. Names belong to the physical pins and stay in place when connections change. A blank field clears a name. The editor adds `-P` for J1 and `-S` for J2. **Fill blanks with PIN numbers** fills only connected pins. Review any labels left on disconnected pins.
4. Enter values in the units shown next to the fields. For example, an imported 1.00 kV appears as 1000 V. **Apply** records all six fields together as one undoable edit. **Reset** discards pending input.
5. Select **Review & export** or press Ctrl+S. Check the wiring against the drawing, the pin labels, and the old and new settings and use **Export copy** to write a new text file. Wirebench updates the header and Standard Settings together and rechecks the result. The input file stays intact.

The editor uses the standard DC ranges from the [Cirris 4200 Series User Manual](https://cirris.com/download/4200-series-user-manual/), sections 10.3.1 and 10.3.2. They describe the instrument's capabilities. Actual assembly limits, available hardware options and station acceptance need independent verification.

| Field | CLI option | Units and range |
| --- | --- | --- |
| Dielectric withstand voltage | `--dw-voltage` | 50–1500 V |
| Maximum leakage current | `--dw-current` | 100–1500 µA |
| Dielectric withstand dwell | `--dw-dwell` | 10–120000 ms |
| Insulation resistance voltage | `--ir-voltage` | 50–1500 V |
| Minimum insulation resistance | `--ir-resistance` | 5–1000 MΩ |
| Insulation resistance dwell | `--ir-time` | 2–120000 ms |

The command line previews changes by default. Add `--output` to save a local copy. These commands exercise the synthetic example.

```sh
wirebench hipot tests/hipot-example.txt --json
wirebench hipot tests/hipot-example.txt --ir-time 12
wirebench hipot tests/hipot-example.txt --ir-time 12 --output example-draft.txt
wirebench hipot tests/hipot-example.txt \
  --replace-wire J1-002,J2-001,J1-002,J2-002 \
  --add-wire J1-003,J2-003 --remove-wire J1-025,J2-025 \
  --name J1-001=GND --name J2-001=GND --output wiring-draft.txt
```

Repeat the wire options in the desired order. `--replace-wire` takes the original J1,J2 pair followed by its replacement J1,J2 pair. Use `--name J1-002=` to clear a name. Check `wires`, `nets`, `netChanges`, `labels` and `unusedLabels` in the JSON preview before exporting.

Wirebench preserves the wire and shorts limits, start behavior and safety-switch flags. New WIRE instructions use the program's existing wire limit. It keeps recognized profiles outside the standard ranges read-only and rejects inconsistent settings. It cannot turn a coil matrix into a HiPot wirelist, upload a program, start HiPot or verify physical protections. See [high voltage](HARDWARE.md#high-voltage) before using an exported draft.

## Standalone testers

### Edit standalone .wir programs

Choose **Try .wir example** to practice offline with [a fictional wirelist](tests/standalone-example.wir). It includes a three-point net, a same-connector loop and a resistor. The example uses fictional signatures and must stay off the tester. For station work, open a copy of a real tester file.

Wirebench shows numbered nets beside the program text. **Pin names** (Ctrl+L) edits labels for numeric J1/J2 points found in the opened nets, components or labels. Use unique labels with 1–30 ASCII letters, digits, underscores or hyphens. Avoid leading digits and default pin addresses. Labels stay with the physical points when the wiring changes.

1. Choose **Edit nets** (Ctrl+E). Each line starts with a positive net number followed by all points in that group. A row such as `3 J1-003 J2-003 J2-004` represents one three-point net.
2. Change the points on a line, insert a numbered line to add a net, or delete a line to remove one. Use the listed physical points. Keep the numbers in ascending order, at least two distinct points per net and at least one net. Each point can appear in only one net. Make both sides of a swap in the same draft.
3. Review the old and new groups, choose **Apply nets**, then **Review & export**. Export preserves the adapter entries, signature fields, untouched nets, components, settings, preferences, reports and line endings. It writes a new `.wir` copy. Changes to the grouping can affect continuity, isolation and HiPot testing even when the voltage and other settings stay the same.

Wirebench recognizes the parenthesized program format with adapter entries, a `WIRE LIST SIGNATURE:` line and optional final `LABELS` section in the [4200 Series manual](https://cirris.com/download/4200-series-user-manual/) §§15.3.1–15.3.2. It recognizes net continuation lines before `CHECK COMPONENTS`. A component or Lua measurement never creates a net. If the net section is absent or ambiguous, supported files still allow label edits. Other formats may be rejected.

The CLI returns `canEditNets`, `nets` and `netChanges` in JSON. Each `--set-net` supplies the entire group for one number. `--remove-net` removes a group. Options can be combined, and the final groups are checked together. Omit `--output` to preview.

```sh
wirebench wir tests/standalone-example.wir --json
wirebench wir tests/standalone-example.wir --set-net 1=J1-001,J2-002 --set-net 2=J1-002,J2-001
wirebench wir tests/standalone-example.wir --remove-net 4 --name J1-001=POWER --output practice.wir
```

**Experimental.** Wirebench preserves existing signature fields without calculating new signatures. It does not convert between program formats, change standalone component values or safety settings, or upload the program. Firmware acceptance remains unverified. Check the exported nets against the approved drawing and verify the program and protection settings on the intended tester before use.

### Tester communication

Run `wirebench ctl ports` for passive serial discovery. Use `wirebench ctl preview tests/example.txt` for a local draft of the standalone component calls. The preview is review data, with no executable wirelist or transfer to a tester.

The prototype supports identification, capability and data queries, and an explicit low-voltage spot check. It has been exercised with simulated devices only. The GUI remains offline. Program upload, test execution and result submission are outside this prototype.

The [standalone Lua receiver](HARDWARE.md#individual-cmpcoilres-readings) pairs WBCOIL.CMP with WBREAD.LUA to preserve each individual reading on a dedicated serial connection. `wirebench ctl capture PORT LEARN.txt --trace NEW.wb1` listens for one test. `wirebench ctl decode TRACE.wb1 LEARN.txt` replays saved data offline. Port assignments, standalone script compatibility and the physical test still require bench verification.

## Keyboard

| Shortcut | Action |
| --- | --- |
| Ctrl+O | Open a file |
| Ctrl+L | Name pins |
| Ctrl+E | Edit HiPot wires or standalone .wir nets |
| Arrows | Move between checks with the grid focused |
| Enter | Edit or apply a check |
| Esc | Cancel field edits or close a dialog |
| Ctrl+Z / Ctrl+Shift+Z | Undo / redo |
| Ctrl+S | Review and export a copy |
| F1 or Ctrl+? | Show help |
| Ctrl+Q or Ctrl+W | Close |

## Command line

```sh
wirebench open tests/example.txt
wirebench check tests/example.txt --json
wirebench export tests/example.txt example-edited.txt \
  --name J1-001=GND --name J2-001=GND \
  --pair J1-001,J2-002,330,10,0.06 --json
wirebench export example-edited.txt recalculated.txt --regenerate-labels
```

Use `--regenerate-labels` to explicitly recalculate every step label after the requested edits. The low-voltage JSON output includes `stepLabel` and `generatedLabel` per pair, the count `differentLabels`, and a separate `labelChanges` list. `edited` counts only changes to measurement values.

The pair fields are J1 pin, J2 pin, expected ohms or INF, percent, and seconds. Repeat the options as needed. Use `--name J1-001=` to clear a label. The sample values illustrate the syntax only. The check and export commands need no display. Errors go to standard error with exit status 1. The optional `wirebench skill install` command installs local agent instructions.

## License

[MIT](LICENSE). The desktop shell follows the Omarchy app template and adapts the [Omacut file picker](https://github.com/omacom/omacut).
