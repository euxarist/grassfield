import QtQuick
import QtQuick.Controls.impl

// A one-colour drawing under Qt Quick's software renderer, which draws no ShaderEffect: Qt recolours the picture itself as it loads it.
// What Icon and GrassfieldMark show there. In a file of its own, loaded by its name: a session with a graphics driver never loads it, nor
// the module it needs.
IconImage {
    fillMode: Image.PreserveAspectFit
    smooth: true
}
