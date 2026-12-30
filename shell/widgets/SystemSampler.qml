pragma Singleton
import qs.services
import QtQuick

// What the System widgets show of the computer's load, whole percents and tenths of a gigabyte, so that a reading that did not
// change repaints nothing. The figures come from the shell's one reader (StatsSampler, ADR-0106), which runs while at least one
// widget is active (`users` > 0): a second widget, or the menu bar's System Stats, costs no second reading.
Item {
    id: root

    // Number of active System widgets (each adds 1 while active, removes it when not).
    property int users: 0
    onUsersChanged: StatsSampler.widgetUsers = Math.max(0, root.users)

    // Of these, the large ones, which show the disks' space and the uptime too.
    property int spaceUsers: 0
    onSpaceUsersChanged: StatsSampler.spaceUsers = Math.max(0, root.spaceUsers)

    readonly property bool haveSample: StatsSampler.haveSample
    readonly property real cpu: Math.round(StatsSampler.cpu * 100) / 100
    readonly property real memory: Math.round(StatsSampler.memoryShare * 100) / 100
    readonly property real memUsedGb: StatsSampler.memory ? Math.round(StatsSampler.memory.used / 104857.6) / 10 : 0
    readonly property real memTotalGb: StatsSampler.memory ? Math.round(StatsSampler.memory.total / 104857.6) / 10 : 0
    // Bytes a second on the computer's network cards, received and sent.
    readonly property real netDown: StatsSampler.netIn
    readonly property real netUp: StatsSampler.netOut
    // The disks of this computer a person fills: {mount, size, used, free}, bytes; the system's first, the start-up partition left out. And
    // the time since its start, in whole minutes.
    readonly property var disks: StatsSampler.diskSpace.filter(d => !/^\/(boot|efi)(\/|$)/.test(d.mount))
    readonly property int upMinutes: Math.floor(StatsSampler.uptimeSeconds / 60)
}
