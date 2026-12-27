import QtQuick
import QtQuick.Controls

TextField {
    id: field
    implicitHeight: 39
    topPadding: 4
    bottomPadding: 4
    leftPadding: 10
    rightPadding: 10
    font.pixelSize: 15
    font.family: "monospace"
    selectByMouse: true
    Keys.onPressed: event => {
        if (event.isAutoRepeat && (event.key === Qt.Key_Return || event.key === Qt.Key_Enter))
            event.accepted = true
    }
    color: win.fg
    background: Rectangle {
        color: win.color
        radius: Math.min(4,theme.radius)
        border.color: field.activeFocus ? win.accent : win.edge
    }
    onActiveFocusChanged: if (activeFocus) selectAll()
}
