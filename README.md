# Wirebench for Cirris 4200 and 4250 cable testers

Wirebench is a native Linux editor for Cirris cable test programs. Build a low-voltage resistance program from a blank grid, extend a Learn export for the Cirris 4200 or 4250, or edit wire connections, pin names and DC HiPot settings in a wire-only Cirris 4250 program. Copy names from an existing program or edit nets and labels in a standalone `.wir` file. The Qt desktop app runs offline on Omarchy without a Windows installation, Wine, a virtual machine or a connected tester.

![Wirebench showing a synthetic resistance matrix](example.png)

## Supported files

| Program | What Wirebench can do |
| --- | --- |
| J1/J2 HD-25 text with `cmpCoilRes` steps | Start blank or open a Learn file, add pins and measurements, edit names and values, generate step labels, compare programs and export a copy |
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

## Start a blank program

1. Choose **New resistance program** or press **Ctrl+N**. Set J1 pins and J2 sockets independently. Each side accepts positions 1–25, including ranges or lists such as `1-12, 25`.
2. Press **Enter** to create the blank grid. It starts with zero instructions. You can name the pins, apply a saved template, then click any dash to add one measurement. A dash is unmeasured. Only an explicit `INF` creates an open check.
3. Drag across the cells to measure, choose **Fill empty cells** for the whole grid, or use **Add checks…** for ranges and matching positions. Enter the expected resistance, tolerance and settle time from the intended specification. Review the proposed pairs before adding them.
4. Use **Review & export** to write a standard `.txt` copy. The file must have at least one measurement. The file format derives its positions from the instructions, so unused positions disappear on reopening. Wirebench flags them and prevents export if any has a name that would be lost.

**Station setup** comes from the open low-voltage program when you choose **New**. Its script directive and line endings are retained. Its measurements, step labels and pin names are cleared. Starting from the home screen, HiPot or a wirelist uses the built-in offline example with a fictional component script. For an example-based draft, **Review & export → Use station setup…** copies the setup from a compatible low-voltage station export and leaves your measurements and names intact. You can undo this change. Verify the component and finished program at the station before use.

## Add pins, sockets and measurements

Choose **Add checks…** (Ctrl+E) in a resistance program. New checks append in J1 then J2 order and receive calculated step labels. Existing instructions keep their order, values and labels. Ctrl+Z reverses one batch.

| Pattern | What it adds |
| --- | --- |
| **Extend grid** | Every intersection involving a new pin or socket. Enter `13-15` on both sides of a 12 × 12 grid to add 81 checks and reach 15 × 15. Leave one side blank to extend only the other. Gaps in the old grid stay empty. |
| **All pairs** | Every missing combination of the listed positions. Enter `13` and `15` to add just J1-013 → J2-015. |
| **Same number** | Only matching positions. For `13-15`, this adds up to three checks, 13 → 13, 14 → 14 and 15 → 15. |

Each batch uses one set of values. To reuse a measurement, select it in the matrix before opening **Add checks…**, then click **Use … values**. Check the limits and press Enter to add the batch. Switching patterns keeps the ranges you typed for each pattern while the dialog is open. Existing measurements are skipped.

## Compare two programs

Open the program you are working on, apply or reset any pending field edits, then choose **Compare…** (Ctrl+D) and select a reference of the same type. The reference is on the left and the current draft is on the right, including applied edits you have yet to export. Comparing leaves both files and the undo history untouched.

- **Learn** matches physical J1/J2 pairs, even if instructions moved. Check values include exact decimal spelling. Pin names, step labels and the first change in relative order appear separately.
- **HiPot** shows added and removed WIRE connections, changes to the six DC settings, wire, shorts and component resistance limits, start and safety switch flags, and pin names.
- **Standalone** compares readable numbered nets and pin names. If either net section is unreadable, comparison covers names only. Review components, signatures and other settings separately.

**Identical files** means the bytes match. **Files differ** can also mean changes outside the displayed fields, such as formatting. A dash marks an absent item or name.

## Save and reuse pin templates

Choose **Pin names** (Ctrl+L) → **Templates…**. Give the current names a title and choose **Save template**. This saves the names as shown in the dialog, including pending edits, with the usual connector suffixes for text programs. It leaves the open program unchanged.

In the next program, choose **Templates…** → **Preview**, check the physical pin matches, then press Enter to apply the names. **Edit first** brings them back to the naming dialog for adjustments. The default fills blanks. **Replace existing names** also changes named pins. A template carries no wiring, limits, step labels or scripts.

Templates are plain text pin lists in `$XDG_DATA_HOME/wirebench/pin-templates/` (normally `~/.local/share/wirebench/pin-templates/`). They also work with **Copy from file…** and `wirebench copy-names`. Each save needs a new title. **Remove** asks for confirmation before deleting the local list.

## Copy names from another program

1. Open the **destination** program and choose **Pin names** (Ctrl+L) → **Copy from file…**. Select a source `.txt` or `.wir`.
2. Check the proposed names against the fixture. Matching uses physical pin IDs such as `J1-001`, regardless of instruction order. The default fills blanks and keeps names already typed. Choose **Replace existing names** to replace matches. HiPot skips pins without wires unless you select **Include unconnected pins**.
3. If the source has both pin labels and `NETNAMES`, choose **Use NETNAMES** to use the net names. Each entry supplies a name for its listed pin only. For example, `RETURN, J1-001` sets the signal for J1-001. Wirebench never guesses which other pins should share it.
4. Press Enter or choose **Apply names** to apply the preview and any pending names together. Choose **Edit first** to adjust them before applying. One undo reverses the batch. **Review & export** saves a separate copy. Wiring, test limits and script bindings come from the destination.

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
2. Click a row or column heading to name that pin, or choose **Pin names**. Type signal names such as `GND`, use Tab and Shift+Tab to move, and press Enter to apply all names. The editor adds `-P` for J1 and `-S` for J2 when absent. Applying names updates the component arguments and the ordered `CUSTOM_LABELS` block. Physical pins and test order stay the same.
3. **Fill blanks with PIN numbers** assigns neutral labels such as `PIN01-P` to measured pins, or to all positions in a completely blank grid. Replace these with drawing names as needed. Blank pins can leave gaps in a downstream report. Each name must be unique on its side, including after normalizing THROUGH to THRU.
4. Pick a cell to edit its exact expected resistance in ohms, tolerance in percent and settle time in seconds. Use a decimal point without grouping separators or units. Press **Apply** or Enter. Selecting another pair also applies a valid pending edit. Reset or Escape cancels field edits. Undo reverses an applied edit.
5. **Review & export** shows changes from the opened file. Save to a new `.txt` filename. Existing files are protected. Reopen a saved copy to continue from it.

The grid shows `k` for kilohms. A dot means an explicit open check and a dash indicates a missing pair. A star next to a pin number marks a long name. Hover for details. The missing count covers the intersection of rows and columns actually present. Compare the pin selection against the drawing too.

The bundled experimental Lua component treats readings above 680000 Ω as open. An `INF` check uses that rule regardless of the tolerance field. The sample encodes a continuity check as 5 Ω with 100% tolerance. A nominal 0 Ω with a percentage tolerance only matches zero. Wirebench accepts numeric expectations from 0 through 680000 Ω, tolerances from 0 through 100% and nonnegative decimal settle times. These are editor checks. Confirm acceptable measurement times and limits at the station.

### Bulk edit a resistance matrix

1. Drag a rectangle directly on the grid, or press Ctrl+B and click cells, headers or the Ω corner. Shift-click a second corner to extend the selection. Click cells to add or remove them individually. **Empty** selects every dash, **Existing** selects recorded checks, and **All** includes both. The measurement-type buttons also replace the selection. Press Enter from the grid to start typing if you selected only existing checks.
2. For an empty cell, supply all three values. Type the resistance, tolerance and settle time, pressing Enter after each. Use `INF` for an open. **Use … values** copies the previously selected pair’s settings into the fields for review. When editing existing checks alone, leave any field blank to keep each check’s value.
3. **A mixed selection fills only the gaps by default.** Outlined existing checks keep their values. Tick **Also edit existing checks** to change them too. Changing the selection resets that choice.
4. Press Enter to preview the batch. Check the new and changed measurements and the **Step labels** tab. New checks get calculated codes. Changing an existing value generates codes for Learn placeholders throughout the matrix. Imported codes remain fixed.
5. Press Enter again to apply, or Esc to revise the selection. Ctrl+Z undoes the whole batch. **Review & export** uses the same standard file export as a single edit.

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

1. Double-click a net or select it and press Enter to jump to its first WIRE instruction. **Edit wires** (Ctrl+E) also opens the steps in test order. Select a step and change its J1 or J2 endpoint, then choose **Replace** to keep its position. **Add** appends a new step. **Remove** deletes the selected step. Each pair must be unique and at least one step must remain.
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

1. Click a net to jump to its line or choose **Edit nets** (Ctrl+E). Each line starts with a positive net number followed by all points in that group. A row such as `3 J1-003 J2-003 J2-004` represents one three-point net.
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
| Ctrl+N | Create a blank low-voltage resistance program |
| Ctrl+D | Compare the current draft with another program |
| Ctrl+B | Start a bulk edit in the resistance matrix |
| Ctrl+click / Shift+click | Add or remove a cell / extend a rectangular selection |
| Ctrl+A | Select all cells when the matrix has focus, or all text in a field |
| Ctrl+L | Name pins |
| Ctrl+E | Add measurements, edit HiPot wires or edit standalone .wir nets |
| Arrows | Move between checks with the grid focused |
| Enter / keypad Enter | Edit a check or apply a valid dialog. In bulk edit, preview first and press again to apply |
| Tab / Shift+Tab | Move to the next or previous field |
| Ctrl+Enter | Apply standalone net changes. Enter inserts a line break here |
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
wirebench compare tests/example.txt example-edited.txt --json
```

The following examples use fictional measurements. `new` accepts an optional `--setup INPUT` immediately after the output name to reuse a compatible station program's setup. Omit it for an offline example. Both `new` and `export` accept the addition options below. Each range argument takes a single position or inclusive range. A blank side in `--extend` leaves that side unchanged.

```sh
wirebench new first.txt --matching 1-12,5,100,0.03 --add-grid 1-12,1-12,INF,20,0.06
wirebench export first.txt expanded.txt --extend 13-15,13-15,120,5,0.02
wirebench export expanded.txt extra.txt --add-pair J1-025,J2-013,250,10,0.05
wirebench compare first.txt expanded.txt --json
```

Use `--pair` for an existing check and `--add-pair` for a missing one. A request with no new checks fails. The JSON report includes `added`, `exampleSetup` and `componentScript`.

Comparison accepts the reference first and the current program second. The JSON report has `identical`, `scope`, and four lists of changes named `values`, `names`, `codes` and `other`. Each row contains `field`, `before` and `after`. A successful comparison exits with status 0 even when the programs differ.

Use `--regenerate-labels` to explicitly recalculate every step label after the requested edits. The low-voltage JSON output includes `stepLabel` and `generatedLabel` per pair, the count `differentLabels`, and a separate `labelChanges` list. `edited` counts new measurements and changes to existing measurement values.

The pair fields are J1 pin, J2 pin, expected ohms or INF, percent, and seconds. Repeat the options as needed. Use `--name J1-001=` to clear a label. The sample values illustrate the syntax only. The check and export commands need no display. Errors go to standard error with exit status 1. The optional `wirebench skill install` command installs local agent instructions.

## License

[MIT](LICENSE). The desktop shell follows the Omarchy app template and adapts the [Omacut file picker](https://github.com/omacom/omacut).
