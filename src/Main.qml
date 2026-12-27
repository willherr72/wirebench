import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1240
    height: 816
    minimumWidth: 820
    minimumHeight: 610
    visible: true
    color: theme.background
    title: (backend.dirty || pending ? "• " : "") + (doc.file ? doc.file + " — " : "") + "Wirebench"
    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rtl: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property color fg: theme.foreground
    readonly property color accent: theme.accent
    readonly property color surface: Qt.tint(color,Qt.alpha(fg,0.045))
    readonly property color edge: Qt.alpha(fg,0.15)
    readonly property color muted: Qt.alpha(fg,0.71)
    readonly property color teal: theme.light ? "#006956" : "#88ddc5"
    readonly property color blue: theme.light ? "#205292" : "#9abdf9"
    readonly property color warning: theme.light ? "#96420a" : "#efb980"
    readonly property var doc: backend.view
    readonly property var pairs: doc.pairs || []
    readonly property var rows: doc.rows || []
    readonly property var cols: doc.columns || []
    readonly property var labels: doc.labels || ({})
    readonly property bool standalone: doc.standalone === true
    readonly property bool loaded: doc.lowVoltage === true
    readonly property bool hasChecks: pairs.length > 0
    readonly property bool hipot: doc.waveform === "DC"
    readonly property bool compact: height < 690
    readonly property bool editable: standalone || loaded || (hipot && !doc.readOnly)
    readonly property var hvInputs: [dwVoltage,dwCurrent,dwDwell,irVoltage,irResistance,irTime]
    property int selected: 0
    readonly property var pair: pairs[selected] || ({})
    property bool forceQuit: false
    property bool quitting: false
    property bool pending: false
    readonly property bool blocked: bulk.active || matrixPanel.visible || differences.visible || wireEditor.visible || netEditor.visible || pins.visible || review.visible || discard.visible || help.visible

    function reset() {
        expected.text = pair.expected || ""
        tolerance.text = pair.tolerance || ""
        settle.text = pair.settle || ""
        if (hipot) {
            for (const row of hvInputs) row.value = doc.settings[row.key]
        }
        pending = false
    }
    function apply() {
        if (!pending) return true
        if (hipot) {
            let fields = {}
            for (const row of hvInputs) fields[row.key] = row.value
            if (!backend.updateHipot(fields)) return false
            reset()
            netList.forceActiveFocus()
            return true
        }
        if (!backend.updatePair(selected,expected.text,tolerance.text,settle.text)) return false
        reset()
        canvas.forceActiveFocus()
        return true
    }
    function selectPair(n) {
        if (n >= 0 && n < pairs.length && apply()) {
            selected = n
            reset()
            backend.clearMessage()
            canvas.forceActiveFocus()
        }
    }
    function matrixClick(r, c, modifiers) {
        const header = r < 0 || c < 0
        const empty = !header && cellId(r, c) === undefined
        if (!bulk.active && (modifiers & (Qt.ControlModifier | Qt.ShiftModifier))) {
            if (!apply()) return
            const seed = !header && hasChecks && (modifiers & Qt.ShiftModifier || (!empty && cellId(r,c) !== selected))
            bulk.begin(seed ? selected : -1)
        }
        if (bulk.active) {
            bulk.toggle(r, c, !!(modifiers & Qt.ShiftModifier))
            // New pairs always need limits. Keep the grid focused for
            // existing checks until the user chooses which value to change.
            if (bulk.empty.length) bulk.focusValues()
            else canvas.forceActiveFocus()
        } else if (header) showPins(r < 0 ? cols[c] : rows[r])
        else if (empty) {
            if (apply()) matrixPanel.start(false, r, c)
        } else selectPair(cellId(r, c))
    }
    function startBulk(kind) {
        if (!apply()) return
        bulk.begin(-1)
        if (kind !== undefined) bulk.selectKind(kind)
        else canvas.forceActiveFocus()
    }
    function startMatrix(blank) {
        if (apply()) matrixPanel.start(blank, -1, -1)
    }
    function revealPair(index) {
        selectPair(index)
        const x = (cols.indexOf(pair.to) + 1) * canvas.cw
        const y = (rows.indexOf(pair.from) + 1) * canvas.ch
        canvas.contentX = Math.max(0, Math.min(x, Math.max(canvas.contentX, x + canvas.cw - canvas.width)))
        canvas.contentY = Math.max(0, Math.min(y, Math.max(canvas.contentY, y + canvas.ch - canvas.height)))
    }
    function pinId(side,index) { return "J"+side+"-"+String(index+1).padStart(3,"0") }
    function pinOptions(side) {
        let result = []
        for (let i=0;i<25;++i) {
            const pin = pinId(side,i)
            result.push(labels[pin] ? pin+"    "+labels[pin] : pin)
        }
        return result
    }
    function showPins(pin) {
        if (!apply()) return
        backend.clearMessage()
        pins.populate()
        pins.targetPin = pin || pair.from || ""
        pins.open()
    }
    function showReview() {
        if (!apply()) return
        backend.clearMessage()
        review.open()
    }
    function undo() {
        if (pending) { reset(); backend.clearMessage() }
        else backend.undo()
        if (hipot) netList.forceActiveFocus()
        else canvas.forceActiveFocus()
    }
    function chooseFile() { if (apply()) backend.choose() }
    function pretty(pin) {return (labels[pin] || pin || "")}
    function cellKey(r,c) {return rows[r]+"-"+cols[c]}
    function cellId(r,c) {return doc.ids ? doc.ids[cellKey(r,c)] : undefined}
    function moveBy(dr,dc) {
        let r=rows.indexOf(pair.from)+dr, c=cols.indexOf(pair.to)+dc
        while (r>=0 && c>=0 && r<rows.length && c<cols.length) {
            let i=cellId(r,c)
            if (i !== undefined) {
                revealPair(i)
                return
            }
            r+=dr
            c+=dc
        }
    }
    Component.onCompleted: reset()
    Connections {
        target: backend
        function onChanged() {
            if (win.selected >= win.pairs.length) win.selected = 0
            win.reset()
        }
        function onComparisonReady(result) { differences.show(result, false) }
        function onNamesReady(input) {
            if (pins.opened) copyNames.start(input)
        }
        function onLoaded() {
            if (bulk.active) bulk.cancel()
            win.selected=0
            canvas.contentX=0
            canvas.contentY=0
            win.reset()
            netList.contentY=0
            hvScroll.contentY=0
            wireText.positionViewAtBeginning()
            standaloneNets.positionViewAtBeginning()
            if (win.hipot) netList.forceActiveFocus()
            else canvas.forceActiveFocus()
        }
        function onDiscardRequested() { win.quitting=false; discard.open() }
    }
    onClosing: close => {
        if (forceQuit) return
        if (win.blocked) {close.accepted=false; return}
        if (backend.dirty || pending) {
            close.accepted=false
            quitting=true
            discard.open()
        }
    }

    Shortcut { sequence: "Ctrl+O"; enabled: !win.blocked; onActivated: win.chooseFile() }
    Shortcut { sequence: "Ctrl+N"; enabled: !win.blocked; onActivated: win.startMatrix(true) }
    Shortcut { sequence: "Ctrl+D"; enabled: compareButton.visible && compareButton.enabled && !win.blocked; onActivated: backend.chooseComparison() }
    Shortcut { sequence: "Ctrl+B"; enabled: win.loaded && !win.blocked; onActivated: win.startBulk() }
    Shortcut { sequence: "Escape"; enabled: bulk.active && !differences.visible; onActivated: bulk.cancel() }
    Shortcut { sequence: "Ctrl+A"; enabled: win.loaded && canvas.activeFocus && (bulk.active ? !differences.visible : !win.blocked); onActivated: bulk.active ? bulk.selectKind("") : win.startBulk("") }
    Shortcut { sequence: "Ctrl+S"; enabled: win.editable && !win.blocked; onActivated: win.showReview() }
    Shortcut {
        sequence: "Ctrl+E"
        enabled: (win.loaded || win.hipot || !!win.doc.canEditNets) && win.editable && !win.blocked
        onActivated: win.loaded ? win.startMatrix(false) : win.standalone ? netEditor.start() : wireEditor.start()
    }
    Shortcut { sequence: "Ctrl+L"; enabled: win.editable && !win.blocked; onActivated: win.showPins() }
    Shortcut { sequence: "Ctrl+Z"; enabled: !win.blocked && !(win.hipot && win.pending && hvScroll.activeFocus) && !expected.activeFocus && !tolerance.activeFocus && !settle.activeFocus; onActivated: win.undo() }
    Shortcut { sequence: "Ctrl+Shift+Z"; enabled: !win.blocked && !win.pending; onActivated: backend.redo() }
    Shortcut { sequence: "Ctrl+Q"; enabled: !win.blocked; onActivated: win.close() }
    Shortcut { sequence: "Ctrl+W"; enabled: !win.blocked; onActivated: win.close() }
    Shortcut { sequence: "F1"; enabled: !win.blocked; onActivated: help.open() }
    Shortcut { sequence: "Ctrl+?"; enabled: !win.blocked; onActivated: help.open() }

    component NumberBox: Field {
        Layout.fillWidth: true
        onTextEdited: win.pending=true
        onAccepted: win.apply()
        Keys.onEscapePressed: { win.reset(); backend.clearMessage(); canvas.forceActiveFocus() }
    }
    component HipotField: RowLayout {
        id: entry
        required property string key
        required property string caption
        required property string unit
        property alias value: input.text
        Layout.fillWidth: true
        spacing: 10
        Txt {
            text: entry.caption
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            elide: Text.ElideNone
        }
        Field {
            id: input
            objectName: entry.key
            implicitHeight: win.compact ? 33 : 39
            Accessible.name: entry.caption + " " + entry.unit
            Layout.preferredWidth: 112
            Layout.minimumWidth: 84
            horizontalAlignment: TextInput.AlignRight
            readOnly: !win.editable
            activeFocusOnTab: !readOnly
            onTextEdited: win.pending=true
            onAccepted: win.apply()
            Keys.onEscapePressed: { win.reset(); backend.clearMessage(); netList.forceActiveFocus() }
            onActiveFocusChanged: {
                if (!activeFocus) return
                selectAll()
                const y = mapToItem(hvScroll.contentItem,0,0).y
                if (y < hvScroll.contentY) hvScroll.contentY = y
                if (y+height > hvScroll.contentY+hvScroll.height)
                    hvScroll.contentY = y+height-hvScroll.height
            }
        }
        Txt {Layout.preferredWidth: 32; color: win.muted; text: entry.unit}
    }
    component Legend: RowLayout {
        required property color ink
        required property string caption
        spacing: 6
        Rectangle {implicitHeight: 9; implicitWidth: 9; color: parent.ink; radius: 2}
        Txt {text: parent.caption; font.pixelSize: 13; color: win.muted}
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rtl
        LayoutMirroring.childrenInherit: true
        ColumnLayout {
            anchors.fill: parent
            spacing: 0
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 22
                Layout.rightMargin: 22
                Layout.preferredHeight: 70
                spacing: win.width < 960 ? 5 : 10
                Image {source: "qrc:/wirebench.svg"; sourceSize: Qt.size(29,29)}
                Txt {text: "Wirebench"; visible: !win.doc.file || win.width>=960; font.pixelSize: 19; font.bold: true}
                Txt {
                    Layout.fillWidth: true
                    Layout.leftMargin: 8
                    Layout.minimumWidth: 0
                    text: (backend.dirty || win.pending ? "●   " : "")+(win.doc.file || "")
                    color: win.muted
                    elide: Text.ElideMiddle
                }
                ActionBtn {objectName: "newProgram"; text: qsTr("New"); visible: !bulk.active; onClicked: win.startMatrix(true)}
                ActionBtn {text: qsTr("Open"); visible: !bulk.active; onClicked: win.chooseFile()}
                ActionBtn {
                    id: compareButton
                    objectName: "compare"
                    text: qsTr("Compare…")
                    visible: !!win.doc.file && !bulk.active
                    enabled: !win.pending
                    onClicked: backend.chooseComparison()
                    ToolTip.visible: compareHover.hovered && win.pending
                    ToolTip.text: qsTr("Apply or reset the pending edit before comparing.")
                    HoverHandler {id: compareHover}
                }
                ActionBtn {text: qsTr("Undo"); quiet: true; horizontalPadding: 7; visible: win.editable && !bulk.active; enabled: backend.canUndo || win.pending; onClicked: win.undo(); ToolTip.visible: hovered; ToolTip.text: qsTr("Undo")}
                ActionBtn {text: qsTr("Redo"); quiet: true; horizontalPadding: 7; visible: win.editable && !bulk.active; enabled: backend.canRedo && !win.pending; onClicked: backend.redo(); ToolTip.visible: hovered; ToolTip.text: qsTr("Redo")}
                ActionBtn {text: qsTr("Pin names"); visible: (win.loaded || win.standalone) && !bulk.active; onClicked: win.showPins()}
                ActionBtn {text: qsTr("Review & export"); visible: win.editable && !bulk.active; primary: true; onClicked: win.showReview()}
                ActionBtn {text: "?"; quiet: true; horizontalPadding: 6; visible: !bulk.active; onClicked: help.open()}
                ActionBtn {objectName: "cancelBulk"; text: qsTr("Cancel bulk edit"); visible: bulk.active; onClicked: bulk.cancel()}
            }
            Rule {}
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: !win.loaded && !win.hipot && !win.standalone
                ColumnLayout {
                    anchors.centerIn: parent
                    width: Math.min(parent.width-80,540)
                    spacing: 18
                    Image {source: "qrc:/wirebench.svg"; sourceSize: Qt.size(60,60); Layout.alignment: Qt.AlignHCenter}
                    Heading {text: qsTr("Edit a Cirris program"); Layout.alignment: Qt.AlignHCenter; font.pixelSize: 27}
                    Hint {text: qsTr("Open a Learn or 4250 DC HiPot .txt file, or a standalone .wir program."); font.pixelSize: 16; horizontalAlignment: Text.AlignHCenter}
                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.topMargin: 8
                        spacing: 12
                        ActionBtn {text: qsTr("Open program"); primary: true; onClicked: backend.choose()}
                        ActionBtn {objectName: "newBlank"; text: qsTr("New resistance program"); onClicked: win.startMatrix(true)}
                    }
                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        spacing: 12
                        ActionBtn {text: qsTr("Try Learn example"); onClicked: backend.example()}
                        ActionBtn {text: qsTr("Try HiPot example"); onClicked: backend.hipotExample()}
                        ActionBtn {objectName: "tryWirelist"; text: qsTr("Try .wir example"); onClicked: backend.wirelistExample()}
                    }
                }
            }
            ColumnLayout {
                objectName: "standaloneReview"
                visible: win.standalone
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: 24
                spacing: 12
                RowLayout {
                    Heading {Layout.fillWidth: true; text: qsTr("Standalone wirelist")}
                    Tag {color: win.teal; text: qsTr("%1 pins    /    %2 labels").arg(win.rows.length+win.cols.length).arg(Object.keys(win.labels).length)}
                }
                Hint {
                    visible: win.standalone && !win.doc.canEditNets
                    text: qsTr("This wirelist has no supported net section. Only labels can be edited.")
                }
                Rule {}
                RowLayout {
                    Layout.fillHeight: true
                    Layout.fillWidth: true
                    spacing: 16
                    ColumnLayout {
                        visible: !!win.doc.canEditNets
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        Layout.preferredWidth: 44
                        spacing: 8
                        RowLayout {
                            Tag {Layout.fillWidth: true; text: qsTr("Wire nets (%1)").arg(standaloneNets.count)}
                            ActionBtn {
                                objectName: "editStandaloneNets"
                                text: qsTr("Edit nets")
                                onClicked: netEditor.start()
                            }
                        }
                        ListView {
                            id: standaloneNets
                            objectName: "standaloneNets"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            model: win.standalone ? win.doc.nets : []
                            boundsBehavior: Flickable.StopAtBounds
                            ScrollBar.vertical: ScrollBar {}
                            delegate: Rectangle {
                                required property var modelData
                                required property int index
                                width: standaloneNets.width - 12
                                objectName: "netRow-" + index
                                height: Math.max(44,netPoints.implicitHeight + 22)
                                color: netHover.hovered ? Qt.alpha(win.teal, 0.10) : index%2 ? "transparent" : win.surface
                                HoverHandler {id: netHover; cursorShape: Qt.PointingHandCursor}
                                TapHandler {onTapped: netEditor.start(parent.index)}
                                radius: 4
                                Txt {
                                    id: netNumber
                                    anchors.left: parent.left
                                    anchors.leftMargin: 10
                                    anchors.verticalCenter: parent.verticalCenter
                                    font.family: "monospace"
                                    color: win.teal
                                    text: parent.modelData.number
                                }
                                Txt {
                                    id: netPoints
                                    anchors.left: parent.left
                                    anchors.leftMargin: Math.max(48,netNumber.implicitWidth+20)
                                    anchors.right: parent.right
                                    anchors.rightMargin: 8
                                    anchors.verticalCenter: parent.verticalCenter
                                    font.family: "monospace"
                                    wrapMode: Text.Wrap
                                    elide: Text.ElideNone
                                    readonly property var entries: parent.modelData.pins.map(pin => win.labels[pin] ? pin+" ("+win.labels[pin]+")" : pin)
                                    FontMetrics {id: pinMetrics; font: netPoints.font}
                                    readonly property string singleLine: entries.join("   ·   ")
                                    text: pinMetrics.advanceWidth(singleLine)>width ? entries.join("\n") : singleLine
                                }
                            }
                        }
                    }
                    Rectangle {visible: !!win.doc.canEditNets; color: win.edge; implicitWidth: 1; Layout.fillHeight: true}
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: 56
                        spacing: 8
                        Tag {Layout.preferredHeight: 36; text: qsTr("Program text")}
                        ListView {
                            id: wireText
                            clip: true
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            model: win.standalone ? win.doc.text.split("\n") : []
                            ScrollBar.vertical: ScrollBar {}
                            boundsBehavior: Flickable.StopAtBounds
                            delegate: RowLayout {
                                required property int index
                                required property string modelData
                                width: wireText.width-18
                                spacing: 16
                                Txt {Layout.preferredWidth: 60; Layout.alignment: Qt.AlignTop; horizontalAlignment: Text.AlignRight; color: win.muted; font.family: "monospace"; text: index+1}
                                Txt {
                                    Layout.fillWidth: true
                                    font.family: "monospace"
                                    text: modelData
                                    color: modelData.trim().startsWith("*") ? win.muted : modelData.includes("=") || modelData.trim()==="LABELS" ? win.teal : win.fg
                                    wrapMode: Text.Wrap
                                    elide: Text.ElideNone
                                }
                            }
                        }
                    }
                }
                Rule {}
                Hint {color: win.warning; text: qsTr("Experimental .wir editing. Verify the file and safety settings on the intended tester before use.")}
            }
            RowLayout {
                id: highVoltage
                objectName: "hipotReview"
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: win.hipot
                spacing: 0
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.margins: 24
                    spacing: 14
                    RowLayout {
                        Layout.fillWidth: true
                        Heading {text: qsTr("Wire nets"); Layout.fillWidth: true}
                        Tag {text: qsTr("WIRE instructions %1    /    Nets %2").arg(win.doc.wireCount || 0).arg(netList.count)}
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        visible: win.editable
                        ActionBtn {objectName: "editWires"; text: qsTr("Edit wires"); onClicked: wireEditor.start()}
                        ActionBtn {text: qsTr("Pin names"); onClicked: win.showPins()}
                        Item {Layout.fillWidth: true}
                    }
                    Hint {
                        color: win.warning
                        visible: (win.doc.unusedLabels || []).length > 0
                        text: qsTr("Named pins without wires (%1)").arg((win.doc.unusedLabels || []).length)
                    }
                    Rule {}
                    ListView {
                        id: netList
                        objectName: "hipotNets"
                        Keys.onReturnPressed: event => { if (!event.isAutoRepeat && win.editable) wireEditor.start() }
                        Keys.onEnterPressed: event => { if (!event.isAutoRepeat && win.editable) wireEditor.start() }
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        keyNavigationEnabled: true
                        focus: win.hipot
                        model: win.hipot ? win.doc.nets : []
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar {}
                        delegate: Rectangle {
                            required property int index
                            required property var modelData
                            width: netList.width - 12
                            objectName: "hipotNet-" + index
                            height: Math.max(43,pinLine.implicitHeight + 20)
                            radius: Math.min(4,theme.radius)
                            color: ListView.isCurrentItem && netList.activeFocus ? Qt.alpha(win.blue,0.11)
                                   : (index%2 ? win.surface : "transparent")
                            Txt {
                                anchors.left: parent.left
                                anchors.leftMargin: 12
                                anchors.verticalCenter: parent.verticalCenter
                                color: win.teal
                                font.family: "monospace"
                                text: (parent.index+1).toString().padStart(2,"0")
                            }
                            Txt {
                                id: pinLine
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.leftMargin: 62
                                anchors.rightMargin: 10
                                anchors.verticalCenter: parent.verticalCenter
                                font.family: "monospace"
                                elide: Text.ElideNone
                                wrapMode: Text.Wrap
                                text: parent.modelData.map(pin => win.labels[pin] ? pin+" ("+win.labels[pin]+")" : pin).join("    ·    ")
                            }
                            TapHandler {
                                onTapped: { netList.currentIndex = parent.index; netList.forceActiveFocus() }
                                onDoubleTapped: if (win.editable) wireEditor.start()
                            }
                        }
                    }
                    Rule {}
                    Hint {text: qsTr("Wire limit %1    /    Shorts threshold %2").arg(win.doc.wireResistance || "").arg(win.doc.shortsResistance || "")}
                    Rule {}
                    RowLayout {
                        Layout.fillWidth: true
                        Repeater {
                            model: [[qsTr("Wait for button"),win.doc.waitForButton],[qsTr("Safety switch"),win.doc.safetySwitch]]
                            delegate: RowLayout {
                                required property var modelData
                                Layout.fillWidth: true
                                Txt {text: parent.modelData[0]; wrapMode: Text.Wrap; elide: Text.ElideNone; Layout.fillWidth: true}
                                Txt {
                                    font.weight: Font.DemiBold
                                    color: parent.modelData[1] ? win.fg : win.warning
                                    text: parent.modelData[1] ? qsTr("On") : qsTr("Off")
                                    Layout.rightMargin: 10
                                }
                            }
                        }
                    }
                    Hint {
                        color: win.warning
                        text: qsTr("These settings come from the file. Wirebench cannot verify the fixture, safety interlock or actual voltage.")
                    }
                }
                Rectangle {Layout.fillHeight: true; implicitWidth: 1; color: win.edge}
                Rectangle {
                    Layout.fillHeight: true
                    Layout.preferredWidth: Math.min(430,win.width*0.45)
                    color: win.surface
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: win.compact ? 15 : 22
                        spacing: win.compact ? 7 : 13
                        Tag {text: qsTr("Cirris 4250    /    DC HiPot"); color: win.warning}
                        Heading {text: qsTr("Program settings"); Layout.fillWidth: true}
                        Rule {}
                        Flickable {
                            id: hvScroll
                            Layout.fillHeight: true
                            Layout.fillWidth: true
                            clip: true
                            contentWidth: width
                            contentHeight: hvSettings.implicitHeight
                            boundsBehavior: Flickable.StopAtBounds
                            ScrollBar.vertical: ScrollBar {}
                            ColumnLayout {
                                id: hvSettings
                                width: hvScroll.width - 10
                                spacing: win.compact ? 6 : 10
                                Txt {text: qsTr("Dielectric withstand"); font.weight: Font.DemiBold; color: win.blue}
                                HipotField {id: dwVoltage; key: "dwVoltage"; caption: qsTr("DW voltage"); unit: "V"}
                                HipotField {id: dwCurrent; key: "dwCurrent"; caption: qsTr("Max current"); unit: "µA"}
                                HipotField {id: dwDwell; key: "dwDwell"; caption: qsTr("DW dwell"); unit: "ms"}
                                Rule {Layout.topMargin: 7; Layout.bottomMargin: 7}
                                Txt {text: qsTr("Insulation resistance"); font.weight: Font.DemiBold; color: win.blue}
                                HipotField {id: irVoltage; key: "irVoltage"; caption: qsTr("IR voltage"); unit: "V"}
                                HipotField {id: irResistance; key: "irResistance"; caption: qsTr("Min resistance"); unit: "MΩ"}
                                HipotField {id: irTime; key: "irTime"; caption: qsTr("IR dwell"); unit: "ms"}
                            }
                        }
                        Rule {}
                        Hint {
                            color: win.warning
                            visible: win.hipot && !win.editable
                            text: qsTr("This profile is outside the standard 4250 DC ranges and is read only.")
                        }
                        RowLayout {
                            visible: win.editable
                            Layout.fillWidth: true
                            Item {Layout.fillWidth: true}
                            ActionBtn {text: qsTr("Reset"); enabled: win.pending; onClicked: {win.reset(); backend.clearMessage()}}
                            ActionBtn {text: qsTr("Apply"); primary: true; enabled: win.pending; onClicked: win.apply()}
                        }
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0
                visible: win.loaded
                ColumnLayout {
                    Layout.fillHeight: true
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.margins: win.compact ? 16 : 24
                    spacing: win.compact ? 10 : 14
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.minimumHeight: 36
                        Heading {text: qsTr("Resistance matrix"); Layout.fillWidth: true}
                        Tag {visible: win.width >= 1020 || bulk.active; text: qsTr("%1 checks").arg(win.pairs.length)}
                        ActionBtn {objectName: "addChecks"; text: qsTr("Add checks…"); visible: !bulk.active; primary: !win.hasChecks; onClicked: win.startMatrix(false)}
                        ActionBtn {objectName: "startBulk"; text: qsTr("Bulk edit"); visible: !bulk.active; onClicked: win.startBulk()}
                    }
                    Hint {text: bulk.active ? qsTr("Click a header to toggle a row or column. Enter previews changes.")
                                           : win.doc.missing ? qsTr("Click a dash to add a check. Drag to select a rectangle.")
                                                             : qsTr("J1 rows  ×  J2 columns     /     Drag to select a rectangle.")}
                    Flickable {
                        id: canvas
                        objectName: "canvas"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        LayoutMirroring.enabled: false
                        LayoutMirroring.childrenInherit: true
                        clip: true
                        focus: true
                        boundsBehavior: Flickable.StopAtBounds
                        readonly property int cw: Math.min(100,Math.max(35,Math.floor((width-6)/(win.cols.length+1))))
                        readonly property int ch: Math.min(58,Math.max(24,Math.floor((height-6)/(win.rows.length+1))))
                        contentWidth: (win.cols.length+1)*cw
                        contentHeight: (win.rows.length+1)*ch
                        ScrollBar.vertical: ScrollBar {}
                        ScrollBar.horizontal: ScrollBar {}
                        Keys.onLeftPressed: if (!bulk.active) win.moveBy(0,-1)
                        Keys.onRightPressed: if (!bulk.active) win.moveBy(0,1)
                        Keys.onUpPressed: if (!bulk.active) win.moveBy(-1,0)
                        Keys.onDownPressed: if (!bulk.active) win.moveBy(1,0)
                        function editSelection(event) {
                            if (event.isAutoRepeat) return
                            if (bulk.active) bulk.submit()
                            else if (win.hasChecks) expected.forceActiveFocus()
                            else win.startMatrix(false)
                        }
                        Keys.onReturnPressed: event => editSelection(event)
                        Keys.onEnterPressed: event => editSelection(event)
                        Repeater {
                            model: (win.rows.length+1)*(win.cols.length+1)
                            delegate: Rectangle {
                                id: tile
                                required property int index
                                readonly property int r: Math.floor(index/(win.cols.length+1))-1
                                readonly property int c: index%(win.cols.length+1)-1
                                readonly property bool header: r<0 || c<0
                                readonly property string pin: (r<0 ? win.cols[c] : win.rows[r]) || ""
                                readonly property var ix: header ? undefined : win.cellId(r,c)
                                objectName: "cell-" + r + "-" + c
                                readonly property var entry: win.pairs[ix] || ({})
                                readonly property bool active: !header && (bulk.active ? bulk.selected.has(win.cellKey(r,c)) : ix===win.selected)
                                readonly property bool preserved: active && bulk.active && bulk.keepExisting && ix!==undefined
                                readonly property bool cross: win.hasChecks && !bulk.active && (win.rows[r]===win.pair.from || win.cols[c]===win.pair.to)
                                readonly property color ink: entry.kind==="continuity" ? win.teal : entry.kind==="resistance" ? win.blue : win.fg
                                x: (c+1)*canvas.cw
                                y: (r+1)*canvas.ch
                                width: canvas.cw-3
                                height: canvas.ch-3
                                radius: Math.min(theme.radius,4)
                                color: header ? (cross ? Qt.alpha(win.accent,0.22) : "transparent") :
                                    active && !preserved ? (bulk.active ? Qt.alpha(win.accent, hover.hovered ? 0.42 : 0.25) : win.accent) :
                                    ix===undefined ? Qt.alpha(win.fg,hover.hovered ? 0.17 : 0.055) :
                                    Qt.alpha(ink,hover.hovered ? 0.33 : entry.kind==="open" ? (cross ? 0.115 : 0.044) : 0.17)
                                border.width: !header && (preserved || entry.edited || hover.hovered) ? 1 : 0
                                border.color: preserved ? win.accent : entry.edited ? win.warning : win.fg
                                Txt {
                                    anchors.fill: parent
                                    anchors.margins: 1
                                    font.pixelSize: tile.header ? 12 : tile.entry.kind==="open" ? 16 : 13
                                    font.family: "monospace"
                                    font.weight: tile.active || tile.header ? Font.Bold : Font.Medium
                                    horizontalAlignment: Text.AlignHCenter
                                    fontSizeMode: Text.Fit
                                    minimumPixelSize: 9
                                    color: tile.active && !tile.preserved ? (bulk.active ? win.fg : theme.accentForeground) : tile.header ? (tile.cross ? win.accent : win.muted) :
                                            tile.ix===undefined ? (hover.hovered && !bulk.active ? win.teal : win.muted) :
                                            tile.entry.kind==="open" ? Qt.alpha(win.fg,0.4) : tile.ink
                                    text: {
                                        if (tile.header) return tile.pin==="" ? "Ω" : (win.labels[tile.pin] || "").length>7 ? tile.pin.slice(-2)+"*" : win.labels[tile.pin] || tile.pin.slice(-2)
                                        if (tile.entry.expected === undefined) return hover.hovered && !bulk.active ? "+" : "—"
                                        if (tile.entry.kind==="open") return "·"
                                        const ohms=Number(tile.entry.expected)
                                        const raw=ohms>=1000 ? (ohms/1000)+"k" : tile.entry.expected
                                        return raw.length>6 ? tile.entry.expected.length<=6 ? tile.entry.expected : "≈"+ohms.toPrecision(2) : raw
                                    }
                                }
                                HoverHandler {id: hover; cursorShape: Qt.PointingHandCursor}
                                MouseArea {
                                    anchors.fill: parent
                                    property bool sweeping: false
                                    property point last
                                    property var initial
                                    onPressed: mouse => {
                                        sweeping = false
                                        last = Qt.point(tile.c, tile.r)
                                        // Touch drags still pan the Flickable.
                                        preventStealing = !tile.header && mouse.source === Qt.MouseEventNotSynthesized
                                    }
                                    onPositionChanged: mouse => {
                                        if (!pressed || !preventStealing) return
                                        const col = Math.floor((tile.x + mouse.x) / canvas.cw) - 1
                                        const row = Math.floor((tile.y + mouse.y) / canvas.ch) - 1
                                        if (col < 0 || row < 0 || col >= win.cols.length || row >= win.rows.length ||
                                                (col === last.x && row === last.y)) return
                                        if (!sweeping) {
                                            if (!bulk.active) win.startBulk()
                                            if (!bulk.active) return
                                            sweeping = true
                                            initial = bulk.cells.slice()
                                        }
                                        last = Qt.point(col, row)
                                        bulk.drag(Qt.point(tile.c, tile.r), last, initial)
                                    }
                                    onReleased: if (sweeping) bulk.focusValues()
                                    onClicked: mouse => { if (!sweeping) win.matrixClick(tile.r, tile.c, mouse.modifiers) }
                                }
                                ToolTip.visible: hover.hovered && tile.pin!==""
                                ToolTip.delay: 280
                                ToolTip.text: header ? pin+"  "+(win.labels[pin] || "") : ix===undefined ?
                                    (bulk.active ? qsTr("No check") : qsTr("Add %1 → %2").arg(win.rows[r] || "").arg(win.cols[c] || "")) :
                                    win.pretty(entry.from)+" → "+win.pretty(entry.to)+"    "+entry.description
                            }
                        }
                    }
                    Flow {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.preferredHeight: implicitHeight
                        spacing: 14
                        Legend {ink: win.teal; caption: qsTr("%1 continuity").arg(win.doc.continuity || 0)}
                        Legend {ink: win.blue; caption: qsTr("%1 resistance").arg(win.doc.resistance || 0)}
                        Legend {ink: Qt.alpha(win.fg,0.35); caption: qsTr("%1 open").arg(win.doc.open || 0)}
                        Legend {ink: win.warning; caption: qsTr("%1 edited").arg(win.doc.edited || 0)}
                    }
                }
                Rectangle {Layout.fillHeight: true; implicitWidth: 1; color: win.edge}
                Rectangle {
                    Layout.preferredWidth: Math.max(289,Math.min(330,win.width*0.335))
                    Layout.fillHeight: true
                    color: win.surface
                    ScrollView {
                        id: inspector
                        anchors.fill: parent
                        clip: true
                        contentWidth: availableWidth
                        contentHeight: bulk.active ? bulk.implicitHeight + 2*bulk.y
                                                   : (win.hasChecks ? details.implicitHeight : emptyGrid.implicitHeight) + 44
                        ColumnLayout {
                            id: emptyGrid
                            visible: win.loaded && !win.hasChecks && !bulk.active
                            x: 22
                            y: 22
                            width: inspector.availableWidth - 44
                            spacing: 16
                            Tag {text: qsTr("BLANK GRID")}
                            Heading {Layout.fillWidth: true; text: qsTr("%1 pins  ×  %2 sockets").arg(win.rows.length).arg(win.cols.length)}
                            Hint {text: qsTr("Click a cell for one measurement. Use Add checks for ranges or matching pin numbers.")}
                            ActionBtn {Layout.fillWidth: true; text: qsTr("Add checks…"); primary: true; onClicked: win.startMatrix(false)}
                            ActionBtn {objectName: "fillEmpty"; Layout.fillWidth: true; text: qsTr("Fill empty cells"); onClicked: win.startBulk("empty")}
                            ActionBtn {Layout.fillWidth: true; text: qsTr("Pin names"); onClicked: win.showPins()}
                            Rule {}
                            Hint {text: qsTr("A dash means unmeasured. Only an explicit INF creates an open check.")}
                        }
                        BulkEditor {
                            id: bulk
                            visible: active
                            x: 22
                            y: win.compact ? 10 : 22
                            width: inspector.availableWidth-44
                            onActiveChanged: inspector.contentItem.contentY = 0
                            onReview: changes => differences.show(changes, true)
                            onFinished: first => {
                                canvas.forceActiveFocus()
                                if (first >= 0) Qt.callLater(win.revealPair, first)
                            }
                        }
                        ColumnLayout {
                            id: details
                            visible: win.hasChecks && !bulk.active
                            x: 22
                            y: 22
                            width: inspector.availableWidth-44
                            spacing: 12
                            RowLayout {
                                Tag {text: qsTr("SELECTED PAIR"); Layout.fillWidth: true}
                                ActionBtn {text: qsTr("Edit names"); quiet: true; horizontalPadding: 5; onClicked: win.showPins()}
                            }
                            Heading {Layout.fillWidth: true; text: (win.pair.from || "")+" → "+(win.pair.to || ""); font.family: "monospace"; font.pixelSize: 19}
                            Hint {text: win.labels[win.pair.from] || win.labels[win.pair.to] ? win.pretty(win.pair.from)+" → "+win.pretty(win.pair.to) : qsTr("No signal names assigned"); color: win.muted}
                            Rule {Layout.topMargin: 6; Layout.bottomMargin: 8}
                            Txt {text: qsTr("Expected resistance (Ω)")}
                            NumberBox {id: expected; objectName: "expected"}
                            Hint {text: qsTr("Enter INF for an open above 680 kΩ.")}
                            RowLayout {
                                spacing: 12
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 1
                                    Txt {text: qsTr("Tolerance (%)"); Layout.fillWidth: true}
                                    NumberBox {id: tolerance; objectName: "tolerance"}
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 1
                                    Txt {text: qsTr("Settle (s)"); Layout.fillWidth: true}
                                    NumberBox {id: settle; objectName: "settle"}
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                ActionBtn {text: qsTr("Apply"); primary: true; Layout.fillWidth: true; enabled: win.pending; onClicked: win.apply()}
                                ActionBtn {text: qsTr("Reset"); enabled: win.pending; onClicked: {win.reset(); backend.clearMessage()}}
                            }
                            Rule {Layout.topMargin: 8; Layout.bottomMargin: 8}
                            RowLayout {
                                Layout.fillWidth: true
                                Tag {text: qsTr("STEP LABEL"); Layout.fillWidth: true}
                                ActionBtn {
                                    objectName: "regenerateLabel"
                                    text: qsTr("Regenerate")
                                    horizontalPadding: 8
                                    enabled: !win.pending && win.pair.stepLabel !== win.pair.generatedLabel
                                    onClicked: backend.regenerateLabel(win.selected)
                                }
                            }
                            Txt {
                                objectName: "stepLabel"
                                Layout.fillWidth: true
                                text: win.pair.stepLabel || ""
                                font.family: "monospace"
                                color: win.teal
                            }
                            Hint {
                                visible: !win.pending && win.pair.stepLabel !== win.pair.generatedLabel
                                text: qsTr("Calculated  %1").arg(win.pair.generatedLabel || "")
                            }
                            Rule {Layout.topMargin: 4; Layout.bottomMargin: 6}
                            Tag {text: qsTr("ORIGINAL CHECK")}
                            Txt {Layout.fillWidth: true; text: win.pair.original || ""; font.family: "monospace"; font.pixelSize: 13}
                            Hint {text: qsTr("The grid uses k for kilohms. A dot means open.")}
                            Hint {Layout.topMargin: 6; text: qsTr("Use the arrow keys to select a pair. Press Enter to edit, then Enter again to apply.")}
                            Item {implicitHeight: 42}
                        }
                    }
                }
            }
            Rule {}
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 22
                Layout.rightMargin: 22
                Layout.minimumHeight: 44
                spacing: 12
                Txt {text: "●   "+qsTr("Offline"); color: win.teal; font.pixelSize: 13}
                Txt {
                    Layout.fillWidth: true
                    Layout.topMargin: 6
                    Layout.bottomMargin: 6
                    wrapMode: Text.Wrap
                    elide: Text.ElideNone
                    font.pixelSize: 13
                    color: backend.message ? win.warning : win.muted
                    text: backend.message || (win.loaded ? qsTr("%1 unnamed pins    /    %2 missing pairs").arg(win.doc.unnamed).arg(win.doc.missing) : win.hipot ? qsTr("HiPot file only. Verify all limits against the approved test specification.") : qsTr("Cirris 4200 / 4250"))
                }
                Txt {text: qsTr("F1   Shortcuts"); font.pixelSize: 13; color: win.muted}
            }
        }
    }
    // DIALOGS
    MatrixPanel {
        id: matrixPanel
        onAdded: index => Qt.callLater(win.revealPair, index)
    }
    ChangePanel {
        id: differences
        onConfirmed: if (bulk.commit()) close()
        onClosed: if (differences.bulk && !bulk.active) canvas.forceActiveFocus()
    }
    TemplatePanel {
        id: templates
        onPicked: input => copyNames.start(input)
    }
    Panel {
        id: netEditor
        objectName: "netEditor"
        width: Math.min(win.width-48,1000)
        height: Math.min(win.height-64,650)
        readonly property var draft: netInput.text.split("\n")
        readonly property var preview: visible ? backend.previewNets(draft) : ({})
        property int startLine: 0
        Shortcut {
            sequences: ["Ctrl+Return", "Ctrl+Enter"]
            autoRepeat: false
            enabled: netEditor.opened && netEditor.activeFocus && applyNets.enabled
            onActivated: applyNets.clicked()
        }
        function start(line = 0) {
            backend.clearMessage()
            netInput.text = win.doc.netRows.join("\n")
            startLine = line
            open()
        }
        onOpened: {
            netInput.forceActiveFocus()
            const offset = startLine ? win.doc.netRows.slice(0, startLine).join("\n").length + 1 : 0
            netInput.cursorPosition = offset
            draftScroll.contentItem.contentY = Math.max(0, Math.min(netInput.cursorRectangle.y - 12,
                netInput.height - draftScroll.availableHeight))
        }
        ColumnLayout {
            anchors.fill: parent
            spacing: 12
            RowLayout {
                Heading {Layout.fillWidth: true; text: qsTr("Edit nets")}
                Tag {text: qsTr("Ctrl + Enter to apply")}
            }
            Hint {text: qsTr("Enter one net per line. Start with its number, then list the pins separated by spaces. Add or remove lines to change groups.")}
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 18
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredWidth: 1
                    spacing: 9
                    Tag {text: qsTr("Net number and physical pins")}
                    ScrollView {
                        id: draftScroll
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                        contentWidth: availableWidth
                        TextArea {
                            id: netInput
                            topInset: 0
                            bottomInset: 0
                            objectName: "standaloneDraft"
                            textFormat: TextEdit.PlainText
                            wrapMode: TextEdit.Wrap
                            selectByMouse: true
                            font.family: "monospace"
                            font.pixelSize: 15
                            color: win.fg
                            topPadding: 12
                            bottomPadding: 12
                            background: Rectangle {
                                color: win.color
                                border.color: netInput.activeFocus ? win.teal : win.edge
                                radius: Math.min(5,theme.radius)
                            }
                        }
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredWidth: 1
                    spacing: 9
                    Tag {text: qsTr("Proposed changes")}
                    ListView {
                        id: netPreview
                        objectName: "netPreview"
                        clip: true
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        spacing: 10
                        model: netEditor.preview.changes || []
                        ScrollBar.vertical: ScrollBar {}
                        delegate: Txt {
                            required property string modelData
                            width: netPreview.width-14
                            text: modelData
                            color: win.teal
                            font.family: "monospace"
                            wrapMode: Text.Wrap
                            elide: Text.ElideNone
                        }
                        Hint {
                            width: parent.width
                            visible: netPreview.count===0
                            color: netEditor.preview.error ? win.warning : win.muted
                            text: netEditor.preview.error || qsTr("No changes to the current nets.")
                        }
                    }
                    Tag {text: qsTr("Points in the opened wirelist")}
                    ListView {
                        id: knownPoints
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(132,Math.floor(netEditor.height/110)*22)
                        clip: true
                        model: netEditor.visible ? win.rows.concat(win.cols) : []
                        ScrollBar.vertical: ScrollBar {}
                        delegate: Txt {
                            required property string modelData
                            width: knownPoints.width-14
                            height: 22
                            text: modelData + "     " + (win.labels[modelData] || "")
                            font.family: "monospace"
                            color: win.muted
                        }
                    }
                }
            }
            Rule {}
            Hint {
                color: win.warning
                text: qsTr("Net changes affect continuity, isolation and HiPot grouping. Check the wiring drawing and verify the exported copy on the tester.")
            }
            Hint {visible: !!backend.message; text: backend.message; color: win.warning}
            RowLayout {
                Item {Layout.fillWidth: true}
                ActionBtn {text: qsTr("Cancel"); onClicked: netEditor.close()}
                ActionBtn {
                    id: applyNets
                    objectName: "applyStandaloneNets"
                    text: qsTr("Apply nets")
                    primary: true
                    enabled: netPreview.count>0 && !netEditor.preview.error
                    onClicked: if (backend.updateNets(netEditor.draft)) netEditor.close()
                }
            }
        }
    }
    Panel {
        id: wireEditor
        objectName: "wireEditor"
        enterButton: firstPin.popup.visible || secondPin.popup.visible ? null : applyWires
        width: Math.min(win.width-42,1000)
        height: Math.min(win.height-42,660)
        padding: 20
        property var draft: []
        property var preview: ({})
        property string stageError: ""
        readonly property string pair: win.pinId(1,firstPin.currentIndex) + "," + win.pinId(2,secondPin.currentIndex)
        readonly property bool picked: pair !== draft[steps.currentIndex]
        readonly property bool duplicate: picked && draft.indexOf(pair) >= 0
        readonly property var differences: [...(preview.netChanges || []), ...(preview.wireChanges || [])]
        function select(i) {
            if (i < 0 || i >= draft.length) return
            const parts = draft[i].split(",")
            firstPin.currentIndex = Number(parts[0].slice(-3))-1
            secondPin.currentIndex = Number(parts[1].slice(-3))-1
        }
        function start() {
            if (!win.apply()) return
            backend.clearMessage()
            draft = win.doc.wires.slice()
            preview = {}
            stageError = ""
            const net = win.doc.nets[netList.currentIndex] || []
            const first = draft.findIndex(wire => wire.split(",").every(pin => net.includes(pin)))
            steps.currentIndex = Math.max(first, 0)
            select(steps.currentIndex)
            open()
        }
        function stage(action) {
            const next = draft.slice()
            let i = steps.currentIndex
            if (action === "add") {
                i = next.length
                next.push(pair)
            } else if (action === "remove") {
                next.splice(i,1)
                i = Math.min(i,next.length-1)
            } else {
                next[i] = pair
            }
            const result = backend.previewWires(next)
            stageError = result.error || ""
            if (stageError) return
            draft = next
            preview = result
            steps.currentIndex = i
            select(i)
            steps.positionViewAtIndex(i,ListView.Contain)
            wireChanges.positionViewAtBeginning()
        }
        onOpened: {steps.positionViewAtIndex(steps.currentIndex, ListView.Contain); steps.forceActiveFocus()}
        onClosed: backend.clearMessage()
        ColumnLayout {
            anchors.fill: parent
            spacing: 12
            RowLayout {
                Layout.fillWidth: true
                Heading {Layout.fillWidth: true; text: qsTr("Edit wires")}
                Tag {text: qsTr("Wire limit %1").arg(win.doc.wireResistance || "")}
            }
            Hint {text: qsTr("Select a step to reroute it, or choose two pins and add a wire. Names stay with the physical pins.")}
            Rule {}
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 18
                ColumnLayout {
                    Layout.preferredWidth: 1
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 9
                    Tag {text: qsTr("WIRE instructions (%1)").arg(wireEditor.draft.length)}
                    ListView {
                        id: steps
                        objectName: "wireSteps"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        model: wireEditor.draft
                        clip: true
                        keyNavigationEnabled: true
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar {}
                        onCurrentIndexChanged: wireEditor.select(currentIndex)
                        delegate: Rectangle {
                            id: step
                            required property int index
                            required property string modelData
                            readonly property var pins: modelData.split(",")
                            width: steps.width - 10
                            height: Math.max(46,stepRow.implicitHeight+14)
                            radius: Math.min(5,theme.radius)
                            color: ListView.isCurrentItem ? Qt.alpha(win.blue,0.16)
                                   : (index%2 ? win.color : "transparent")
                            border.color: ListView.isCurrentItem ? win.blue : "transparent"
                            RowLayout {
                                id: stepRow
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.margins: 11
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 10
                                Txt {text: step.index+1; font.family: "monospace"; color: win.muted; Layout.preferredWidth: 28}
                                Repeater {
                                    model: step.pins
                                    delegate: ColumnLayout {
                                        required property string modelData
                                        Layout.fillWidth: true
                                        Layout.preferredWidth: 1
                                        spacing: 3
                                        Txt {text: parent.modelData; font.family: "monospace"; Layout.fillWidth: true}
                                        Txt {
                                            text: win.labels[parent.modelData] || ""
                                            visible: text.length > 0
                                            color: win.teal
                                            font.pixelSize: 12
                                            wrapMode: Text.Wrap
                                            elide: Text.ElideNone
                                            Layout.fillWidth: true
                                        }
                                    }
                                }
                            }
                            TapHandler {
                                onTapped: {
                                    steps.currentIndex = step.index
                                    wireEditor.select(step.index)
                                    steps.forceActiveFocus()
                                }
                            }
                        }
                    }
                }
                Rectangle {Layout.fillHeight: true; implicitWidth: 1; color: win.edge}
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredWidth: 1
                    spacing: 9
                    Tag {text: qsTr("Endpoints for step %1").arg(steps.currentIndex+1)}
                    ComboBox {
                        id: firstPin
                        objectName: "wireFrom"
                        Accessible.name: "J1"
                        Layout.fillWidth: true
                        Layout.preferredHeight: 46
                        model: win.pinOptions(1)
                    }
                    ComboBox {
                        id: secondPin
                        objectName: "wireTo"
                        Accessible.name: "J2"
                        Layout.fillWidth: true
                        Layout.preferredHeight: 46
                        model: win.pinOptions(2)
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        ActionBtn {
                            objectName: "replaceWire"
                            text: qsTr("Replace")
                            Layout.fillWidth: true
                            enabled: wireEditor.picked && !wireEditor.duplicate
                            onClicked: wireEditor.stage("replace")
                        }
                        ActionBtn {
                            objectName: "addWire"
                            text: qsTr("Add")
                            Layout.fillWidth: true
                            enabled: wireEditor.picked && !wireEditor.duplicate
                            onClicked: wireEditor.stage("add")
                        }
                        ActionBtn {
                            objectName: "removeWire"
                            text: qsTr("Remove")
                            Layout.fillWidth: true
                            enabled: !wireEditor.picked && wireEditor.draft.length > 1
                            onClicked: wireEditor.stage("remove")
                        }
                    }
                    Hint {
                        visible: wireEditor.picked || wireEditor.draft.length===1
                        color: win.warning
                        text: wireEditor.duplicate ? qsTr("These pins already have a WIRE instruction.")
                              : wireEditor.picked ? qsTr("Choose Replace or Add to include this pair.")
                              : qsTr("Keep at least one WIRE instruction.")
                    }
                    Rule {}
                    Tag {text: qsTr("Changes to connections")}
                    ListView {
                        id: wireChanges
                        objectName: "wireChanges"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        model: wireEditor.differences
                        spacing: 8
                        ScrollBar.vertical: ScrollBar {}
                        delegate: Txt {
                            required property string modelData
                            width: wireChanges.width-14
                            text: modelData
                            font.pixelSize: 13
                            wrapMode: Text.Wrap
                            elide: Text.ElideNone
                        }
                        Hint {width: parent.width; visible: !wireChanges.count; text: qsTr("No changes yet.")}
                    }
                }
            }
            Rule {}
            Hint {visible: text!==""; text: wireEditor.stageError || backend.message; color: win.warning}
            RowLayout {
                Layout.fillWidth: true
                Hint {color: win.warning; text: qsTr("Check the resulting nets against the wiring drawing.")}
                ActionBtn {text: qsTr("Cancel"); onClicked: wireEditor.close()}
                ActionBtn {
                    id: applyWires
                    objectName: "applyWires"
                    text: qsTr("Apply wires")
                    primary: true
                    enabled: !wireEditor.picked && wireEditor.differences.length>0
                    onClicked: if (backend.updateWires(wireEditor.draft)) wireEditor.close()
                }
            }
        }
    }
    Panel {
        id: pins
        objectName: "pins"
        property string targetPin: ""
        enterButton: copyNames.visible || templates.visible ? null : applyPinNames
        width: Math.min(win.width-48,740)
        height: Math.min(win.height-56,760)
        closePolicy: Popup.NoAutoClose
        function slotAt(i: int): var { return fields.itemAt(i) }
        function populate() {
            for (let i=0;i<fields.count;i++) {
                let slot=pins.slotAt(i)
                slot.value=win.labels[slot.pin] || ""
            }
        }
        function fill() {
            for (let i=0;i<fields.count;i++) {
                let slot=pins.slotAt(i)
                if (win.hasChecks && win.doc.unusedPins.includes(slot.pin)) continue
                if (!slot.value.trim() && slot.pin && (!win.hipot || slot.wired)) slot.value="PIN"+slot.pin.slice(-2)+(i%2===0 ? "-P" : "-S")
            }
        }
        function draft() {
            let names={}
            for (let i=0;i<fields.count;i++) {
                let slot=pins.slotAt(i)
                if (slot.pin) names[slot.pin]=slot.value
            }
            return names
        }
        function save() {
            if (backend.updateNames(draft())) pins.close()
        }
        function cancel() {backend.clearMessage(); pins.close()}
        Shortcut {sequence: "Escape"; enabled: pins.opened && !copyNames.visible && !templates.visible; onActivated: pins.cancel()}
        onOpened: {
            namesView.contentY=0
            let first = null
            for (let i = 0; i < fields.count; ++i) {
                const slot = pins.slotAt(i)
                if (!slot.pin) continue
                if (!first) first = slot
                if (slot.pin === targetPin) { slot.focusField(); return }
            }
            if (first) first.focusField()
        }
        ColumnLayout {
            anchors.fill: parent
            spacing: 12
            RowLayout {
                Heading {Layout.fillWidth: true; text: qsTr("Pin names")}
                ActionBtn {objectName: "templates"; text: qsTr("Templates…"); onClicked: templates.start(pins.draft())}
                ActionBtn {objectName: "copyFromFile"; text: qsTr("Copy from file…"); onClicked: backend.chooseNames()}
            }
            Hint {text: win.standalone
                ? qsTr("Standalone labels use up to 30 letters, digits, _ or -. No leading digits or pin addresses. Labels are saved as entered.")
                : qsTr("Enter the signal on each side. Wirebench adds -P to J1 and -S to J2 for the report. Blank fields keep the bare pin.")}
            Hint {
                visible: win.loaded
                text: qsTr("Applying names generates cmpCoilRes labels for Learn checks. Existing codes are preserved.")
            }
            Hint {
                visible: win.hipot
                text: qsTr("Only highlighted pins have wires. Fill blanks leaves unconnected pins alone.")
            }
            RowLayout {
                Layout.fillWidth: true
                Tag {Layout.preferredWidth: 1; Layout.fillWidth: true; text: qsTr("J1   /   ROWS")}
                Tag {Layout.preferredWidth: 1; Layout.fillWidth: true; text: qsTr("J2   /   COLUMNS")}
            }
            Flickable {
                id: namesView
                clip: true
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: width
                contentHeight: namesGrid.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                Grid {
                    id: namesGrid
                    width: namesView.width-12
                    columns: 2
                    rowSpacing: 5
                    columnSpacing: 24
                    Repeater {
                        id: fields
                        model: win.hipot ? 50 : Math.max(win.rows.length,win.cols.length)*2
                        delegate: RowLayout {
                            id: slot
                            required property int index
                            width: (namesGrid.width-24)/2
                            height: 34
                            readonly property string pin: win.hipot ? win.pinId(index%2+1,Math.floor(index/2))
                                : ((index%2===0 ? win.rows[Math.floor(index/2)] : win.cols[Math.floor(index/2)]) || "")
                            readonly property bool wired: (win.doc.wiredPins || []).indexOf(pin) >= 0
                            property alias value: edit.text
                            opacity: pin ? 1 : 0
                            enabled: pin!==""
                            function focusField() {edit.forceActiveFocus()}
                            Txt {text: slot.pin; font.family: "monospace"; Layout.preferredWidth: 66; color: (win.hipot ? slot.wired : slot.pin===win.pair.from || slot.pin===win.pair.to) ? win.teal : win.muted}
                            Field {
                                id: edit
                                objectName: "pin-"+slot.pin
                                Layout.fillWidth: true
                                Layout.preferredHeight: 34
                                onAccepted: pins.save()
                                onActiveFocusChanged: if (activeFocus) {
                                    selectAll()
                                    namesView.contentY=Math.max(0,Math.min(slot.y,Math.max(namesView.contentY,slot.y+slot.height-namesView.height)))
                                }
                            }
                        }
                    }
                }
            }
            Hint {visible: backend.message!==""; text: backend.message; color: win.warning}
            RowLayout {
                ActionBtn {visible: !win.standalone; text: qsTr("Fill blanks with PIN numbers"); onClicked: pins.fill()}
                Hint {text: qsTr("Tab to move   /   Enter to apply")}
                ActionBtn {text: qsTr("Cancel"); onClicked: pins.cancel()}
                ActionBtn {id: applyPinNames; objectName: "applyNames"; text: qsTr("Apply names"); primary: true; onClicked: pins.save()}
            }
        }
    }
    Panel {
        id: copyNames
        objectName: "copyNames"
        enterButton: applyCopied
        width: Math.min(win.width-64,730)
        height: Math.min(win.height-72,630)
        property var source: ({})
        property var draft: ({})
        readonly property bool hasLabels: Object.keys(source.labels || {}).length > 0
        readonly property bool hasNets: Object.keys(source.netnames || {}).length > 0
        readonly property bool netMode: hasNets && (!hasLabels || useNets.checked)
        readonly property var plan: visible ? backend.previewNames(source, draft, replaceNames.checked, netMode, unusedPins.checked) : ({})
        readonly property var entries: plan.rows || []
        function start(input) {
            source=input
            draft=pins.draft()
            useNets.checked=false
            replaceNames.checked=false
            unusedPins.checked=false
            open()
        }
        function stage(applyNow) {
            for (let i=0; i<fields.count; ++i) {
                const slot=pins.slotAt(i)
                if (plan.updates[slot.pin]) slot.value=plan.updates[slot.pin]
            }
            close()
            if (applyNow) pins.save()
        }
        ColumnLayout {
            anchors.fill: parent
            spacing: 10
            Heading {text: qsTr("Copy names from file")}
            Txt {Layout.fillWidth: true; text: copyNames.source.file || ""; color: win.teal; elide: Text.ElideMiddle}
            Hint {text: copyNames.netMode
                ? qsTr("NETNAMES applies each name to its listed pin only. Other pins on the net stay unchanged.")
                : qsTr("Names match by physical pin. Blank names in the source never clear a pin.")}
            Flow {
                Layout.fillWidth: true
                CheckBox {id: replaceNames; objectName: "replaceNames"; text: qsTr("Replace existing names")}
                CheckBox {id: useNets; objectName: "useNets"; visible: copyNames.hasLabels && copyNames.hasNets; text: qsTr("Use NETNAMES")}
                CheckBox {id: unusedPins; objectName: "includeUnused"; visible: win.hipot; text: qsTr("Include unconnected pins")}
            }
            Tag {text: qsTr("%1 changes    /    %2 kept    /    %3 unmatched").arg(copyNames.entries.length).arg((copyNames.plan.kept || []).length).arg((copyNames.plan.unmatched || []).length)}
            Txt {
                Layout.fillWidth: true
                visible: !!(copyNames.plan.unmatched || []).length
                text: qsTr("Unmatched    %1").arg((copyNames.plan.unmatched || []).join(", "))
                color: win.muted
                font.pixelSize: 12
            }
            Rule {}
            RowLayout {
                Layout.rightMargin: 16
                Tag {Layout.preferredWidth: 85; text: qsTr("Pin")}
                Tag {Layout.fillWidth: true; Layout.preferredWidth: 1; text: qsTr("Current name")}
                Tag {Layout.fillWidth: true; Layout.preferredWidth: 1; text: qsTr("Proposed name")}
            }
            ListView {
                id: namePreview
                objectName: "namePreview"
                Layout.fillHeight: true
                Layout.fillWidth: true
                clip: true
                spacing: 7
                model: copyNames.entries
                onModelChanged: positionViewAtBeginning()
                ScrollBar.vertical: ScrollBar {}
                delegate: RowLayout {
                    required property var modelData
                    width: namePreview.width-16
                    Txt {Layout.preferredWidth: 85; text: modelData.pin; font.family: "monospace"}
                    Txt {Layout.fillWidth: true; Layout.preferredWidth: 1; text: modelData.before || "—"; color: win.muted; font.family: "monospace"; wrapMode: Text.Wrap; elide: Text.ElideNone}
                    Txt {Layout.fillWidth: true; Layout.preferredWidth: 1; text: modelData.after; color: win.teal; font.family: "monospace"; wrapMode: Text.Wrap; elide: Text.ElideNone}
                }
                Hint {anchors.centerIn: parent; visible: !namePreview.count; text: qsTr("No matching names to change.")}
            }
            Hint {visible: !!copyNames.plan.error; color: win.warning; text: copyNames.plan.error || ""}
            RowLayout {
                Item {Layout.fillWidth: true}
                ActionBtn {text: qsTr("Cancel"); onClicked: copyNames.close()}
                ActionBtn {
                    objectName: "useNames"
                    text: qsTr("Edit first")
                    enabled: applyCopied.enabled
                    onClicked: copyNames.stage(false)
                }
                ActionBtn {
                    id: applyCopied
                    objectName: "applyCopiedNames"
                    text: qsTr("Apply names")
                    primary: true
                    enabled: !copyNames.plan.error && copyNames.entries.length>0
                    onClicked: copyNames.stage(true)
                }
            }
        }
    }
    Panel {
        id: review
        objectName: "review"
        enterButton: exportButton
        readonly property var notices: [...(win.doc.netChanges || []),
            ...(win.doc.unusedPins || []).map(pin => qsTr("No check uses %1. The text file omits unused positions.").arg(pin)),
            ...(win.doc.unusedLabels || []).map(pin => qsTr("Unconnected    %1 (%2)").arg(pin).arg(win.labels[pin] || ""))]
        readonly property var lines: [...notices, ...(win.doc.changes || []), ...(win.doc.labelChanges || [])]
        onOpened: changes.positionViewAtBeginning()
        width: Math.min(win.width-64,760)
        height: Math.min(win.height-56,win.loaded ? 650 : 525)
        ColumnLayout {
            anchors.fill: parent
            spacing: win.loaded ? 10 : 15
            Heading {text: qsTr("Review changes")}
            Hint {
                text: win.standalone ? qsTr("Standalone .wir    /    %1 net changes    /    %2 label changes").arg((win.doc.netChanges || []).length).arg((win.doc.changes || []).length) : win.hipot
                    ? qsTr("Cirris 4250 DC HiPot    /    Changes since opening %1").arg((win.doc.changes || []).length)
                    : qsTr("%1 checks    /    %2 changes since opening").arg(win.pairs.length).arg(review.lines.length)
            }
            RowLayout {
                visible: win.loaded && !!win.doc.exampleSetup
                Layout.fillWidth: true
                Hint {
                    color: win.warning
                    text: qsTr("Example script. Export is for offline use until you copy a station setup from a compatible Learn file.")
                }
                ActionBtn {
                    objectName: "useStationSetup"
                    text: qsTr("Use station setup…")
                    onClicked: backend.chooseSetup()
                }
            }
            Hint {
                visible: win.loaded && !win.doc.exampleSetup
                text: qsTr("Component script") + "    " + (win.doc.componentScript || "")
                font.family: "monospace"
                maximumLineCount: 2
                elide: Text.ElideMiddle
            }
            Hint {
                visible: win.loaded && !!backend.message
                color: win.warning
                text: backend.message
            }
            RowLayout {
                visible: win.hasChecks
                Layout.fillWidth: true
                Hint {
                    text: qsTr("Step labels changed    %1").arg((win.doc.labelChanges || []).length)
                }
                ActionBtn {
                    objectName: "regenerateAllLabels"
                    text: qsTr("Regenerate all step labels")
                    enabled: win.doc.differentLabels > 0
                    onClicked: backend.regenerateLabels()
                }
            }
            Hint {
                visible: win.loaded && win.doc.differentLabels > 0
                color: win.warning
                text: qsTr("%1 step labels differ from the calculated codes. Export keeps them unless you regenerate.").arg(win.doc.differentLabels || 0)
            }
            Rule {}
            ListView {
                id: changes
                objectName: "reviewChanges"
                clip: true
                Layout.fillWidth: true
                Layout.fillHeight: true
                model: review.lines
                spacing: 6
                ScrollBar.vertical: ScrollBar {}
                delegate: Txt {
                    required property string modelData
                    required property int index
                    color: index < review.notices.length ? win.warning : win.fg
                    width: changes.width-15
                    text: modelData
                    wrapMode: Text.Wrap
                    elide: Text.ElideNone
                    font.family: "monospace"
                    font.pixelSize: 13
                }
                Hint {anchors.centerIn: parent; visible: changes.count===0; text: qsTr("No changes to the original program.")}
            }
            Rule {}
            Hint {
                color: win.warning
                visible: !!win.doc.unnamed || !!win.doc.missing
                text: qsTr("%1 unnamed pins and %2 missing pairs. Unnamed pins can leave gaps in the report.").arg(win.doc.unnamed || 0).arg(win.doc.missing || 0)
            }
            Hint {
                visible: win.hipot
                color: win.warning
                text: qsTr("Wait for button %1    /    Safety switch %2").arg(win.doc.waitForButton ? qsTr("On") : qsTr("Off"))
                      .arg(win.doc.safetySwitch ? qsTr("On") : qsTr("Off")) + "\n"
                      + qsTr("Start settings are unchanged. Check the nets, limits, fixture and safety interlock before use.")
            }
            Hint {
                color: win.doc.exportError ? win.warning : win.muted
                text: win.doc.exportError || (win.standalone ? qsTr("Export saves a new .wir copy. Verify the nets, labels and protection settings on the intended tester.") : qsTr("Export saves a new .txt file locally. Verify the edited program on the station before release."))
            }
            RowLayout {
                Tag {visible: !!win.doc.added; color: win.teal; text: qsTr("%1 new checks").arg(win.doc.added || 0)}
                Item {Layout.fillWidth: true}
                ActionBtn {text: qsTr("Back"); onClicked: review.close()}
                ActionBtn {id: exportButton; objectName: "exportCopy"; text: qsTr("Export copy"); primary: true; enabled: !win.doc.exportError; onClicked: {review.close(); backend.exportCopy()}}
            }
        }
    }
    Panel {
        id: discard
        objectName: "discard"
        ColumnLayout {
            spacing: 14
            width: parent.width
            Heading {text: qsTr("Discard unsaved changes?")}
            Hint {text: qsTr("Your last export and the original file will stay intact.")}
            RowLayout {
                Item {Layout.fillWidth: true}
                ActionBtn {text: qsTr("Keep editing"); primary: true; onClicked: discard.close()}
                ActionBtn {text: qsTr("Discard"); onClicked: {
                    discard.close()
                    if (win.quitting) {win.forceQuit=true; win.close()}
                    else backend.confirmOpen()
                }}
            }
        }
    }
    Panel {
        id: help
        objectName: "help"
        enterButton: closeHelp
        ColumnLayout {
            width: parent.width
            spacing: win.compact ? 6 : 10
            Heading {text: qsTr("Keyboard shortcuts")}
            Repeater {
                model: [["Ctrl + N",qsTr("New resistance program")],["Ctrl + O",qsTr("Open program")],["Ctrl + L",qsTr("Pin names")],
                    ["Ctrl + D",qsTr("Compare programs")],["Ctrl + B",qsTr("Bulk edit")],
                    ["Ctrl + A",qsTr("Select all cells in the matrix")],
                    ["Ctrl / Shift + click",qsTr("Toggle a check or select a rectangle")],
                    ["Ctrl + E",win.loaded ? qsTr("Add measurements") : win.standalone ? qsTr("Edit nets") : qsTr("Edit wires")],
                    ["← ↑ ↓ →",qsTr("Move between checks")],["Enter",qsTr("Apply a dialog or edit a check")],
                    ["Tab / Shift + Tab",qsTr("Next / previous field")],
                    ["Ctrl + Enter",qsTr("Apply standalone net changes")],
                    ["Esc",qsTr("Cancel field edits or close a dialog")],
                    ["Ctrl + Z",qsTr("Undo")],["Ctrl + Shift + Z",qsTr("Redo")],
                    ["Ctrl + S",qsTr("Review & export")],["F1 / Ctrl + ?",qsTr("Keyboard shortcuts")],
                    ["Ctrl + W / Q",qsTr("Close window")]]
                delegate: RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    Txt {Layout.preferredWidth: 180; text: parent.modelData[0]; font.family: "monospace"; color: win.teal}
                    Txt {Layout.fillWidth: true; text: parent.modelData[1]}
                }
            }
            ActionBtn {id: closeHelp; text: qsTr("Close"); Layout.alignment: Qt.AlignRight; onClicked: help.close()}
        }
    }
}
