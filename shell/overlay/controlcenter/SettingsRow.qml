import qs.overlay.controlcenter
import qs.services
import QtQuick

// The last row of an opened section of Quick Settings ("Wi-Fi Settings…"): the section's pane in Settings, where what the panel
// leaves out is explained and changed (docs/specs/controlcenter.md, States: the shell hides, Settings explains). The panel
// closes and Settings comes to that pane.
ListRow {
    id: root

    // Settings' section id ("wifi", "bluetooth", "sound": grassfield-settings --section=<id>).
    required property string section

    checkable: false
    trailingIcon: "chevron-right"
    accessibleName: root.text
    onActivated: {
        Popups.close();
        SettingsApp.openSection(root.section);
    }
}
