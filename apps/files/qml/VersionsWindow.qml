pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui
import "Versions.js" as Versions

// Previous Versions (owner decision Q-129, ADR-0104; docs/specs/files.md "Previous versions"): an item as the backups have it. The
// dates are dashes on the horizon line, the past at the start; the picture of a file, or what a folder held, with the items that
// are gone; and the version comes back beside the current one, or in its place with the current one in the Trash first.
// FilesApp.versions (src/itemversions.h) answers; this window changes nothing itself.
Window {
    id: root

    required property var app
    // The item: its path (ItemVersions.pathOf), its name and its icon as Files shows them.
    required property string path
    property string name: ""
    property string iconName: ""
    // Opened by the browser window that owns this one.
    property var browser: null

    readonly property var source: root.app.versions
    property real pixelRatio: PixelGrid.ratio(root, Screen.devicePixelRatio)
    readonly property real hairline: PixelGrid.stroke(Tokens.appsBorderWidth, pixelRatio)

    // The versions, newest first; the one shown; the places and why one did not answer.
    property var versions: []
    property var destinations: []
    property int index: 0
    property bool looking: true
    property string reason: ""
    readonly property var version: root.versions[root.index] ?? null
    readonly property var place: Versions.source(root.version, root.destinations)
    readonly property bool isFolder: root.version !== null && root.version.type === "dir"

    // Inside a folder: the way down from the item, what is there, and the item picked (-1: the folder itself).
    property var inside: []
    property var items: []
    property bool reading: false
    property string itemsReason: ""
    property int picked: -1
    readonly property var pickedItem: root.items[root.picked] ?? null

    // What the buttons act on: the item, or what is picked in the folder. `target`: where it goes; `from`: where it is in the backup.
    readonly property var way: root.inside.concat(root.pickedItem ? [root.pickedItem.name] : [])
    readonly property string target: Versions.join(root.path, root.way)
    readonly property string from: root.place ? Versions.join(root.place.path, root.way) : ""
    readonly property bool onFolder: root.pickedItem ? root.pickedItem.folder : root.isFolder
    readonly property bool onHome: root.target === root.app.homePath
    // Nothing of that name is there now: it only has to come back.
    property int revision: 0
    readonly property bool gone: {
        void root.revision;
        return !root.source.present(root.target);
    }
    readonly property bool same: root.version !== null && root.version.current === true && !root.gone

    property bool working: false
    property string message: ""
    property bool messageBad: false
    property string restored: ""

    // The copy taken out of the backup to look at (for `from`), and its picture.
    property string file: ""
    property string picture: ""
    property bool taking: false
    property bool glanceNext: false

    // The requests under way, by number.
    property int versionsId: 0
    property int itemsId: 0
    property int takeId: 0
    property int pictureId: 0
    property int putId: 0

    title: qsTr("Previous Versions of “%1”").arg(DisplayName.text(root.name))
    width: Tokens.filesVersionsWindowWidth
    height: Tokens.filesVersionsWindowHeight
    minimumWidth: Tokens.filesVersionsWindowWidth
    minimumHeight: Tokens.filesVersionsWindowHeight
    color: Appearance.windowFill
    visible: true

    onClosing: {
        for (const id of [root.versionsId, root.itemsId, root.takeId, root.pictureId])
            root.source.cancel(id);
        Qt.callLater(root.destroy);
    }

    Component.onCompleted: {
        root.look();
        panel.forceActiveFocus();
    }

    Shortcut {
        sequences: [StandardKey.Close]
        enabled: root.app.focusWindow === root
        onActivated: root.close()
    }

    // "today, 14:05", "yesterday, 14:05", or the date and the time.
    function when(ms: double): string {
        const d = new Date(ms);
        const time = d.toLocaleTimeString(Qt.locale(), Locale.ShortFormat);
        const day = new Date();
        if (d.toDateString() === day.toDateString())
            return qsTr("today, %1").arg(time);
        day.setDate(day.getDate() - 1);
        if (d.toDateString() === day.toDateString())
            return qsTr("yesterday, %1").arg(time);
        return qsTr("%1, %2", "a date, a time").arg(d.toLocaleDateString(Qt.locale(), Locale.LongFormat)).arg(time);
    }

    function capital(text: string): string {
        return text.charAt(0).toLocaleUpperCase() + text.substring(1);
    }

    // Why something did not work (the reasons of docs/specs/backup.md).
    function because(code: string): string {
        switch (code) {
        case "absent":
            return qsTr("Its disk isn’t connected.");
        case "missing":
        case "none":
            return qsTr("The backups are no longer there.");
        case "other":
            return qsTr("There are other backups there now.");
        case "offline":
            return qsTr("The server doesn’t answer.");
        case "login":
        case "hostkey":
            return qsTr("The server refused the connection.");
        case "certificate":
            return qsTr("The certificate of the server can’t be trusted.");
        case "vault":
        case "key":
            return qsTr("The Vault didn’t give the key of the backups. Unlock it and try again.");
        case "busy":
            return qsTr("Another computer or program is using these backups. Try again in a moment.");
        case "full":
            return qsTr("There isn’t enough space on this disk.");
        case "readonly":
            return qsTr("This folder can’t be written to.");
        case "homefull":
            return qsTr("There isn’t enough space on this computer’s disk.");
        case "kept":
            return qsTr("The Vault or the settings of the backups are in this folder, so it can only come back beside the current one.");
        case "trash":
            return qsTr("The current version can’t go to the Trash, so nothing was replaced.");
        case "outside":
            return qsTr("This item isn’t in your home folder, so the backups don’t have it.");
        case "program":
        case "rclone":
            return qsTr("A program that backups need isn’t installed.");
        case "state":
            return qsTr("The settings of the backups cannot be read.");
        }
        return qsTr("Something went wrong. Try again in a moment.");
    }

    function look(): void {
        root.looking = true;
        root.reason = "";
        root.versionsId = root.source.versions(root.path);
        if (root.versionsId === 0) {
            root.looking = false;
            root.reason = "failed";
        }
    }

    // Shows a version; a folder stays open at the same place.
    function show(index: int): void {
        if (index < 0 || index >= root.versions.length || root.working)
            return;
        root.index = index;
        root.message = "";
        if (root.isFolder)
            root.read();
        else
            root.takeForPicture();
    }

    function drop(): void {
        root.source.cancel(root.takeId);
        root.source.cancel(root.pictureId);
        root.takeId = 0;
        root.pictureId = 0;
        root.taking = false;
        root.glanceNext = false;
        root.file = "";
        root.picture = "";
    }

    function read(): void {
        root.drop();
        root.source.cancel(root.itemsId);
        root.picked = -1;
        root.items = [];
        root.itemsReason = "";
        root.reading = root.place !== null;
        if (root.place)
            root.itemsId = root.source.contents(root.place.destination, root.place.snapshot, Versions.join(root.place.path, root.inside), Versions.join(root.path, root.inside));
    }

    function pick(row: int): void {
        root.drop();
        root.picked = row;
        root.message = "";
    }

    function enter(row: int): void {
        const item = root.items[row];
        if (!item || !item.folder || root.working)
            return;
        root.inside = root.inside.concat([item.name]);
        root.message = "";
        root.read();
    }

    function leave(): void {
        if (root.inside.length === 0 || root.working)
            return;
        root.inside = root.inside.slice(0, -1);
        root.message = "";
        root.read();
    }

    function take(): void {
        if (!root.place || root.taking)
            return;
        root.taking = true;
        root.takeId = root.source.take(root.place.destination, root.place.snapshot, root.from);
    }

    // A file's picture comes by itself while the file is small; a large one waits until it is asked for.
    function takeForPicture(): void {
        root.drop();
        if (root.version && root.version.type === "file" && root.version.size <= root.source.pictureBytes)
            root.take();
    }

    function glance(): void {
        if (root.onFolder || !root.version || root.working)
            return;
        if (root.file !== "") {
            root.app.glance([root.source.urlOf(root.file)]);
            return;
        }
        root.glanceNext = true;
        root.take();
    }

    readonly property bool restorable: root.version !== null && !root.working && !root.same && !root.onHome && root.from !== ""

    function restore(replace: bool): void {
        if (!root.restorable || (replace && root.gone))
            return;
        root.message = "";
        root.restored = "";
        root.working = true;
        root.putId = root.source.put({destination: root.place.destination, snapshot: root.place.snapshot, path: root.from, target: root.target,
                                      taken: root.version.taken, mode: replace ? "replace" : "beside"});
    }

    function showRestored(): void {
        if (root.browser)
            root.browser.revealFile(root.source.urlOf(root.restored), root.source.urlOf(Versions.parentOf(root.restored)));
    }

    Connections {
        target: root.source

        function onAnswered(id: int, answer: var): void {
            const ok = answer.ok === true;
            switch (id) {
            case 0:
                return;
            case root.versionsId:
                root.looking = false;
                root.destinations = answer.destinations ?? [];
                root.versions = ok ? answer.versions ?? [] : [];
                root.reason = ok ? "" : answer.reason ?? "failed";
                if (root.versions.length > 0)
                    root.show(Versions.firstShown(root.versions));
                return;
            case root.itemsId:
                root.reading = false;
                root.items = ok ? answer.items ?? [] : [];
                root.itemsReason = ok ? "" : answer.reason ?? "failed";
                return;
            case root.takeId:
                root.taking = false;
                if (!ok) {
                    if (root.glanceNext) {
                        root.messageBad = true;
                        root.message = root.because(answer.reason ?? "failed");
                    }
                    root.glanceNext = false;
                    return;
                }
                root.file = answer.file;
                root.pictureId = root.source.picture(root.file);
                if (root.glanceNext) {
                    root.glanceNext = false;
                    root.app.glance([root.source.urlOf(root.file)]);
                }
                return;
            case root.pictureId:
                if (ok)
                    root.picture = answer.picture;
                return;
            case root.putId:
                root.working = false;
                root.revision++;
                root.messageBad = !ok;
                if (!ok) {
                    root.message = root.because(answer.reason ?? "failed");
                    return;
                }
                root.restored = answer.path;
                {
                    const back = DisplayName.text(Versions.nameOf(answer.path));
                    root.message = answer.trashed === true ? qsTr("“%1” is back. The version it replaces is in the Trash.").arg(back)
                                 : answer.path === root.target ? qsTr("“%1” is back.").arg(back)
                                 : qsTr("The version is beside the current one: “%1”.").arg(back);
                    // What is there now has changed: the list's "No longer there", and which version is the current one.
                    if (root.isFolder) {
                        const now = root.items.slice();
                        for (let i = 0; i < now.length; i++)
                            now[i] = Object.assign({}, now[i], {missing: !root.source.present(Versions.join(root.path, root.inside.concat([now[i].name])))});
                        const kept = root.picked;
                        root.items = now;
                        root.picked = kept;
                    } else if (answer.path === root.target) {
                        root.versions = root.versions.map((v, i) => Object.assign({}, v, {current: i === root.index}));
                    }
                }
                return;
            }
        }
    }

    property string gfChromeRole: "info"

    UnifiedToolbar {
        id: chrome
        width: parent.width
        window: root
        style: "titlebar"
        title: root.title
        doubleClickAction: root.app.titlebarDoubleClick
        canMinimize: root.app.canMinimize
    }

    component Line: Text {
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        lineHeightMode: Text.FixedHeight
        lineHeight: Tokens.typographyCaptionLineHeight
        color: Appearance.windowSecondary
        font.family: Appearance.fontFamily
        font.pixelSize: Tokens.typographyCaptionSize
    }

    FocusScope {
        id: panel
        anchors.fill: parent
        anchors.topMargin: chrome.height
        focus: true
        Accessible.role: Accessible.Dialog
        Accessible.name: root.title

        Keys.onPressed: event => {
            event.accepted = true;
            switch (event.key) {
            case Qt.Key_Escape:
                root.close();
                return;
            case Qt.Key_Left:
                root.show(root.index + 1);
                return;
            case Qt.Key_Right:
                root.show(root.index - 1);
                return;
            case Qt.Key_Space:
                root.glance();
                return;
            case Qt.Key_Backspace:
                root.leave();
                return;
            case Qt.Key_Up:
            case Qt.Key_Down:
                if (root.isFolder && root.items.length > 0) {
                    list.forceActiveFocus(Qt.TabFocusReason);
                    root.pick(Math.max(0, Math.min(root.items.length - 1, root.picked + (event.key === Qt.Key_Up ? -1 : 1))));
                    list.positionViewAtIndex(root.picked, ListView.Contain);
                }
                return;
            case Qt.Key_Return:
            case Qt.Key_Enter:
                if (list.activeFocus && root.pickedItem && root.pickedItem.folder)
                    root.enter(root.picked);
                else
                    root.restore(false);
                return;
            }
            event.accepted = false;
        }

        // Looking, nothing found, or why nothing can be shown.
        StateMessage {
            objectName: "versionsState"
            anchors.fill: parent
            visible: root.version === null
            busy: root.looking
            alert: root.reason !== ""
            glyph: root.looking ? "" : "clock"
            text: root.looking ? qsTr("Looking in the backups…") : root.reason !== "" ? qsTr("The versions can’t be shown") : qsTr("No previous version")
            detail: {
                if (root.looking)
                    return "";
                if (root.reason !== "")
                    return root.because(root.reason);
                const silent = Versions.silent(root.destinations);
                return silent.length > 0 ? silent.map(d => qsTr("“%1” can’t be read now. %2").arg(d.name).arg(root.because(d.reason))).join(" ")
                                         : qsTr("The backups don’t have this item yet, or it is in a folder they leave out.");
            }
            actionText: root.looking ? "" : qsTr("Try Again")
            onActionTriggered: root.look()
        }

        Column {
            id: head
            visible: root.version !== null
            x: Tokens.spacingLg
            y: Tokens.spacingLg
            width: parent.width - 2 * x
            spacing: Tokens.spacingXs

            Text {
                objectName: "versionsDate"
                textFormat: Text.PlainText
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                lineHeightMode: Text.FixedHeight
                lineHeight: Tokens.typographyTitleLineHeight
                text: root.version ? root.capital(root.when(root.version.taken)) : ""
                color: Appearance.colors.text
                font.family: Appearance.fontFamily
                font.pixelSize: Tokens.typographyTitleSize
                font.weight: Tokens.typographyTitleWeight
                Accessible.role: Accessible.Heading
                Accessible.name: text
            }

            Line {
                objectName: "versionsDetail"
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: {
                    if (!root.version)
                        return "";
                    if (root.isFolder)
                        return qsTr("The folder as it was at that time");
                    const what = qsTr("Last changed: %1 · %2", "a date, a size").arg(root.when(root.version.modified)).arg(root.app.formatSize(root.version.size));
                    return root.same ? qsTr("The same as the current version") + " · " + root.app.formatSize(root.version.size) : what;
                }
            }
        }

        // A file: its picture, else its type's icon.
        Item {
            id: pictureBox
            objectName: "versionsPicture"
            visible: root.version !== null && !root.isFolder
            anchors.top: head.bottom
            anchors.bottom: foot.top
            anchors.topMargin: Tokens.spacingMd
            anchors.bottomMargin: Tokens.spacingMd
            x: Tokens.spacingLg
            width: parent.width - 2 * x
            Accessible.role: Accessible.Graphic
            Accessible.name: qsTr("Preview of “%1”").arg(DisplayName.text(root.name))

            Image {
                id: big
                anchors.centerIn: parent
                width: Math.min(parent.width, implicitWidth)
                height: Math.min(parent.height, implicitHeight)
                source: root.picture
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                visible: status === Image.Ready
            }

            FileIcon {
                anchors.centerIn: parent
                visible: !big.visible
                size: Math.min(parent.width, parent.height, Tokens.filesGalleryIconSize)
                iconName: root.iconName
            }

            Spinner {
                anchors.right: parent.right
                anchors.top: parent.top
                visible: root.taking
                running: root.taking
                Accessible.name: qsTr("Reading this version")
            }
        }

        // A folder: what it held, and the way back up.
        Item {
            visible: root.isFolder
            anchors.top: head.bottom
            anchors.bottom: foot.top
            anchors.topMargin: Tokens.spacingMd
            anchors.bottomMargin: Tokens.spacingMd
            x: Tokens.spacingLg
            width: parent.width - 2 * x

            Row {
                id: trail
                width: parent.width
                height: visible ? up.implicitHeight + Tokens.spacingXs : 0
                visible: root.inside.length > 0
                spacing: Tokens.spacingSm

                ToolButton {
                    id: up
                    objectName: "versionsUp"
                    navigation: "back"
                    compact: true
                    accessibleName: qsTr("Back to the Enclosing Folder")
                    enabled: !root.working
                    onClicked: root.leave()
                }

                ElidedText {
                    objectName: "versionsTrail"
                    width: parent.width - up.width - parent.spacing
                    anchors.verticalCenter: up.verticalCenter
                    textFormat: Text.PlainText
                    elide: Text.ElideMiddle
                    text: [root.name].concat(root.inside).map(n => DisplayName.text(n)).join(" › ")
                    color: Appearance.colors.text
                    font.family: Appearance.fontFamily
                    font.pixelSize: Tokens.typographyBodySize
                }
            }

            Rectangle {
                anchors.fill: parent
                anchors.topMargin: trail.height
                radius: Tokens.radiusControl
                color: Appearance.colors.windowBackground
                border.width: root.hairline
                border.color: Appearance.withAlpha(Appearance.colors.separator, Appearance.separatorOpacity)

                StateMessage {
                    objectName: "versionsFolderState"
                    anchors.fill: parent
                    visible: root.items.length === 0
                    busy: root.reading
                    text: root.reading ? qsTr("Reading this folder…") : root.itemsReason !== "" ? root.because(root.itemsReason) : qsTr("Nothing here at that time")
                }

                ListView {
                    id: list
                    objectName: "versionsList"
                    anchors.fill: parent
                    anchors.margins: Tokens.spacingXs
                    visible: root.items.length > 0
                    clip: true
                    model: root.items
                    boundsBehavior: Flickable.StopAtBounds
                    activeFocusOnTab: true
                    keyNavigationEnabled: false // the panel's keys
                    Accessible.role: Accessible.List
                    Accessible.name: qsTr("Items of the folder")

                    delegate: Item {
                        id: row
                        required property var modelData
                        required property int index
                        readonly property bool chosen: row.index === root.picked
                        width: list.width
                        height: Tokens.sidebarRowHeight
                        Accessible.role: Accessible.ListItem
                        Accessible.name: DisplayName.text(row.modelData.name) + (row.modelData.missing ? ", " + note.text : "")
                        Accessible.selected: row.chosen
                        Accessible.focused: row.chosen && list.activeFocus
                        Accessible.onPressAction: root.pick(row.index)

                        SidebarRow {
                            id: plate
                            anchors.fill: parent
                            selected: row.chosen
                            hovered: hover.hovered
                        }

                        FileIcon {
                            id: icon
                            x: Tokens.spacingSm
                            anchors.verticalCenter: parent.verticalCenter
                            size: Tokens.filesListIconSize
                            overAccent: plate.accented
                            iconName: row.modelData.icon
                            isDir: row.modelData.folder
                        }

                        ElidedText {
                            anchors.left: icon.right
                            anchors.leftMargin: Tokens.spacingSm
                            anchors.right: note.left
                            anchors.rightMargin: Tokens.spacingSm
                            anchors.verticalCenter: parent.verticalCenter
                            textFormat: Text.PlainText
                            elide: Text.ElideMiddle
                            text: DisplayName.text(row.modelData.name)
                            color: plate.textColor
                            font.family: Appearance.fontFamily
                            font.pixelSize: Tokens.typographyBodySize
                        }

                        Text {
                            id: note
                            anchors.right: parent.right
                            anchors.rightMargin: Tokens.spacingSm
                            anchors.verticalCenter: parent.verticalCenter
                            textFormat: Text.PlainText
                            text: row.modelData.missing ? qsTr("No longer there") : row.modelData.folder ? "" : root.app.formatSize(row.modelData.size)
                            color: plate.secondaryColor
                            font.family: Appearance.fontFamily
                            font.pixelSize: Tokens.typographyCaptionSize
                        }

                        HoverHandler {
                            id: hover
                        }

                        TapHandler {
                            longPressThreshold: 0
                            onTapped: {
                                list.forceActiveFocus(Qt.MouseFocusReason);
                                root.pick(row.index);
                            }
                            onDoubleTapped: row.modelData.folder ? root.enter(row.index) : root.glance()
                        }
                    }

                    ScrollBar.vertical: ScrollBar {}

                    KeyFocus {
                        id: listFocus
                    }
                }

                FocusRing {
                    shapeRadius: parent.radius
                    visible: listFocus.active
                }
            }
        }

        Column {
            id: foot
            visible: root.version !== null
            x: Tokens.spacingLg
            width: parent.width - 2 * x
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Tokens.spacingLg
            spacing: Tokens.spacingSm

            // The dates: the past at the start of the line.
            Item {
                id: timeline
                readonly property var line: Versions.dashes(root.versions.length, root.index, Tokens.filesVersionsDashes)
                width: parent.width
                height: older.implicitHeight

                ToolButton {
                    id: older
                    objectName: "versionsOlder"
                    anchors.right: dates.left
                    anchors.rightMargin: Tokens.spacingSm
                    navigation: "back"
                    accessibleName: qsTr("Older Version")
                    visible: root.versions.length > 1
                    enabled: root.index < root.versions.length - 1 && !root.working
                    onClicked: root.show(root.index + 1)
                }

                HorizonPager {
                    id: dates
                    objectName: "versionsDates"
                    anchors.centerIn: parent
                    label: qsTr("Version")
                    count: timeline.line.count
                    current: timeline.line.current
                    onPicked: i => root.show(Versions.indexOfDash(root.versions.length, timeline.line.from, i))
                }

                ToolButton {
                    objectName: "versionsNewer"
                    anchors.left: dates.right
                    anchors.leftMargin: Tokens.spacingSm
                    navigation: "forward"
                    accessibleName: qsTr("Newer Version")
                    visible: root.versions.length > 1
                    enabled: root.index > 0 && !root.working
                    onClicked: root.show(root.index - 1)
                }
            }

            Line {
                objectName: "versionsPlaces"
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: {
                    const names = Versions.placeNames(root.version, root.destinations);
                    const count = qsTr("%1 of %2").arg(root.versions.length - root.index).arg(root.versions.length);
                    const where = qsTr("Kept in: %1").arg(names.map(n => DisplayName.text(n)).join(", "));
                    const from = root.version && root.version.from ? " · " + qsTr("From “%1”", "another computer").arg(DisplayName.text(root.version.from)) : "";
                    return (root.versions.length > 1 ? count + " · " + where : where) + from;
                }
            }

            Repeater {
                model: Versions.silent(root.destinations)

                Line {
                    required property var modelData
                    objectName: "versionsSilent"
                    width: foot.width
                    horizontalAlignment: Text.AlignHCenter
                    text: qsTr("The versions in “%1” aren’t shown. %2").arg(DisplayName.text(modelData.name)).arg(root.because(modelData.reason))
                }
            }

            Rectangle {
                width: parent.width
                height: root.hairline
                color: Appearance.withAlpha(Appearance.colors.separator, Appearance.separatorOpacity)
            }

            // What the buttons do, then what they did.
            Item {
                width: parent.width
                height: Math.max(told.implicitHeight, showButton.visible ? showButton.implicitHeight : 0)

                Spinner {
                    id: turning
                    anchors.verticalCenter: parent.verticalCenter
                    visible: root.working
                    running: root.working
                    Accessible.ignored: true
                }

                Line {
                    id: told
                    objectName: "versionsMessage"
                    x: root.working ? turning.width + Tokens.spacingSm : 0
                    width: parent.width - x - (showButton.visible ? showButton.width + Tokens.spacingSm : 0)
                    anchors.verticalCenter: parent.verticalCenter
                    color: root.message !== "" ? Appearance.colors.text : Appearance.windowSecondary
                    text: {
                        if (root.working)
                            return qsTr("Restoring “%1”…").arg(DisplayName.text(Versions.nameOf(root.target)));
                        if (root.message !== "")
                            return root.message;
                        if (root.onHome)
                            return qsTr("Choose what to restore. For the whole folder, use Settings, General, Backups.");
                        if (root.same)
                            return qsTr("There is nothing to restore: this version is the current one.");
                        const what = DisplayName.text(Versions.nameOf(root.target));
                        return root.gone ? qsTr("“%1” is no longer there: it comes back to its place.").arg(what)
                            : root.onFolder ? qsTr("“%1”: Replace moves the current folder to the Trash first, with the items added since.").arg(what)
                                            : qsTr("“%1”: Replace moves the current version to the Trash first.").arg(what);
                    }
                    Accessible.role: root.message !== "" ? Accessible.AlertMessage : Accessible.StaticText
                    Accessible.name: text
                }

                Button {
                    id: showButton
                    objectName: "versionsShow"
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    visible: root.message !== "" && !root.messageBad && root.restored !== "" && root.browser !== null
                    text: qsTr("Show")
                    onClicked: root.showRestored()
                }
            }

            Item {
                width: parent.width
                height: primary.implicitHeight

                Button {
                    objectName: "versionsGlance"
                    push: true
                    text: qsTr("Glance")
                    enabled: root.version !== null && !root.onFolder && !root.working
                    onClicked: root.glance()
                }

                Row {
                    anchors.right: parent.right
                    spacing: Tokens.spacingSm

                    Button {
                        objectName: "versionsReplace"
                        push: true
                        visible: !root.gone
                        text: qsTr("Replace")
                        enabled: root.restorable
                        onClicked: root.restore(true)
                    }

                    Button {
                        id: primary
                        objectName: "versionsRestore"
                        push: true
                        primary: true
                        text: root.gone ? qsTr("Restore") : qsTr("Restore Beside")
                        enabled: root.restorable
                        onClicked: root.restore(false)
                    }
                }
            }
        }
    }
}
