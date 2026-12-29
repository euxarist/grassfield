pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui
import "Connect.js" as Connect
import "ConnectApp.js" as ConnectApp

// Connect > Add Phone… (docs/specs/connect.md CN-24; owner decision Q-139): how a phone or a tablet comes to this computer, in three drawn
// steps. The first one is a code that its camera reads, which opens KDE Connect in its store. The phone shows under them as soon as it is
// found, with Pair…; the code to compare opens above this sheet (ConnectPairSheet), which stays for the last step. Once paired, its row leads
// to what it may do (ConnectDeviceSheet), where its text messages wait to be allowed.
Sheet {
    id: root

    // The pane: its reading of the devices, live.
    property ConnectPage page: null
    // ConnectApp.STORES
    property string store: "play"
    // The devices that were paired already when it opened: a phone that is not one of them was just added.
    property var before: []

    // On an iPhone the app carries files and the clipboard only; the rest comes over Bluetooth (ConnectPhoneSheet).
    readonly property bool apple: root.store === "appstore"
    readonly property string here: root.page && root.page.reading !== null && root.page.reading.name !== "" ? root.page.reading.name : ""
    //: Where KDE Connect is: ends "look for KDE Connect %1" and "QR code of KDE Connect %1".
    readonly property string inStore: root.apple ? qsTr("in the App Store") : root.store === "fdroid" ? qsTr("in F-Droid") : qsTr("in Google Play")
    readonly property var phones: root.page ? root.page.devices.filter(d => Connect.handheld(d.kind)) : []
    readonly property var added: root.phones.filter(d => d.pairing === "paired" && root.before.indexOf(d.id) < 0).map(d => d.id)
    readonly property bool waiting: root.added.length === 0 && Connect.nearby(root.phones).length === 0
    // Nothing came in the time that a phone on the same network needs to be found: what may keep it away is said.
    property bool tooLong: false

    signal iphoneRequested

    panelWidth: Tokens.settingsGuideSheetWidth
    title: qsTr("Add a phone or a tablet")
    message: root.apple ? qsTr("On an iPhone, KDE Connect carries files and the clipboard. Notifications, messages and calls come without an app: Add iPhone…") : qsTr("KDE Connect is the free app that speaks with this computer.")
    confirmText: qsTr("Done")
    showCancel: false
    extraButtons: root.apple ? [{id: "iphone", text: qsTr("Add iPhone…")}] : []

    function openFor(store: string): void {
        root.store = ConnectApp.store(store).id;
        root.before = root.page ? root.page.devices.filter(d => d.pairing === "paired").map(d => d.id) : [];
        if (root.page)
            root.page.search();
        root.tooLong = false;
        root.open();
    }

    Timer {
        objectName: "patience"
        interval: Tokens.settingsConnectAdviceMs
        running: root.shown && root.waiting
        onTriggered: root.tooLong = true
    }

    // A sheet that stood above this one closed: the keyboard is back on the button that opened it, or comes here when that row is gone.
    function resume(): void {
        if (!root.shown)
            return;
        for (let i = root.Window.activeFocusItem; i; i = i.parent) {
            if (i === root)
                return;
        }
        root.open();
    }

    onExtra: id => {
        if (id === "iphone") {
            root.close();
            root.iphoneRequested();
        }
    }

    // Built the first time the sheet opens, and kept (Sheet.bodyComponent).
    bodyComponent: Component {
        Column {
            spacing: Tokens.spacingMd

            SegmentedControl {
                objectName: "stores"
                x: PixelGrid.snap((parent.width - width) / 2, pixelRatio)
                accessibleName: qsTr("Store")
                model: ConnectApp.STORES.map(s => ({id: s.id, text: s.name}))
                value: root.store
                onPicked: id => root.store = id
            }

            ConnectSteps {
                objectName: "steps"
                width: parent.width
                steps: [{
                        code: ConnectApp.code(root.store),
                        codeName: qsTr("QR code of KDE Connect %1").arg(root.inStore),
                        text: qsTr("1. Scan this code with the phone’s camera, or look for KDE Connect %1, and install it.").arg(root.inStore)
                    }, {
                        picture: "choose",
                        text: root.here !== "" ? qsTr("2. Open it on the same network as this computer, and choose “%1”. Pair if both show the same code.").arg(root.here) : qsTr("2. Open it on the same network as this computer, and choose this computer. Pair if both show the same code.")
                    }, root.apple ? {
                        picture: "open",
                        text: qsTr("3. Keep it open while something is on its way: an iPhone pauses it soon after you leave it.")
                    } : {
                        picture: "allow",
                        text: qsTr("3. On the phone, allow KDE Connect what you want to have here: notifications, messages, files.")
                    }]
            }

            SettingsGroup {
                Repeater {
                    model: root.page ? root.page.pairedDevices : null

                    delegate: SettingsRow {
                        id: mine

                        required property string device
                        required property string name
                        required property string kind

                        objectName: "added-" + mine.device
                        visible: root.added.indexOf(mine.device) >= 0
                        title: mine.name
                        subtitle: qsTr("Paired with this computer")
                        symbol: Connect.glyph(mine.kind)

                        Button {
                            objectName: "may-" + mine.device
                            push: true
                            text: qsTr("What It May Do…")
                            Accessible.name: qsTr("What %1 may do").arg(mine.name)
                            onClicked: root.page.deviceRequested(mine.device)
                        }
                    }
                }

                Repeater {
                    model: root.page ? root.page.nearbyDevices : null

                    delegate: ConnectNearbyRow {
                        id: near
                        objectName: "found-" + near.device
                        visible: Connect.handheld(near.kind)
                        onPairRequested: root.page.pairRequested(near.device)
                    }
                }

                SettingsRow {
                    objectName: "waiting"
                    visible: root.waiting
                    title: qsTr("Waiting for a phone or a tablet")
                    subtitle: root.tooLong ? qsTr("Nothing yet. The device has to be on the same network as this computer, not on a guest network or behind a VPN. Otherwise, choose Done, then Add Address…") : ""
                    Spinner {
                        visible: root.shown && root.waiting
                    }
                }
            }
        }
    }
}
