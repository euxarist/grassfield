pragma ComponentBehavior: Bound
import qs.platform
import qs.services
import QtQuick
import QtQuick.Window
import Grassfield.Ui
import "../services/PopupKinds.js" as PopupKinds

// Keyboard Shortcuts (Super+/, the Grassfield menu; docs/specs/shortcuts.md): every key of the session, by group, with a search
// field. The compositor gives the keys it really has, named as they are printed on the keyboard in use, with the person's own changes
// (Settings > Keyboard, ADR-0097), so the sheet cannot name a key that does nothing or something else. Beside them, the shortcuts of the app
// in front, read in its own menus through the menu bridge (cahier des charges R-6.14.11, ADR-0079 section 6); an app that exports no menu
// shares none, and the sheet says so. It runs nothing and watches no key: the overlay gives it the keyboard as to any popup.
Dialog {
    id: root

    title: qsTr("Keyboard Shortcuts")
    message: qsTr("Super with a letter is the command of the app in front: Super+S saves, Super+F finds.")
        + (root.appName !== "" && !list.paired ? " " + qsTr("%1 does not share its shortcuts.").arg(root.appName) : "")
    sheet: true
    panelWidth: list.paired ? Math.min(Tokens.panelShortcutsWideWidth, root.Window.width - 2 * Tokens.panelPopupMargin) : Tokens.panelShortcutsWidth
    onRejected: Popups.close()

    readonly property string appName: MenuBridge.menus.length > 0 ? Apps.nameFor(MenuBridge.windowAppId) : Compositor.frontAppId !== "" ? Apps.nameFor(Compositor.frontAppId) : ""

    SessionKeys {
        id: session
    }

    // An application may fill a menu only once it is about to show (AboutToShow): each title's, as the bar does for the titles in its
    // overflow menu.
    Component.onCompleted: {
        for (const menu of MenuBridge.menus)
            MenuBridge.aboutToShow(menu.dbusId);
    }

    // What the sheet is tall without its list (constant once laid out): the list gives way on a small screen, the sheet stays
    // between the menu bar and the bottom edge.
    property real chrome: 0
    onHeightChanged: root.chrome = root.height - list.listHeight

    content: [
        ShortcutList {
            id: list
            listHeight: PopupKinds.listRoom({wanted: Tokens.panelShortcutsListHeight, least: Tokens.menuItemHeight * 4, output: root.Window.height > 0 ? root.Window.height : Infinity, bar: Tokens.menubarHeight, margin: Tokens.panelPopupMargin, chrome: root.chrome})
            width: parent.width
            focus: true
            waiting: !session.answered
            shortcuts: session.list
            appName: root.appName
            appRows: MenuBridge.shortcutRows(MenuBridge.revision).map(r => ({group: r.group, title: r.text, keys: [r.keys]}))
        }
    ]

    buttons: [
        Button {
            text: qsTr("Done")
            primary: true
            onClicked: Popups.close()
        }
    ]
}
