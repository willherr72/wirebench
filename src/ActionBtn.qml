import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

Button {
    id: btn
    property bool primary: false
    property bool quiet: false
    implicitWidth: Math.max(36, implicitContentWidth + 2 * horizontalPadding)
    implicitHeight: 36
    topInset: 0
    bottomInset: 0
    horizontalPadding: 15
    leftPadding: horizontalPadding
    rightPadding: horizontalPadding
    hoverEnabled: true
    Keys.onPressed: event => {
        if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) &&
                (focusReason === Qt.TabFocusReason || focusReason === Qt.BacktabFocusReason)) {
            event.accepted = true
            if (!event.isAutoRepeat) btn.clicked()
        }
    }
    opacity: enabled ? 1 : 0.4
    Material.roundedScale: theme.radius
    background: Rectangle {
        radius: Math.min(theme.radius,6)
        color: btn.primary ? win.accent : Qt.alpha(win.fg, btn.hovered ? 0.13 : btn.quiet ? 0 : 0.06)
        border.width: btn.primary || btn.quiet ? 0 : 1
        border.color: win.edge
        opacity: btn.down ? 0.75 : 1
    }
    contentItem: Txt {
        text: btn.text
        font.weight: Font.DemiBold
        color: btn.primary ? theme.accentForeground : win.fg
        horizontalAlignment: Text.AlignHCenter
    }
}
