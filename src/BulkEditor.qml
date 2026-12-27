import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: editor
    objectName: "bulkEditor"
    spacing: win.compact ? 4 : 10
    property bool active: false
    // A dash has no instruction index. Keep the selection and its anchor
    // independent of instruction order and resolve indices only for edits.
    property var cells: []
    property point anchor: Qt.point(-1, -1)
    readonly property var selected: new Set(cells)
    readonly property var empty: cells.filter(key => win.doc.ids?.[key] === undefined)
    readonly property var indices: cells.filter(key => win.doc.ids?.[key] !== undefined).map(key => win.doc.ids[key])
    readonly property bool mixed: empty.length > 0 && indices.length > 0
    readonly property bool keepExisting: mixed && !overwrite.checked
    readonly property var targets: keepExisting ? [] : indices
    readonly property var fields: {
        const values = {}
        if (ohms.text.trim()) values.expected = ohms.text.trim()
        if (percent.text.trim()) values.tolerance = percent.text.trim()
        if (seconds.text.trim()) values.settle = seconds.text.trim()
        return values
    }
    signal review(var changes)
    signal finished(int firstAdded)

    function begin(seed) {
        cells = seed >= 0 ? [win.pair.from + "-" + win.pair.to] : []
        anchor = seed >= 0 ? Qt.point(win.cols.indexOf(win.pair.to), win.rows.indexOf(win.pair.from)) : Qt.point(-1, -1)
        ohms.text = percent.text = seconds.text = ""
        backend.clearMessage()
        active = true
    }
    function cancel(firstAdded = -1) {
        active = false
        cells = []
        anchor = Qt.point(-1, -1)
        backend.clearMessage()
        finished(firstAdded)
    }
    onCellsChanged: overwrite.checked = false
    function selectKind(kind) {
        const chosen = []
        for (let r = 0; r < win.rows.length; ++r) {
            for (let c = 0; c < win.cols.length; ++c) {
                const entry = win.pairs[win.cellId(r,c)]
                if (!kind || (kind === "empty" ? !entry : entry && (kind === "existing" || entry.kind === kind)))
                    chosen.push(win.cellKey(r,c))
            }
        }
        cells = chosen
        anchor = Qt.point(-1, -1)
        ohms.forceActiveFocus()
    }
    function rectangle(r, c, y, x) {
        const keys = []
        for (let row = Math.min(r, y); row <= Math.max(r, y); ++row)
            for (let col = Math.min(c, x); col <= Math.max(c, x); ++col)
                keys.push(win.cellKey(row, col))
        return keys
    }
    function toggle(r, c, extend) {
        const range = extend && anchor.x >= 0 && r >= 0 && c >= 0
        const keys = range ? rectangle(r, c, anchor.y, anchor.x)
                           : rectangle(Math.max(0, r), Math.max(0, c),
                                       r < 0 ? win.rows.length - 1 : r, c < 0 ? win.cols.length - 1 : c)
        if (!range) anchor = r >= 0 && c >= 0 ? Qt.point(c, r) : Qt.point(-1, -1)
        const next = new Set(cells)
        const remove = !range && keys.every(key => next.has(key))
        keys.forEach(key => remove ? next.delete(key) : next.add(key))
        cells = Array.from(next)
    }
    function drag(start, end, initial) {
        anchor = start
        cells = Array.from(new Set(initial.concat(rectangle(start.y, start.x, end.y, end.x))))
    }
    function focusValues() {
        if (empty.length && ohms.text.trim() && !percent.text.trim()) percent.forceActiveFocus()
        else if (empty.length && ohms.text.trim() && !seconds.text.trim()) seconds.forceActiveFocus()
        else ohms.forceActiveFocus()
    }
    readonly property var plan: active && cells.length && Object.keys(fields).length
                              ? backend.previewPairs(targets, fields, empty) : ({})
    function submit() {
        if (!cells.length) return
        if (preview.enabled) review(plan)
        else focusValues()
    }
    function commit() {
        const first = empty.length ? win.pairs.length : -1
        if (!preview.enabled || !backend.updatePairs(targets, fields, empty)) return false
        cancel(first)
        return true
    }
    RowLayout {
        Heading {Layout.fillWidth: true; text: qsTr("%1 selected").arg(editor.cells.length); color: win.teal}
        ActionBtn {
            objectName: "clearSelection"
            text: qsTr("Clear")
            quiet: true
            enabled: editor.cells.length > 0
            onClicked: {
                editor.cells = []
                editor.anchor = Qt.point(-1, -1)
                canvas.forceActiveFocus()
            }
        }
    }
    Hint {
        text: editor.cells.length ? qsTr("%1 empty   /   %2 existing").arg(editor.empty.length).arg(editor.indices.length)
                                  : qsTr("Drag across cells, click headers or Shift-click a second corner.")
    }
    GridLayout {
        Layout.fillWidth: true
        columns: 2
        Repeater {
            model: [{kind:"", label:qsTr("All")}, {kind:"empty", label:qsTr("Empty")},
                    {kind:"existing", label:qsTr("Existing")}, {kind:"continuity", label:qsTr("Continuity")},
                    {kind:"resistance", label:qsTr("Resistance")}, {kind:"open", label:qsTr("Opens")}]
            delegate: ActionBtn {
                required property var modelData
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                objectName: "select-" + modelData.kind
                text: modelData.label
                horizontalPadding: 5
                visible: win.hasChecks || modelData.kind === "" || modelData.kind === "empty"
                implicitHeight: win.compact ? 30 : 36
                enabled: !modelData.kind || (modelData.kind === "empty" ? !!win.doc.missing
                         : modelData.kind === "existing" ? win.hasChecks : !!win.doc[modelData.kind])
                onClicked: editor.selectKind(modelData.kind)
            }
        }
    }
    Rule {}
    CheckBox {
        id: overwrite
        objectName: "includeExisting"
        Layout.preferredHeight: win.compact ? 32 : implicitHeight
        Layout.fillWidth: true
        visible: editor.mixed
        text: qsTr("Also edit existing checks")
    }
    ActionBtn {
        objectName: "reuseBulkValues"
        visible: win.hasChecks && editor.empty.length > 0
        Layout.fillWidth: true
        horizontalPadding: 4
        implicitHeight: win.compact ? 30 : 36
        text: qsTr("Use %1 → %2 values").arg(win.pair.from || "").arg(win.pair.to || "")
        onClicked: {
            ohms.text = win.pair.expected
            percent.text = win.pair.tolerance
            seconds.text = win.pair.settle
            ohms.forceActiveFocus()
        }
    }
    Hint {
        text: editor.keepExisting ? qsTr("Only empty cells will be filled. Existing measurements stay unchanged.")
            : editor.empty.length ? qsTr("New checks need all three values. Use INF for an open.")
                                  : qsTr("Leave a field blank to keep each check’s value. Use INF for an open.")
    }
    Txt {text: qsTr("Expected resistance (Ω)")}
    Field {
        id: ohms
        objectName: "bulkExpected"
        implicitHeight: win.compact ? 33 : 39
        Layout.fillWidth: true
        placeholderText: activeFocus || text ? "" : editor.empty.length ? qsTr("Ohms or INF") : qsTr("Keep")
        onAccepted: editor.submit()
    }
    RowLayout {
        spacing: 12
        ColumnLayout {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Txt {text: qsTr("Tolerance (%)"); Layout.fillWidth: true}
            Field {
                id: percent
                objectName: "bulkTolerance"
                implicitHeight: win.compact ? 33 : 39
                Layout.fillWidth: true
                placeholderText: activeFocus || text ? "" : editor.empty.length ? "0–100" : qsTr("Keep")
                onAccepted: editor.submit()
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Txt {text: qsTr("Settle (s)"); Layout.fillWidth: true}
            Field {
                id: seconds
                objectName: "bulkSettle"
                implicitHeight: win.compact ? 33 : 39
                Layout.fillWidth: true
                placeholderText: activeFocus || text ? "" : editor.empty.length ? "≥ 0" : qsTr("Keep")
                onAccepted: editor.submit()
            }
        }
    }
    Hint {
        visible: !!editor.plan.error || (!!editor.plan.values && !editor.plan.values.length)
        color: win.warning
        text: editor.plan.error || qsTr("All selected checks already match.")
    }
    ActionBtn {
        id: preview
        objectName: "previewBulk"
        primary: true
        Layout.fillWidth: true
        text: qsTr("Preview changes") + (enabled ? "   " + editor.plan.values.length : "")
        enabled: (editor.plan.values || []).length > 0
        onClicked: editor.review(editor.plan)
    }
}
