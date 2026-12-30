pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui
import "Store.js" as Store

// One category on Discover (spec SR4, SR8; docs/design-system.md section 12.29): its ground, its name, how many apps it has, and three of
// them on plates. The large one (`feature`) carries the category's sentence and larger plates, its first app the largest. A click,
// Return or Space opens the category.
FocusScope {
    id: root

    // {id, title, symbol, count, icons} (StoreBackend::categories).
    required property var category
    property bool feature: false
    property int landscape: 0
    readonly property var icons: root.category.icons || []
    // The large card's words over its largest plate, whatever the text size: the height the cards' rows follow (CategoryMosaic).
    readonly property real wantedHeight: words.y + words.height + Tokens.storeFeaturePlateMain + Tokens.storeFeatureInset

    signal opened(string id)

    activeFocusOnTab: true
    Accessible.role: Accessible.Button  // button-ok: a category's card that opens its page
    Accessible.name: qsTr("%1, apps: %2").arg(root.category.title).arg(root.category.count)
    Accessible.description: root.feature ? Store.categoryText(root.category.symbol) : ""
    Accessible.onPressAction: root.opened(root.category.id)
    Keys.onPressed: event => {
        if (ActivationKeys.activation(event.key)) {
            root.opened(root.category.id);
            event.accepted = true;
        }
    }

    Ground {
        objectName: "categoryGround"
        anchors.fill: parent
        symbol: root.category.symbol
        landscape: root.landscape
        hovered: hover.hovered
    }

    // The keyboard's ring only (ADR-0039 step 24, G7).
    FocusRing {
        shapeRadius: Tokens.storeGroundRadius
        visible: cardFocus.active
    }

    KeyFocus {
        id: cardFocus
    }

    Column {
        id: words
        objectName: "categoryWords"
        readonly property real inset: root.feature ? Tokens.storeFeatureInset : Tokens.storeMosaicInset
        x: words.inset
        y: root.feature ? words.inset : Tokens.storeMosaicTextTop
        width: root.width - 2 * words.inset
        spacing: root.feature ? Tokens.storeFeatureLineGap : 0

        ElidedText {
            width: parent.width
            textFormat: Text.PlainText
            text: root.category.title
            color: Tokens.storeGroundText
            readonly property int size: root.feature ? Tokens.storeFeatureNameSize : Tokens.storeMosaicNameSize
            font.family: Appearance.fontFamilyFor(size)
            font.pixelSize: size
            font.weight: Tokens.typographyTitleWeight
            font.letterSpacing: Appearance.trackingFor(size)
        }

        Text {
            width: Math.min(parent.width, Tokens.storeFeatureTextWidth)
            visible: root.feature && text !== ""
            textFormat: Text.PlainText
            text: Store.categoryText(root.category.symbol)
            wrapMode: Text.Wrap
            lineHeightMode: Text.FixedHeight
            lineHeight: Tokens.typographyBodyLineHeight
            color: Tokens.storeGroundText
            font.family: Appearance.fontFamily
            font.pixelSize: Tokens.typographyBodySize
            font.letterSpacing: Appearance.tracking(Tokens.typographyBodySize)
        }

        ElidedText {
            width: parent.width
            textFormat: Text.PlainText
            text: Store.appsCount(root.category.count)
            color: Tokens.storeGroundText
            font.family: Appearance.fontFamily
            font.pixelSize: Tokens.storeMosaicCountSize
            font.letterSpacing: Appearance.tracking(Tokens.storeMosaicCountSize)
        }
    }

    // The plates, from the right: the large card's first app is the largest and the nearest to the corner.
    Row {
        objectName: "categoryPlates"
        readonly property real inset: root.feature ? Tokens.storeFeatureInset : Tokens.storeMosaicPlateInset
        layoutDirection: root.feature ? Qt.RightToLeft : Qt.LeftToRight
        x: root.width - width - inset
        y: root.height - height - inset
        spacing: root.feature ? Tokens.storeFeaturePlateGap : Tokens.storeMosaicPlateGap

        Repeater {
            model: root.icons

            delegate: AppPlate {
                required property string modelData
                required property int index
                anchors.bottom: parent?.bottom
                size: !root.feature ? Tokens.storeMosaicPlate : index === 0 ? Tokens.storeFeaturePlateMain : Tokens.storeFeaturePlate
                source: modelData
            }
        }
    }

    HoverHandler {
        id: hover
    }

    TapHandler {
        longPressThreshold: 0
        onTapped: root.opened(root.category.id)
    }
}
