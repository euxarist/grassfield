pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import qs.services

// Probe of tests/security/theme_icon_files.sh, part 6: "Album covers from the Internet" off (privacy.onlineArtwork false in the
// sandbox's grassfield.json, Q-153). Through the REAL ThemeIcons.artSource: an https cover gives no source, no entry and no run.
// Prints one "probe: off" line, then exits.
ShellRoot {
    id: root

    readonly property string url: Quickshell.env("PROBE_BASE") + "/off.png"
    property int waited: 0

    // Asked before the settings file is read too, as a player that plays at login makes the views do: nothing goes out meanwhile.
    Component.onCompleted: ThemeIcons.artSource(root.url)

    Timer {
        interval: 250
        running: true
        repeat: true
        onTriggered: {
            root.waited += interval;
            // The settings file is read at the start; asked only once it is, for two seconds.
            if (Settings.privacyOnlineArtwork && root.waited < 10000)
                return;
            const source = ThemeIcons.artSource(root.url);
            if (root.waited < 3000)
                return;
            console.log("probe: off setting=" + Settings.privacyOnlineArtwork + " source=" + (source === "" ? "none" : source)
                + " entry=" + (ThemeIcons.copies["url:" + root.url] === undefined ? "none" : "some") + " run=" + (ThemeIcons.activeRun !== null));
            Qt.exit(0);
        }
    }
}
