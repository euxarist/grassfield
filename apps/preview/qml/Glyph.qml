import QtQuick
import Grassfield.Ui

// The symbols of the Preview toolbar and sidebar: files of Grassfield Glyphs at the regular weight (branding/glyphs/names.txt;
// tests/ci/icon_glyphs.py), recoloured by the shared Icon. `kind` is the file name in icons/.
Icon {
    followsText: false
    property string kind: "info"

    name: kind
    directory: Qt.resolvedUrl("icons/")
    size: Tokens.previewToolbarIconSize
}
