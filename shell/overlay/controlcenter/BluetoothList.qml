pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui
import qs.services
import qs.overlay.controlcenter
import "Model.js" as Model

// Expanded Bluetooth section (CC2): paired devices, connect / disconnect, battery when exposed.
Column {
    id: root

    // A row's height in whole device pixels (panel.ccRowHeight 34 is 42.5 at 1.25; PixelGrid, ADR-0073; UI audit of 2026-12-12, P9).
    readonly property real rowHeight: PixelGrid.snapUp(Tokens.panelCcRowHeight, PixelGrid.ratio(Window.window, Screen.devicePixelRatio))

    width: parent ? parent.width : implicitWidth
    spacing: Tokens.spacingXs

    // The list's state in the shared form (StateMessage); pairing happens in Settings, so the empty list says where.
    StateMessage {
        objectName: "bluetoothState"
        width: parent.width
        leading: true
        visible: !BluetoothState.available || !BluetoothState.enabled || BluetoothState.devices.length === 0
        text: !BluetoothState.available ? qsTr("Bluetooth is not available")
            : !BluetoothState.enabled ? qsTr("Bluetooth is off") : qsTr("No paired devices")
        detail: BluetoothState.available && BluetoothState.enabled ? qsTr("Pair a device in Bluetooth Settings.") : ""
    }

    ListView {
        id: list
        // Stops at its ends, as every scrolling view of Grassfield (UI audit of 2026-12-12, M10: no bounce here alone).
        boundsBehavior: Flickable.StopAtBounds
        width: parent.width
        height: Math.min(contentHeight, Tokens.panelCcListMaxRows * root.rowHeight)
        clip: true
        interactive: contentHeight > height
        visible: BluetoothState.enabled
        model: BluetoothState.devices

        delegate: ListRow {
            required property var modelData

            width: list.width
            text: modelData.name
            trailing: modelData.connected ? (Model.batteryText(modelData.battery) !== "" ? Model.batteryText(modelData.battery) : qsTr("Connected")) : ""
            selected: modelData.connected
            accessibleName: [modelData.name, modelData.connected ? qsTr("connected") : qsTr("not connected"), Model.batteryText(modelData.battery)].filter(s => s !== "").join(", ")
            onActivated: BluetoothState.toggleDevice(modelData)
        }
    }

    SettingsRow {
        section: "bluetooth"
        text: qsTr("Bluetooth Settings…")
    }
}
