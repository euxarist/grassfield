import QtQuick
import Grassfield.Ui

// The symbols of the Screenshot toolbar: files of Grassfield Glyphs at the regular weight (branding/glyphs/names.txt;
// tests/ci/icon_glyphs.py), recoloured by the shared Icon. `kind` is the file name in icons/.
Icon {
    followsText: false
    property string kind: "fit"

    name: kind
    directory: Qt.resolvedUrl("icons/")
    size: Tokens.screenshotToolbarIconSize
}
