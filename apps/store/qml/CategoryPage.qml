import QtQuick
import Grassfield.Ui
import "Store.js" as Store

// One category (spec SR8): its ground with its name and sentence (CategoryBanner), its apps by name, and a source filter (All,
// then each source present) when there is more than one.
ScrollPage {
    id: root

    // {id, title, symbol, icons} (StoreBackend::categories).
    property var category: ({})
    property var apps: []
    property string kind: ""

    signal opened(string id)
    signal kindPicked(string kind)

    readonly property var kinds: Store.kindsIn(root.apps)
    readonly property var shown: root.kind === "" ? root.apps : root.apps.filter(a => a.kind === root.kind)

    // The page's title is the banner's.
    title: ""
    headerHeight: Tokens.storePageHeadingTop
    Accessible.role: Accessible.Pane
    Accessible.name: root.category.title || ""

    CategoryBanner {
        width: root.contentWidth
        title: root.category.title || ""
        symbol: root.category.symbol || ""
        icons: root.category.icons || []
    }

    SegmentedControl {
        visible: root.kinds.length > 1
        accessibleName: qsTr("Source")
        model: [{id: "", text: qsTr("All")}].concat(root.kinds.map(k => ({id: k, text: Store.kindTitle(k)})))
        value: root.kind
        onPicked: id => root.kindPicked(id)
    }

    AppGrid {
        visible: root.shown.length > 0
        width: root.contentWidth
        apps: root.shown
        onOpened: id => root.opened(id)
    }

    // An empty category says so, as the Installed page does (ADR-0039 step 24): no apps of its own, or none from the chosen
    // source.
    StateMessage {
        visible: root.shown.length === 0
        width: root.contentWidth
        height: implicitHeight
        // Under the title area (UI audit of 2026-12-12, K8: the shared StateMessage, not a Text of the page's own).
        padding: Tokens.storeEmptyTop
        text: root.apps.length === 0 ? qsTr("No apps in this category.") : qsTr("No apps from this source in this category.")
    }
}
