import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Panel {
    id: panel
    objectName: "templatePanel"
    onOpened: title.forceActiveFocus()
    height: Math.min(win.height - 98, 550)
    property var titles: []
    property var draft: ({})
    property string removing: ""
    property string message: ""
    signal picked(var input)

    function start(names) {
        draft = names
        titles = backend.pinTemplates()
        removing = message = title.text = ""
        open()
    }
    function saveDraft() {
        const name = title.text.trim()
        message = backend.saveTemplate(name, draft)
        if (message) return
        titles = backend.pinTemplates()
        list.positionViewAtIndex(titles.indexOf(name), ListView.Contain)
        title.text = ""
        message = qsTr("Saved %1.").arg(name)
    }
    function use(name) {
        const input = backend.readTemplate(name)
        if (input.error) {
            message = input.error
            return
        }
        close()
        picked(input)
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: 12
        Heading {text: qsTr("Pin templates")}
        Hint {text: qsTr("Save the names in this dialog as a local pin list. Templates contain no wiring or test settings.")}
        RowLayout {
            Field {
                id: title
                objectName: "templateName"
                Layout.fillWidth: true
                placeholderText: text ? "" : qsTr("New template name")
                maximumLength: 60
                enabled: !panel.removing
                onAccepted: if (save.enabled) panel.saveDraft()
            }
            ActionBtn {
                id: save
                objectName: "saveTemplate"
                text: qsTr("Save template")
                primary: true
                enabled: title.text.trim().length > 0 && !panel.removing
                onClicked: panel.saveDraft()
            }
        }
        Hint {visible: !!panel.message; text: panel.message}
        Rule {}
        ListView {
            id: list
            objectName: "templateList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: panel.titles
            spacing: 5
            ScrollBar.vertical: ScrollBar {}
            delegate: RowLayout {
                id: entry
                required property string modelData
                width: list.width - 14
                Txt {
                    text: entry.modelData
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    elide: Text.ElideNone
                }
                ActionBtn {
                    objectName: "useTemplate-" + entry.modelData
                    text: qsTr("Preview")
                    enabled: !panel.removing
                    onClicked: panel.use(entry.modelData)
                }
                ActionBtn {
                    objectName: "removeTemplate-" + entry.modelData
                    text: qsTr("Remove")
                    enabled: !panel.removing
                    quiet: true
                    onClicked: { panel.message = ""; panel.removing = entry.modelData }
                }
            }
            Hint {anchors.centerIn: parent; visible: !list.count; text: qsTr("No pin templates saved yet.")}
        }
        Rule {}
        RowLayout {
            Layout.fillWidth: true
            Hint {
                text: panel.removing ? qsTr("Delete %1 from this computer?").arg(panel.removing)
                                     : qsTr("Preview a template to match names by physical pin.")
                color: panel.removing ? win.warning : win.muted
            }
            ActionBtn {
                objectName: "closeTemplates"
                text: panel.removing ? qsTr("Cancel") : qsTr("Close")
                onClicked: panel.removing ? panel.removing = "" : panel.close()
            }
            ActionBtn {
                objectName: "confirmRemoval"
                text: qsTr("Delete")
                visible: !!panel.removing
                onClicked: {
                    panel.message = backend.removeTemplate(panel.removing)
                    panel.removing = ""
                    panel.titles = backend.pinTemplates()
                }
            }
        }
    }
}
