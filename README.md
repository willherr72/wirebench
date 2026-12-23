# Wirebench for Cirris 4200 and 4250 cable testers

Wirebench is a native Linux editor for Cirris cable test programs. Edit low-voltage Learn exports for the Cirris 4200 and 4250, or adjust DC HiPot settings in a wire-only Cirris 4250 program. The Qt desktop app runs offline on Omarchy without a Windows installation, Wine, a virtual machine or a connected tester.

![Wirebench showing a synthetic resistance matrix](example.png)

## Supported files

| Program | What Wirebench can do |
| --- | --- |
| J1/J2 HD-25 Learn text with `cmpCoilRes` steps | Edit pin names and per-pair values, review changes and export a copy |
| 4250 DC HiPot text with `WIRE` steps and one matching Standard Settings profile | Review nets, edit six test settings and export a separate draft |
| Other templates, including mixed components, AC HiPot and standalone `.wir` files | Unsupported in the editor |

Wirebench is an independent project unaffiliated with Cirris. Hardware functions are experimental and have only been tested with simulations. See [tester control and compatibility](HARDWARE.md) before opening a port.

## Build and install

On Omarchy or Arch Linux, install the build and test dependencies and run the offline suite. CMake 3.21 or newer, C++17 and Qt 6 are required. Python 3 and Lua 5.1 enable the serial and coil simulations.

```sh
sudo pacman -S --needed git base-devel cmake qt6-base qt6-declarative qt6-svg dbus python lua51
git clone https://github.com/willherr72/wirebench.git
cd wirebench
bin/test -V
cmake --install build --prefix "$HOME/.local"
```

Launch **Wirebench** from the app menu or run `build/wirebench` from the checkout. File dialogs use the desktop portal.

## Edit a low-voltage program

1. Open **Wirebench** from the app launcher and choose a Learn text file. **Try example** uses synthetic data for practicing edits.
2. Click **Pin names**. Enter signal names such as `GND` on each connector. The editor adds `-P` for J1 and `-S` for J2 when absent. It updates all occurrences of the point in the component arguments and writes the ordered `CUSTOM_LABELS` block. It preserves physical pins and step identifiers.
3. **Fill blanks with PIN numbers** assigns neutral labels such as `PIN01-P`. Replace these with drawing names as needed. Blank pins can leave gaps in a downstream report. Each name must be unique on its side, including after normalizing THROUGH to THRU.
4. Pick a cell to edit its exact expected resistance in ohms, tolerance in percent and settle time in seconds. Use a decimal point without grouping separators or units. Press **Apply** or Enter. Selecting another pair also applies a valid pending edit. Reset or Escape cancels field edits. Undo reverses an applied edit.
5. **Review & export** shows changes from the opened file. Save to a new `.txt` filename. Existing files are protected. Reopen a saved copy to continue from it.

The grid shows `k` for kilohms. A dot means an explicit open check and a dash indicates a missing pair. A star next to a pin number marks a long name. Hover for details. The missing count covers the intersection of rows and columns actually present. Compare the pin selection against the drawing too.

The bundled experimental Lua component treats readings above 680000 Ω as open. An `INF` check uses that rule regardless of the tolerance field. The sample encodes a continuity check as 5 Ω with 100% tolerance. A nominal 0 Ω with a percentage tolerance only matches zero. Wirebench accepts numeric expectations from 0 through 680000 Ω, tolerances from 0 through 100% and nonnegative decimal settle times. These are editor checks. Confirm acceptable measurement times and limits at the station.

## File compatibility

The [example](tests/example.txt) contains synthetic data and a fictional component script path. Use it to try the editor. For station work, start from a compatible export from that station. Wirebench preserves the script directive and uniform LF or CRLF line endings. It never loads or executes the referenced script. The low-voltage editor requires the fixed template, including disabled HiPot settings and zero test voltages. Unknown directives, mixed instructions, duplicate pairs and incomplete files are rejected.

Check the script, pin names, limits and complete set of pairs against your approved program and drawing. Confirm edited programs on the intended station with known good and known faulty samples before release.

## Edit a Cirris 4250 DC HiPot program

Choose **Try HiPot example** to practice on [synthetic data](tests/hipot-example.txt), or **Open** a supported 4250 wire-only Learn text file. The example values are for testing the editor only. Use the approved test specification for your assembly when editing a real program.

![Wirebench displaying the synthetic Cirris 4250 DC HiPot example](hipot.png)

1. Review the connected pins and the wait-for-button and safety-switch values recorded in the file.
2. Enter values in the units shown next to the fields. For example, an imported 1.00 kV appears as 1000 V. **Apply** records all six fields together as one undoable edit. **Reset** discards pending input.
3. Select **Review & export** or press Ctrl+S. Check the old and new values and use **Export copy** to write a new text file. Wirebench updates the header and Standard Settings together and rechecks the result. The input file stays intact.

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
```

Wirebench preserves the WIRE instructions, labels, wire and shorts limits, start behavior and safety-switch flags. It keeps recognized profiles outside the standard ranges read-only and rejects inconsistent settings. It cannot turn a coil matrix into a HiPot wirelist, upload a program, start HiPot or verify physical protections. See [high voltage](HARDWARE.md#high-voltage) before using an exported draft.

## Standalone testers

Run `wirebench ctl ports` for passive serial discovery. Use `wirebench ctl preview tests/example.txt` for a local draft of the standalone component calls. The preview is review data, with no executable wirelist or transfer to a tester.

The prototype supports identification, capability and data queries, and an explicit low-voltage spot check. It has been exercised with simulated devices only. The GUI remains offline. Program upload, test execution and result submission are outside this prototype.

The [standalone Lua receiver](HARDWARE.md#individual-cmpcoilres-readings) pairs WBCOIL.CMP with WBREAD.LUA to preserve each individual reading on a dedicated serial connection. `wirebench ctl capture PORT LEARN.txt --trace NEW.wb1` listens for one test. `wirebench ctl decode TRACE.wb1 LEARN.txt` replays saved data offline. Port assignments, standalone script compatibility and the physical test still require bench verification.

## Keyboard

| Shortcut | Action |
| --- | --- |
| Ctrl+O | Open a file |
| Ctrl+L | Name pins |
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
```

The pair fields are J1 pin, J2 pin, expected ohms or INF, percent, and seconds. Repeat the options as needed. Use `--name J1-001=` to clear a label. The sample values illustrate the syntax only. The check and export commands need no display. Errors go to standard error with exit status 1. The optional `wirebench skill install` command installs local agent instructions.

## License

[MIT](LICENSE). The desktop shell follows the Omarchy app template and adapts the [Omacut file picker](https://github.com/omacom/omacut).
