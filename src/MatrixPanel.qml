import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Panel {
    id: panel
    objectName: "matrixPanel"
    enterButton: confirm
    property var ranges: ({})
    width: Math.min(win.width - 48, 740)
    height: Math.min(win.height - 48, creating ? (win.compact ? 366 : 400) : 656)
    property string pattern: "blank"
    readonly property bool creating: pattern === "blank"
    readonly property bool extending: pattern === "extend"
    readonly property bool matching: pattern === "matching"
    readonly property var options: ({
        mode: pattern, rows: pins.text, columns: sockets.text,
        expected: expectedValue.text, tolerance: toleranceValue.text, settle: settleValue.text
    })
    readonly property var plan: visible ? backend.previewMatrix(options) : ({})
    readonly property var ids: plan.ids || []
    readonly property bool demo: !win.loaded || !!win.doc.exampleSetup
    signal added(int index)

    function numbers(axis) {
        const spans = []
        for (let i = 0; i < axis.length; ++i) {
            const first = Number(axis[i].slice(-3))
            let last = first
            while (i + 1 < axis.length && Number(axis[i + 1].slice(-3)) === last + 1) {
                ++i
                ++last
            }
            spans.push(first === last ? String(first) : first + "-" + last)
        }
        return spans.join(", ")
    }
    function selectPattern(mode) {
        if (pattern === mode) return
        ranges[pattern] = [pins.text, sockets.text]
        if (ranges[mode]) {
            pins.text = ranges[mode][0]
            sockets.text = ranges[mode][1]
        } else if (mode === "extend") {
            pins.text = sockets.text = ""
        } else if (mode === "pairs") {
            if (!pins.text) pins.text = numbers(win.rows)
            if (!sockets.text) sockets.text = numbers(win.cols)
        } else if (mode === "matching" && !pins.text) {
            pins.text = sockets.text || numbers(win.rows)
        }
        pattern = mode
        pins.forceActiveFocus()
    }
    function start(blank, row, column) {
        backend.clearMessage()
        ranges = {}
        const cell = row >= 0 && column >= 0
        pattern = blank ? "blank" : cell || win.doc.missing ? "pairs" : "extend"
        pins.text = blank ? "1-12" : cell ? numbers([win.rows[row]]) : extending ? "" : numbers(win.rows)
        sockets.text = blank ? "1-12" : cell ? numbers([win.cols[column]]) : extending ? "" : numbers(win.cols)
        expectedValue.text = toleranceValue.text = settleValue.text = ""
        open()
        if (cell) expectedValue.forceActiveFocus()
        else pins.forceActiveFocus()
    }
    function acceptField(next) {
        if (confirm.enabled) commit()
        else if (next) next.forceActiveFocus()
    }
    function commit() {
        const first = win.pairs.length
        if (!confirm.enabled || !backend.applyMatrix(options)) return
        close()
        if (!creating) added(first)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: win.compact ? 9 : 13
        RowLayout {
            Heading {
                Layout.fillWidth: true
                text: panel.creating ? qsTr("New resistance program") : qsTr("Add measurements")
            }
            Tag {
                color: win.teal
                text: panel.plan.rowCount ? qsTr("%1 pins  ×  %2 sockets").arg(panel.plan.rowCount).arg(panel.plan.columnCount) : "HD-25"
            }
        }
        RowLayout {
            visible: !panel.creating
            Layout.fillWidth: true
            spacing: 8
            Repeater {
                model: [{key: "extend", title: qsTr("Extend grid")},
                        {key: "pairs", title: qsTr("All pairs")},
                        {key: "matching", title: qsTr("Same number")}]
                delegate: ActionBtn {
                    required property var modelData
                    objectName: "pattern-" + modelData.key
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    primary: panel.pattern === modelData.key
                    text: modelData.title
                    onClicked: panel.selectPattern(modelData.key)
                }
            }
        }
        Hint {
            text: panel.creating ? qsTr("Create a blank HD-25 grid for cmpCoilRes. A blank cell has no measurement.")
                : panel.extending ? qsTr("Enter the new positions on either side or both. Each new position is checked against the entire opposite side.")
                : panel.matching ? qsTr("Add one check per number, such as J1-013 to J2-013. Existing checks are skipped.")
                : qsTr("Check every listed pin against every listed socket. Enter one number on each side for a single check.")
        }
        GridLayout {
            columns: panel.matching ? 1 : 2
            columnSpacing: 14
            Layout.fillWidth: true
            Txt {text: panel.matching ? qsTr("J1 and J2 positions") : panel.extending ? qsTr("New J1 pins") : qsTr("J1 pins")}
            Txt {visible: !panel.matching; text: panel.extending ? qsTr("New J2 sockets") : qsTr("J2 sockets")}
            Field {
                id: pins
                objectName: "matrixPins"
                Layout.fillWidth: true; Layout.preferredWidth: 1
                placeholderText: activeFocus || text ? "" : panel.extending ? "13-15" : "1-12, 25"
                maximumLength: 256
                onAccepted: panel.acceptField(panel.matching ? expectedValue : sockets)
            }
            Field {
                id: sockets
                objectName: "matrixSockets"
                visible: !panel.matching
                Layout.fillWidth: true; Layout.preferredWidth: 1
                placeholderText: activeFocus || text ? "" : panel.extending ? "13-15" : "1-12, 25"
                maximumLength: 256
                onAccepted: panel.acceptField(panel.creating ? pins : expectedValue)
            }
        }
        Hint {text: qsTr("Positions 1–25   /   Use a number, range or list such as 1-12, 25.")}
        Rule {}
        ColumnLayout {
            visible: panel.creating
            Layout.fillWidth: true
            spacing: 9
            Tag {text: qsTr("COMPONENT SETUP")}
            Hint {
                color: panel.demo ? win.warning : win.teal
                text: panel.demo ? qsTr("Offline example script. In Review & export, copy the setup from a station file before tester use.")
                                 : qsTr("Keep the script and line endings from %1. Start with no names or measurements.").arg(win.doc.file || "")
            }
            Txt {
                visible: !panel.demo
                Layout.fillWidth: true
                text: win.doc.componentScript || ""
                font.family: "monospace"
                elide: Text.ElideMiddle
            }
        }
        Item {visible: panel.creating; Layout.fillHeight: true}
        GridLayout {
            visible: !panel.creating
            Layout.fillWidth: true
            columns: 3
            columnSpacing: 14
            Txt {text: qsTr("Expected resistance (Ω)")}
            Txt {text: qsTr("Tolerance (%)")}
            Txt {text: qsTr("Settle (s)")}
            Field {
                id: expectedValue
                objectName: "newExpected"
                Layout.fillWidth: true; Layout.preferredWidth: 1
                placeholderText: activeFocus || text ? "" : qsTr("Ohms or INF")
                onAccepted: panel.acceptField(toleranceValue)
            }
            Field {
                id: toleranceValue
                objectName: "newTolerance"
                Layout.fillWidth: true; Layout.preferredWidth: 1
                placeholderText: activeFocus || text ? "" : "0–100"
                onAccepted: panel.acceptField(settleValue)
            }
            Field {
                id: settleValue
                objectName: "newSettle"
                Layout.fillWidth: true; Layout.preferredWidth: 1
                placeholderText: activeFocus || text ? "" : "≥ 0"
                onAccepted: panel.acceptField(null)
            }
        }
        RowLayout {
            visible: !panel.creating
            ActionBtn {
                objectName: "useSelectedValues"
                visible: win.hasChecks
                horizontalPadding: 8
                text: qsTr("Use %1 → %2 values").arg(win.pair.from || "").arg(win.pair.to || "")
                onClicked: {
                    expectedValue.text = win.pair.expected
                    toleranceValue.text = win.pair.tolerance
                    settleValue.text = win.pair.settle
                    expectedValue.forceActiveFocus()
                }
            }
            Tag {
                Layout.fillWidth: true
                color: win.teal
                text: qsTr("%1 new checks").arg(panel.ids.length)
            }
            Tag {text: panel.extending ? qsTr("%1 existing checks kept").arg(win.pairs.length)
                                       : qsTr("%1 existing checks skipped").arg(panel.plan.skipped || 0)}
        }
        ListView {
            id: preview
            objectName: "matrixPreview"
            visible: !panel.creating
            Layout.fillHeight: true
            Layout.fillWidth: true
            clip: true
            model: panel.ids
            onModelChanged: positionViewAtBeginning()
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                id: row
                required property int index
                required property string modelData
                width: preview.width - 12
                height: 32
                color: index % 2 ? Qt.alpha(win.fg, 0.04) : "transparent"
                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 4
                    Txt {font.family: "monospace"; text: row.modelData.replace("-J2", " → J2")}
                    Txt {
                        Layout.fillWidth: true
                        color: win.muted
                        text: [win.labels[row.modelData.slice(0, 6)], win.labels[row.modelData.slice(-6)]].join("  ")
                    }
                    Txt {
                        Layout.maximumWidth: preview.width * 0.55
                        font.family: "monospace"
                        color: win.teal
                        text: panel.plan.description || "—"
                    }
                }
            }
        }
        Rule {visible: !panel.creating}
        RowLayout {
            Layout.fillWidth: true
            Hint {
                color: panel.plan.error || backend.message ? win.warning : win.muted
                text: panel.plan.error || backend.message || (panel.creating ? qsTr("Name pins and add checks in the editor.")
                                                                           : qsTr("Existing measurements stay unchanged. Undo removes this batch."))
            }
            ActionBtn {text: qsTr("Cancel"); onClicked: panel.close()}
            ActionBtn {
                id: confirm
                objectName: "confirmMatrix"
                primary: true
                text: panel.creating ? qsTr("Create blank grid") : panel.ids.length === 1 ? qsTr("Add check")
                    : panel.ids.length ? qsTr("Add %1 checks").arg(panel.ids.length) : qsTr("Add measurements")
                enabled: panel.visible && !panel.plan.error
                onClicked: panel.commit()
            }
        }
    }
}
