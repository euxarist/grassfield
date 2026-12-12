import QtQuick
import QtQuick.Window

// Live check 1 of docs/testing/ui-audit-2026-12-12.md section 8 (finding C2), the app side: prints the ratio the screen
// reports and the ratio the window is drawn at, then quits. Run it on the nested output only (never on a real session):
//     WAYLAND_DISPLAY=$(cat .dev/nested.wayland) QT_QPA_PLATFORM=wayland /usr/lib/qt6/bin/qml tests/visual/probes/pixel-ratio-app.qml
// At --ref-scale 1.25 the window ratio is expected to be 1.25 and the screen's 2 (wl_output's integer scale): every hairline
// must then be computed from the window's (ADR-0073). Not a test of its own: the owner reads the two lines.
Window {
    id: probe

    width: 160
    height: 90
    visible: true

    Timer {
        interval: 800
        running: true
        onTriggered: {
            console.log("app screen=" + probe.screen.name + " Screen.devicePixelRatio=" + Screen.devicePixelRatio
                + " Window.devicePixelRatio=" + probe.devicePixelRatio);
            Qt.quit();
        }
    }
}
