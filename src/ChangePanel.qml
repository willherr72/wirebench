import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The same before/after view serves read-only comparisons and bulk previews.
Panel {
    id: panel
    objectName: "changePanel"
    enterButton: bulk ? applyBulk : closeButton
    width: Math.min(win.width - 48, 1050)
    height: Math.min(win.height - 56, 720)
    property var result: ({})
    property bool bulk: false
    property int category: 0
    signal confirmed()
    readonly property var groups: [
        {label: qsTr("Checks"), data: result.values || []},
        {label: qsTr("Pin names"), data: result.names || []},
        {label: qsTr("Step labels"), data: result.codes || []},
        {label: qsTr("Other"), data: result.other || []}
    ]
    function show(data, editing) {
        result = data
        bulk = editing
        category = Math.max(0, groups.findIndex(g => g.data.length > 0))
        open()
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: 12
        RowLayout {
            Layout.fillWidth: true
            Heading {
                Layout.fillWidth: true
                text: panel.bulk ? qsTr("Review bulk edit") : qsTr("Compare programs")
            }
            Tag {
                color: panel.bulk || panel.result.identical ? win.teal : win.warning
                text: panel.bulk ? qsTr("%1 new   /   %2 changed").arg(panel.result.added || 0).arg(panel.result.updated || 0)
                                 : panel.result.identical ? qsTr("Identical files") : qsTr("Files differ")
            }
        }
        Hint {
            text: panel.bulk ? panel.result.updated ? qsTr("Any Learn placeholders will be replaced across the program. One undo reverses the entire edit.")
                                                    : qsTr("A dash marks an empty cell. Existing measurements stay unchanged.")
                             : panel.result.scope || ""
        }
        RowLayout {
            spacing: 8
            Repeater {
                model: panel.groups
                delegate: ActionBtn {
                    required property var modelData
                    required property int index
                    objectName: "group-" + index
                    visible: !panel.bulk || index === 0 || index === 2
                    text: modelData.label + "   " + modelData.data.length
                    enabled: modelData.data.length > 0
                    primary: panel.category === index && enabled
                    horizontalPadding: 12
                    onClicked: panel.category = index
                }
            }
        }
        Rule {}
        RowLayout {
            Layout.rightMargin: 16
            spacing: 14
            Tag {Layout.preferredWidth: 155; text: qsTr("Item")}
            Txt {
                Layout.fillWidth: true; Layout.preferredWidth: 1
                text: panel.bulk ? qsTr("Current") : qsTr("Reference   %1").arg(panel.result.reference || "")
                font.weight: Font.DemiBold; color: win.muted; elide: Text.ElideMiddle
                ToolTip.visible: beforeHover.hovered
                ToolTip.text: text
                HoverHandler {id: beforeHover}
            }
            Txt {
                Layout.fillWidth: true; Layout.preferredWidth: 1
                text: panel.bulk ? qsTr("Proposed") : qsTr("Draft   %1").arg(panel.result.current || "")
                font.weight: Font.DemiBold; color: win.teal; elide: Text.ElideMiddle
                ToolTip.visible: afterHover.hovered
                ToolTip.text: text
                HoverHandler {id: afterHover}
            }
        }
        ListView {
            id: changes
            objectName: "comparisonRows"
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: panel.groups[panel.category].data
            onModelChanged: positionViewAtBeginning()
            clip: true
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                id: change
                required property int index
                required property var modelData
                width: changes.width - 12
                height: Math.max(38, row.implicitHeight + 16)
                color: index % 2 ? Qt.alpha(win.fg, 0.04) : "transparent"
                RowLayout {
                    id: row
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - 4
                    spacing: 14
                    Txt {
                        Layout.preferredWidth: 155; font.family: "monospace"; font.pixelSize: 13
                        wrapMode: Text.Wrap; elide: Text.ElideNone; text: change.modelData.field
                    }
                    Repeater {
                        model: [change.modelData.before, change.modelData.after]
                        delegate: Txt {
                            required property int index
                            required property string modelData
                            Layout.fillWidth: true; Layout.preferredWidth: 1
                            font.family: "monospace"; font.pixelSize: 13
                            wrapMode: Text.Wrap; elide: Text.ElideNone
                            text: modelData || "—"
                            color: !modelData ? win.warning : index === 0 ? win.muted : win.teal
                        }
                    }
                }
            }
            Hint {
                visible: changes.count === 0
                anchors.centerIn: parent
                width: parent.width - 30
                horizontalAlignment: Text.AlignHCenter
                text: panel.result.identical ? qsTr("No differences.") :
                      qsTr("The compared fields match. Other file content or formatting differs.")
            }
        }
        Rule {}
        RowLayout {
            Hint {visible: !panel.bulk; text: qsTr("Read-only comparison. A dash means the item or name is absent.")}
            Hint {visible: panel.bulk; text: qsTr("Enter to apply   /   Esc to go back")}
            ActionBtn {
                id: closeButton
                objectName: "closeComparison"
                text: panel.bulk ? qsTr("Back") : qsTr("Close")
                onClicked: panel.close()
            }
            ActionBtn {
                id: applyBulk
                objectName: "confirmBulk"
                primary: true
                visible: panel.bulk
                text: qsTr("Apply to %1 checks").arg(panel.groups[0].data.length)
                onClicked: panel.confirmed()
            }
        }
    }
}
