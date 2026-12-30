pragma ComponentBehavior: Bound
import qs.widgets
import qs.services
import QtQuick
import Grassfield.Ui
import "../../../services/StatsLogic.js" as Stats

// System widget: CPU load, memory use and network traffic from /proc (small: CPU; medium: all three; large: the disks and the uptime too), read
// by the shell's one sampler (SystemSampler, a view of StatsSampler) only while a System widget is visible (WidgetBase.active). The gauges jump to
// each new value (no animation): a periodic animation would repaint the surface every sample.
WidgetBase {
    id: root

    readonly property real cpu: SystemSampler.cpu
    readonly property real memory: SystemSampler.memory
    readonly property real memUsedGb: SystemSampler.memUsedGb
    readonly property real memTotalGb: SystemSampler.memTotalGb
    readonly property bool haveSample: SystemSampler.haveSample

    // A click, or Return on the widget, opens Activity, which says what takes it all.
    opens: true
    onOpenRequested: {
        const activity = Apps.lookup("org.grassfield.Activity");
        if (activity && !root.devSession)
            Apps.open(activity, "");
    }

    function rateText(bytes: real): string {
        const p = Stats.ratePart(bytes);
        const n = Qt.locale().toString(p.value, "f", p.digits);
        return p.unit === "G" ? qsTr("%1 GB/s").arg(n) : p.unit === "M" ? qsTr("%1 MB/s").arg(n) : qsTr("%1 kB/s").arg(n);
    }
    // "↓ 1.2 MB/s  ↑ 40 kB/s"; the arrows are said in words to assistive technologies.
    readonly property string networkText: qsTr("Network: ↓ %1, ↑ %2", "received, sent").arg(rateText(SystemSampler.netDown)).arg(rateText(SystemSampler.netUp))
    readonly property string networkSpoken: qsTr("network: %1 received, %2 sent").arg(rateText(SystemSampler.netDown)).arg(rateText(SystemSampler.netUp))

    Accessible.role: Accessible.StaticText
    Accessible.name: haveSample ? qsTr("System, CPU %1%, memory %2%").arg(Math.round(cpu * 100)).arg(Math.round(memory * 100)) + (isSmall ? "" : ", " + networkSpoken) + disks.map(d => ", " + diskName(d.mount) + ": " + freeText(d)).join("") + (upText !== "" ? ", " + upText : "") : qsTr("System")

    // Bytes in decimal units ("212 GB"), as the System Stats popover writes them.
    function bytesText(n: real): string {
        const s = Stats.scaled(n);
        const v = Qt.locale().toString(s.value, "f", s.decimals);
        return s.unit === "TB" ? qsTr("%1 TB").arg(v) : s.unit === "GB" ? qsTr("%1 GB").arg(v) : s.unit === "MB" ? qsTr("%1 MB").arg(v) : qsTr("%1 kB").arg(v);
    }
    // The first disks, the system's first: what is used of each, and in words what is free.
    readonly property var disks: root.isLarge ? SystemSampler.disks.slice(0, Tokens.widgetSystemDisks) : []
    function diskName(mount: string): string {
        return mount === "/" ? qsTr("Storage") : mount.slice(mount.lastIndexOf("/") + 1);
    }
    function freeText(disk: var): string {
        return qsTr("%1 free of %2", "a disk").arg(root.bytesText(disk.free)).arg(root.bytesText(disk.size));
    }
    readonly property string upText: {
        const minutes = SystemSampler.upMinutes;
        if (!root.isLarge || minutes <= 0)
            return "";
        const days = Math.floor(minutes / 1440), hours = Math.floor((minutes % 1440) / 60);
        if (days === 0)
            return qsTr("Up %1 h %2 min").arg(hours).arg(minutes % 60);
        return days === 1 ? qsTr("Up 1 day, %1 h").arg(hours) : qsTr("Up %n days, %1 h", "", days).arg(hours);
    }

    // Registers with the shared sampler while active (it stops with its last user); the large size asks for the disks as well.
    property bool registered: false
    property bool spaceRegistered: false
    function register(): void {
        if (root.active !== root.registered) {
            root.registered = root.active;
            SystemSampler.users += root.active ? 1 : -1;
        }
        const space = root.active && root.isLarge;
        if (space !== root.spaceRegistered) {
            root.spaceRegistered = space;
            SystemSampler.spaceUsers += space ? 1 : -1;
        }
    }
    onActiveChanged: register()
    onIsLargeChanged: register()
    Component.onCompleted: register()
    Component.onDestruction: {
        if (root.registered)
            SystemSampler.users -= 1;
        if (root.spaceRegistered)
            SystemSampler.spaceUsers -= 1;
    }

    // How full something is: a bar, the danger colour when nearly full (the figures beside it say how much).
    component Meter: Rectangle {
        id: meter

        property real value: 0

        height: Tokens.spacingSm
        radius: height / 2
        color: Appearance.withAlpha(Appearance.colors.fill, Tokens.materialFillOpacity)

        Rectangle {
            width: parent.width * Math.max(0, Math.min(1, meter.value))
            height: parent.height
            radius: parent.radius
            color: meter.value > 0.9 ? Appearance.colors.danger : Appearance.colors.accent
        }
    }

    component Gauge: Item {
        id: gauge

        property string label: ""
        property real value: 0
        property string detail: ""

        implicitHeight: col.implicitHeight

        Column {
            id: col
            width: parent.width
            spacing: Tokens.spacingXs

            WidgetLabel {
                width: parent.width
                text: gauge.label
                color: Appearance.colors.textSecondary
            }

            WidgetLabel {
                width: parent.width
                text: root.haveSample ? qsTr("%1%").arg(Math.round(gauge.value * 100)) : qsTr("…")
                // Tabular figures: a changing number keeps its width and does not move what stands beside it (UI audit of 2026-12-12, T4).
                font.features: {"tnum": 1}
                size: Tokens.widgetGlyphSize
                font.weight: Tokens.typographyTitleWeight
            }

            Meter {
                width: parent.width
                value: gauge.value
            }

            WidgetLabel {
                width: parent.width
                visible: gauge.detail !== ""
                text: gauge.detail
                color: Appearance.colors.textSecondary
                font.pixelSize: Tokens.typographyCaptionSize
            }
        }
    }

    WidgetLabel {
        id: network
        visible: !root.isSmall && root.haveSample
        x: root.padding
        y: root.height - root.padding - height
        width: root.width - 2 * root.padding
        text: root.networkText
        font.features: {"tnum": 1}
        color: Appearance.colors.textSecondary
        font.pixelSize: Tokens.typographyCaptionSize
    }

    // Large: a disk a row, its name, what is free of it, and how full it is.
    Column {
        objectName: "systemDisks"
        visible: root.isLarge
        x: root.padding
        y: gauges.y + gauges.height + Tokens.spacingLg
        width: root.width - 2 * root.padding
        spacing: Tokens.spacingMd

        Repeater {
            model: root.disks

            Column {
                id: disk

                required property var modelData
                readonly property real share: disk.modelData.size > 0 ? disk.modelData.used / disk.modelData.size : 0

                width: parent.width
                spacing: Tokens.spacingXs

                Item {
                    width: parent.width
                    height: diskLabel.height

                    WidgetLabel {
                        id: diskLabel
                        anchors.left: parent.left
                        anchors.right: diskFree.left
                        anchors.rightMargin: Tokens.spacingSm
                        text: root.diskName(disk.modelData.mount)
                        color: Appearance.colors.textSecondary
                    }

                    WidgetLabel {
                        id: diskFree
                        anchors.right: parent.right
                        anchors.baseline: diskLabel.baseline
                        width: implicitWidth
                        text: root.freeText(disk.modelData)
                        font.features: {"tnum": 1}
                    }
                }

                Meter {
                    width: parent.width
                    value: disk.share
                }
            }
        }
    }

    WidgetLabel {
        id: up
        visible: text !== ""
        x: root.padding
        y: network.y - Tokens.spacingXs - height
        width: root.width - 2 * root.padding
        text: root.upText
        font.features: {"tnum": 1}
        color: Appearance.colors.textSecondary
        font.pixelSize: Tokens.typographyCaptionSize
    }

    Row {
        id: gauges
        x: root.padding
        y: root.isSmall ? (root.height - height) / 2 : root.isLarge ? root.padding : Math.max(root.padding, (network.y - height) / 2)
        width: root.width - 2 * root.padding
        spacing: Tokens.spacingLg

        Gauge {
            width: root.isSmall ? parent.width : (parent.width - parent.spacing) / 2
            label: qsTr("CPU")
            value: root.cpu
        }

        Gauge {
            visible: !root.isSmall
            width: (parent.width - parent.spacing) / 2
            label: qsTr("Memory")
            value: root.memory
            detail: root.memTotalGb > 0 ? qsTr("%1 of %2 GB").arg(Qt.locale().toString(root.memUsedGb, "f", 1)).arg(Qt.locale().toString(root.memTotalGb, "f", 1)) : ""
        }
    }
}
