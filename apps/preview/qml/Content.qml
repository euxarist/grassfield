pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui

// The view of one file: picks the viewer by kind (loaded on demand, so QtPdf and QtMultimedia are
// only loaded when needed), or shows the item's card (ItemCard) when its content cannot show.
Item {
    id: root

    required property var backend
    required property int fileIndex
    property bool autoplay: false
    property string searchText: ""
    // The card carries the button that opens the item (a window without one of its own for it: the Viewer).
    property bool cardButton: false
    // The card, null while the content shows or is read.
    readonly property ItemCard card: cardLoader.item as ItemCard

    // An office document and an archive show here, and are opened with their application or with Files: the Viewer does no more with them.
    readonly property bool elsewhere: root.info.office === true || root.info.archive === true

    // What opens one while its content shows (the card has its own).
    readonly property ItemOpener opener: ItemOpener {
        backend: root.backend
        fileIndex: root.fileIndex
        info: root.elsewhere ? root.info : ({})
    }

    // What the backend found in the file (PreviewApp.inspect). Read on the backend's worker (P4 of the 2026-11 audit: the
    // sniffing, an image's size, a text's 2 MiB never on this thread): until it is in, the file's name and kind from the
    // list, `pending` set (no message, no viewer yet). A backend without requestInspect (the tests' doubles) answers at once.
    property var info: ({})
    property int inspectRequest: 0

    // One entry of the list: asked alone, the list may hold a folder's thousands of files.
    function fileAt(index: int): var {
        return typeof root.backend.fileAt === "function" ? root.backend.fileAt(index) : root.backend.files[index];
    }

    function provisional(index: int): var {
        const f = root.fileAt(index);
        return {ok: false, pending: true, name: f?.name ?? "", kind: f?.kind ?? "", url: f?.url ?? ""};
    }

    // The pages of an office document (ADR-0085) or what an archive holds (ADR-0089): asked once it is known for one, the card in their
    // place meanwhile.
    property int pagesRequest: 0
    property int contentsRequest: 0

    onInfoChanged: {
        // An item of another place whose content could show: Files gets it, and says how it goes (awayChanged).
        if (root.info.wanted === true)
            root.backend.fetch(root.fileIndex);
        if (root.info.ok === true || root.info.error)
            return;
        if (root.info.office === true && root.pagesRequest === 0)
            root.pagesRequest = root.backend.requestPages(root.fileIndex);
        else if (root.info.archive === true && root.contentsRequest === 0)
            root.contentsRequest = root.backend.requestContents(root.fileIndex);
    }
    Component.onDestruction: root.forgetPages()

    function forgetPages(): void {
        if (root.pagesRequest !== 0)
            root.backend.cancelPages();
        if (root.contentsRequest !== 0)
            root.backend.cancelContents();
        root.pagesRequest = 0;
        root.contentsRequest = 0;
    }

    function inspect(): void {
        root.forgetPages();
        if (typeof root.backend.requestInspect === "function") {
            root.info = root.provisional(root.fileIndex);
            root.inspectRequest = root.backend.requestInspect(root.fileIndex);
        } else {
            root.inspectRequest = 0;
            root.info = root.backend.inspect(root.fileIndex);
        }
    }

    Connections {
        target: root.backend
        ignoreUnknownSignals: true

        function onInspected(request: int, info: var): void {
            if (request !== 0 && request === root.inspectRequest)
                root.info = info;
        }

        // The card there is says what is new: no other takes its place.
        function onAwayChanged(index: int): void {
            if (index === root.fileIndex && root.info.away === true)
                root.info = root.backend.inspect(index);
        }

        function onPagesReady(request: int, pages: string, error: string): void {
            if (request === 0 || request !== root.pagesRequest)
                return;
            root.pagesRequest = 0;
            root.info = Object.assign({}, root.info, pages !== "" ? {ok: true, kind: "pdf", url: pages} : {error: error});
        }

        function onContentsReady(request: int, contents: var, error: string): void {
            if (request === 0 || request !== root.contentsRequest)
                return;
            root.contentsRequest = 0;
            root.info = Object.assign({}, root.info, error === "" ? {ok: true, contents: contents} : {error: error});
        }
    }
    // Whether a picture's menu offers it as the wallpaper (the Viewer's window; not a Glance).
    property bool takesWallpaper: false
    // What the note under the view takes of its height: what floats over the foot of the view stands above it.
    readonly property real noteHeight: noteBar.visible ? noteBar.height : 0
    // The loaded viewer (common interface: canZoom, zoomLabel, pageCount, currentPage, zoomIn() ...).
    readonly property var view: loader.item

    // The viewers scroll their content (PDF pages, zoomed images): nothing may be drawn over the toolbar.
    clip: true

    function fileSource(kind: string): string {
        switch (kind) {
        case "image":
            return "ImageView.qml";
        case "pdf":
            return "PdfView.qml";
        case "text":
            return "TextView.qml";
        case "archive":
            return "ArchiveView.qml";
        case "audio":
        case "video":
            return "MediaView.qml";
        }
        return "";
    }

    // A new file gets a fresh viewer (zoom, rotation and page do not carry over).
    // The folder listing can move the opened file to another index: the same file keeps its viewer (no flash).
    property string shownUrl: ""
    // --page, for the opened document only.
    property int startPage: root.backend.startPage ?? 0
    Component.onCompleted: {
        root.shownUrl = String(root.fileAt(root.fileIndex)?.url ?? "");
        root.inspect();
    }
    onFileIndexChanged: root.follow()

    // The list changed under the view (a file thrown away, a copy saved, a Glance that follows Files): another file may now have this
    // place, once the window has its new place too.
    Connections {
        target: root.backend
        ignoreUnknownSignals: true

        function onFilesChanged(): void {
            Qt.callLater(root.follow);
        }
    }

    function follow(): void {
        const url = String(root.fileAt(root.fileIndex)?.url ?? "");
        if (url === "") // the last file has gone, and the window with it
            return;
        const same = url === root.shownUrl;
        root.shownUrl = url;
        if (same)
            return;
        root.startPage = 0;
        root.inspect();
        loader.active = false;
        Qt.callLater(() => loader.active = Qt.binding(() => root.info.ok === true));
    }

    Loader {
        id: loader
        objectName: "contentLoader"
        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
            bottom: noteBar.top
        }
        // The keyboard is on what the window shows until another control takes it: a long text, pages and a list scroll at once (R-6.13.9).
        focus: true
        active: root.info.ok === true
        source: root.fileSource(root.info.kind ?? "")
    }

    Binding {
        target: loader.item
        property: "info"
        value: root.info
        when: loader.item !== null
    }

    Binding {
        target: loader.item
        property: "fileIndex"
        value: root.fileIndex
        when: loader.item !== null
    }

    // Select Text in Images (ADR-0045 OC-2): the text and the QR codes of a still image (one frame, not animated), read
    // while preview.textInImages is on; the image view shows them.
    ImageText {
        id: imageText
        backend: root.backend
        fileIndex: root.fileIndex
        url: root.info.ok === true && root.info.kind === "image" && root.info.animated !== true && (root.info.frames ?? 1) === 1 ? String(root.info.url ?? "") : ""
        active: root.backend.textInImages === true
    }

    Binding {
        target: loader.item
        property: "backend"
        value: root.backend
        when: loader.item !== null && (root.info.kind === "image" || root.info.kind === "text" || root.info.kind === "archive")
    }

    // The window saves copies of a picture (the viewer; not a Glance).
    property bool editable: false
    Binding {
        target: loader.item
        property: "editable"
        value: root.editable
        when: loader.item !== null && root.info.kind === "image"
    }

    Binding {
        target: loader.item
        property: "takesWallpaper"
        value: root.takesWallpaper
        when: loader.item !== null && root.info.kind === "image"
    }

    Binding {
        target: loader.item
        property: "textPage"
        value: imageText.page
        when: loader.item !== null && root.info.kind === "image"
    }

    Binding {
        target: loader.item
        property: "codes"
        value: imageText.codes
        when: loader.item !== null && root.info.kind === "image"
    }

    Binding {
        target: loader.item
        property: "startPage"
        value: root.startPage
        when: loader.item !== null && root.info.kind === "pdf"
    }

    Binding {
        target: loader.item
        property: "searchText"
        value: root.searchText
        when: loader.item !== null && (root.info.kind === "pdf" || root.info.kind === "text")
    }

    Binding {
        target: loader.item
        property: "autoplay"
        value: root.autoplay
        when: loader.item !== null && (root.info.kind === "audio" || root.info.kind === "video")
    }

    // A word about what is shown, under it: only the beginning of a long text, a damaged picture, a turn the file did not take
    // (audit of 2026-12-26, A5-50, A5-46).
    readonly property string note: root.info.ok === true ? root.info.note ?? root.view?.note ?? "" : ""
    Rectangle {
        id: noteBar
        objectName: "contentNote"
        anchors {
            left: parent.left
            right: parent.right
            bottom: parent.bottom
        }
        height: root.note !== "" ? noteText.implicitHeight + 2 * Tokens.spacingXs : 0
        visible: height > 0
        color: Appearance.withAlpha(Appearance.colors.fill, Tokens.materialFillOpacity)

        Text {
            id: noteText
            anchors {
                left: parent.left
                right: parent.right
                verticalCenter: parent.verticalCenter
                leftMargin: Tokens.spacingLg
                rightMargin: Tokens.spacingLg
            }
            horizontalAlignment: Text.AlignHCenter
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            lineHeightMode: Text.FixedHeight
            lineHeight: Tokens.typographyCaptionLineHeight
            text: root.note
            color: Appearance.colors.text
            font.family: Appearance.fontFamily
            font.pixelSize: Tokens.typographyCaptionSize
            Accessible.role: Accessible.StaticText
            Accessible.name: text
        }
    }

    Message {
        objectName: "contentMessage"
        anchors.fill: parent
        visible: root.info.ok !== true && root.info.pending !== true && !cardLoader.active
        // Nothing was opened: which file, and why (the backend's sentence; its English errors are the terminal's).
        readonly property var refusal: root.backend.refusal ?? null
        title: refusal?.title ? DisplayName.text(refusal.title) : qsTr("Nothing to show")
        text: refusal?.text ?? root.info.error ?? ""
    }

    Loader {
        id: cardLoader
        objectName: "contentCard"
        anchors.fill: parent
        active: root.info.ok !== true && root.info.pending !== true && (root.info.name ?? "") !== ""
        sourceComponent: ItemCard {
            backend: root.backend
            fileIndex: root.fileIndex
            info: root.info
            showButton: root.cardButton
            preparing: root.pagesRequest !== 0 ? qsTr("Preparing the pages…") : root.contentsRequest !== 0 ? qsTr("Reading the archive…")
                : root.info.coming !== true ? "" : root.info.kind === "folder" ? qsTr("Reading the folder…") : qsTr("Getting a copy to show…")
            progress: root.info.progress ?? -1
        }
    }
}
