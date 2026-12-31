pragma Singleton
import QtQuick

// Grassfield Sans, the one face of the interface: its text, its titles and its clock (cahier des charges R-5.3.1, R-5.3.2;
// docs/design-system.md section 5; ADR-0121). The package installs it for the whole computer (/usr/share/fonts/grassfield); a dev session
// and the tests find this module's own files through fontconfig (scripts/dev/devenv.sh). Reads nothing of the appearance: the lock face
// is drawn with it.
QtObject {
    readonly property string family: Qt.fontFamilies().indexOf(Tokens.typographyFamily) !== -1 ? Tokens.typographyFamily : Tokens.typographyFallbackFamily

    // The axes of a text set at `pixelSize`: the optical size follows the size (R-5.3.1). Small sizes are wider, looser and sturdier, large
    // ones tighter and finer, so no tracking is added by hand. The weight stays the font's own (font.weight).
    function axes(pixelSize: real): var {
        return {
            "opsz": Math.max(Tokens.typographyOpticalMin, Math.min(Tokens.typographyOpticalMax, pixelSize))
        };
    }
}
