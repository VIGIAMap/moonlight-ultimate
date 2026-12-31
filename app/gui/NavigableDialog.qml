import QtQuick 2.0
import QtQuick.Controls 2.5

Dialog {
    modal: true
    anchors.centerIn: Overlay.overlay
    padding: 20

    Overlay.modal: Rectangle {
        color: "#C40A0609"
    }

    background: Rectangle {
        radius: 16
        color: (typeof luarTheme !== "undefined") ? luarTheme.bgElevated : "#1A1116"
        border.color: (typeof luarTheme !== "undefined") ? luarTheme.borderStrong : "#4C3542"
        border.width: 1
    }

    onClosed: {
        // We must force focus back to the last item. If we don't,
        // gamepad and keyboard navigation will break after a
        // dialog appears.
        stackView.forceActiveFocus()
    }
}
