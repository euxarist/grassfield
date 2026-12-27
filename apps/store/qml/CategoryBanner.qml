pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui
import "Store.js" as Store

// The head of a category's page (spec SR8; docs/design-system.md section 12.29): its ground, its name as the page's title, its sentence, and up
// to three of its apps on plates; the words come first, and the plates that do not fit beside them are left out.
Item {
    id: root

    property string title: ""
    property string symbol: ""
    property var icons: []

    // The room the words keep: their own width on one line, at least the banner's.
    readonly property real wordsWidth: Math.max(Tokens.storeBannerTextMinWidth, Math.ceil(heading.implicitWidth), Math.ceil(sentence.implicitWidth))
    // How many plates fit beside it, the inset kept on both sides of each.
    readonly property int plates: Math.max(0, Math.min(root.icons.length,
        Math.floor((root.width - 3 * Tokens.storeBannerInset - root.wordsWidth + Tokens.storeFeaturePlateGap) / (Tokens.storeFeaturePlate + Tokens.storeFeaturePlateGap))))

    implicitHeight: Tokens.storeBannerHeight

    Ground {
        anchors.fill: parent
        symbol: root.symbol
        nearCrest: Tokens.storeBannerNearCrest
    }

    Column {
        objectName: "bannerWords"
        anchors.verticalCenter: parent.verticalCenter
        x: Tokens.storeBannerInset
        width: plates.x - x - (root.plates > 0 ? Tokens.storeBannerInset : 0)
        spacing: Tokens.storeBannerLineGap

        PageTitle {
            id: heading
            objectName: "pageHeading"
            width: parent.width
            text: root.title
            color: Tokens.storeGroundText
        }

        ElidedText {
            id: sentence
            width: parent.width
            visible: text !== ""
            textFormat: Text.PlainText
            text: Store.categoryText(root.symbol)
            color: Tokens.storeGroundText
            font.family: Appearance.fontFamily
            font.pixelSize: Tokens.typographyBodySize
            font.letterSpacing: Appearance.tracking(Tokens.typographyBodySize)
        }
    }

    Row {
        id: plates
        objectName: "bannerPlates"
        x: root.width - width - Tokens.storeBannerInset
        anchors.verticalCenter: parent.verticalCenter
        spacing: Tokens.storeFeaturePlateGap

        Repeater {
            model: root.icons.slice(0, root.plates)

            delegate: AppPlate {
                required property string modelData
                size: Tokens.storeFeaturePlate
                source: modelData
            }
        }
    }
}
