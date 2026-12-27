import QtQuick
import QtQuick.Controls

Popup {
    id: dialog
    // Only the foremost dialog can accept. Text fields and dropdowns handle
    // their own Enter keys, and destructive prompts have no default action.
    property Item enterButton: null
    Shortcut {
        sequences: ["Return", "Enter"]
        autoRepeat: false
        enabled: dialog.opened && dialog.activeFocus && !!dialog.enterButton
                 && dialog.enterButton.visible && dialog.enterButton.enabled
                 && !(win.activeFocusItem instanceof TextInput)
                 && !(win.activeFocusItem instanceof TextEdit)
                 && !(win.activeFocusItem instanceof ComboBox)
                 && !(win.activeFocusItem instanceof Button && win.activeFocusItem.activeFocusOnTab
                      && (win.activeFocusItem.focusReason === Qt.TabFocusReason ||
                          win.activeFocusItem.focusReason === Qt.BacktabFocusReason))
        onActivated: dialog.enterButton.clicked()
    }
    modal: true
    focus: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(win.width-56,620)
    padding: 24
    closePolicy: Popup.CloseOnEscape
    background: Rectangle {color: win.surface; radius: theme.radius; border.color: win.edge}
    Overlay.modal: Rectangle {color: "#97000000"}
    contentItem.LayoutMirroring.enabled: win.rtl
    contentItem.LayoutMirroring.childrenInherit: true
}
