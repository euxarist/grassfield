pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui
import qs.platform
import qs.services
import qs.overlay.controlcenter
import "../services/StatsLogic.js" as Logic

// System Stats (docs/specs/menubar.md item 6, "System Stats"): the status item's popover under the menu bar (popup kind
// "systemstats"). One section per reading, each a title with its figure, a history graph of the last stats.historySamples
// samples and a line of detail: the processor, the graphics card (an NVIDIA card through nvidia-smi; absent without one),
// memory, network and disks; then the busiest processes, measured only while it is open, and a button that opens Activity.
// Every value is said in text; the graphs only show its course (R-8.4). Read-only; a click outside, Esc, or another bar popup
// closes it.
FocusScope {
    id: root

    readonly property PanelMotion panelMotion: PanelMotion {
        enter: "none"
        fades: true
    }
    readonly property real pad: Tokens.quicksettingsPadding
    readonly property var sampler: StatsSampler

    // A share (0..1) as a whole percent, in the locale's figures.
    function percent(share: real): string {
        return qsTr("%1%").arg(Math.round(Math.max(0, Math.min(1, share)) * 100).toLocaleString(Qt.locale(), "f", 0));
    }
    // Bytes in decimal units (StatsLogic.scaled), one decimal under 100.
    function bytes(n: real): string {
        const s = Logic.scaled(n);
        const v = s.value.toLocaleString(Qt.locale(), "f", s.decimals);
        switch (s.unit) {
        case "KB":
            return qsTr("%1 KB").arg(v);
        case "MB":
            return qsTr("%1 MB").arg(v);
        case "GB":
            return qsTr("%1 GB").arg(v);
        case "TB":
            return qsTr("%1 TB").arg(v);
        default:
            return qsTr("%1 B").arg(v);
        }
    }
    function perSecond(n: real): string {
        return qsTr("%1/s").arg(root.bytes(n));
    }
    function uptime(seconds: real): string {
        const minutes = Math.floor(seconds / 60);
        const days = Math.floor(minutes / 1440);
        const hours = Math.floor((minutes % 1440) / 60);
        if (days > 0)
            return qsTr("Up %n day(s), %1 h", "", days).arg(hours);
        return qsTr("Up %1 h %2 min").arg(hours).arg(minutes % 60);
    }

    width: Tokens.statsPopoverWidth
    height: column.implicitHeight + 2 * root.pad
    opacity: root.panelMotion.opacity
    Accessible.role: Accessible.Window
    Accessible.name: qsTr("System Stats")

    Keys.onEscapePressed: Popups.close()
    // Left/Right: the previous or next status menu, as Now Playing.
    Keys.onLeftPressed: Popups.stepMenu(-1)
    Keys.onRightPressed: Popups.stepMenu(1)

    // The process list's share columns: the graphics card's only while a card is read.
    readonly property bool showGpuShare: root.sampler.gpu !== null
    readonly property int processColumns: root.showGpuShare ? 3 : 2
    // A share column is as wide as its widest figure ("100.0%"), so the figures line up and never push the name.
    readonly property real shareWidth: Math.ceil(shareMetrics.advanceWidth)

    // A share in percent at `decimals` places, "–" when unknown.
    function share(value: var, decimals: int): string {
        const n = Number(value);
        if (value === null || value === undefined || !isFinite(n))
            return qsTr("–");
        return qsTr("%1%").arg(n.toLocaleString(Qt.locale(), "f", decimals));
    }

    TextMetrics {
        id: shareMetrics
        font.family: Appearance.fontFamily
        font.pixelSize: Tokens.typographyCaptionSize
        font.weight: Tokens.typographyMenuWeight
        text: root.share(100, 1)
    }

    // The busiest processes are measured only while a popover shows them.
    Component.onCompleted: StatsSampler.detailUsers++
    Component.onDestruction: StatsSampler.detailUsers--

    // Swallows clicks on the popover itself (the Overlay closes on a click outside it).
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
    }

    Popover {
        anchors.fill: parent
    }

    component Section: Column {
        id: section

        property string title
        property string figure
        property string detail
        property var values: []
        property real maximum: 1

        width: parent ? parent.width : 0
        spacing: Tokens.spacingXs
        Accessible.role: Accessible.StaticText
        Accessible.name: section.detail !== "" ? qsTr("%1, %2, %3").arg(section.title).arg(section.figure).arg(section.detail) : qsTr("%1, %2").arg(section.title).arg(section.figure)

        Row {
            width: parent.width
            spacing: Tokens.spacingSm

            Label {
                width: parent.width - figureText.width - Tokens.spacingSm
                text: section.title
                font.weight: Tokens.typographyTitleWeight
            }

            Label {
                id: figureText
                text: section.figure
                font.features: {
                    "tnum": 1
                }
            }
        }

        HistoryGraph {
            width: parent.width
            height: Tokens.statsGraphHeight
            values: section.values
            maximum: section.maximum
        }

        Caption {
            width: parent.width
            visible: text !== ""
            text: section.detail
            wrapMode: Text.Wrap
            font.features: {
                "tnum": 1
            }
        }
    }

    Column {
        id: column
        x: root.pad
        y: root.pad
        width: root.width - 2 * root.pad
        spacing: Tokens.spacingMd

        Label {
            width: parent.width
            text: qsTr("System Stats")
            font.pixelSize: Tokens.typographyTitleSize
            font.weight: Tokens.typographyTitleWeight
        }

        Section {
            title: qsTr("Processor")
            figure: root.sampler.haveSample ? root.percent(root.sampler.cpu) : qsTr("…")
            values: root.sampler.cpuUserHistory.map((u, i) => u + (root.sampler.cpuSystemHistory[i] || 0))
            detail: {
                const parts = [qsTr("User %1").arg(root.percent(root.sampler.cpuUser)), qsTr("System %1").arg(root.percent(root.sampler.cpuSystem))];
                const load = root.sampler.loadAverage;
                if (load.length === 3)
                    parts.push(qsTr("Load %1").arg(load.map(v => v.toLocaleString(Qt.locale(), "f", 2)).join(" ")));
                if (root.sampler.uptimeSeconds > 0)
                    parts.push(root.uptime(root.sampler.uptimeSeconds));
                return parts.join(" · ");
            }
        }

        Section {
            visible: root.sampler.gpu !== null
            title: root.sampler.gpu !== null && root.sampler.gpu.name !== "" ? root.sampler.gpu.name : qsTr("Graphics")
            figure: root.sampler.gpu !== null ? root.percent(root.sampler.gpu.load) : ""
            values: root.sampler.gpuHistory
            detail: {
                const g = root.sampler.gpu;
                if (g === null)
                    return "";
                const parts = [];
                if (isFinite(g.memUsed) && isFinite(g.memTotal) && g.memTotal > 0)
                    parts.push(qsTr("Memory %1 of %2").arg(root.bytes(g.memUsed * 1048576)).arg(root.bytes(g.memTotal * 1048576)));
                if (isFinite(g.temperature))
                    parts.push(qsTr("%1 °C").arg(Math.round(g.temperature).toLocaleString(Qt.locale(), "f", 0)));
                if (isFinite(g.power))
                    parts.push(qsTr("%1 W").arg(Math.round(g.power).toLocaleString(Qt.locale(), "f", 0)));
                return parts.join(" · ");
            }
        }

        Section {
            title: qsTr("Memory")
            figure: root.sampler.memory !== null ? root.percent(root.sampler.memoryShare) : qsTr("…")
            values: root.sampler.memoryHistory
            detail: {
                const m = root.sampler.memory;
                if (m === null)
                    return "";
                const parts = [qsTr("%1 of %2 used").arg(root.bytes(m.used * 1024)).arg(root.bytes(m.total * 1024)), qsTr("Cached %1").arg(root.bytes(m.cached * 1024))];
                if (m.swapTotal > 0)
                    parts.push(qsTr("Swap %1").arg(root.bytes(m.swapUsed * 1024)));
                return parts.join(" · ");
            }
        }

        Section {
            title: qsTr("Network")
            figure: root.perSecond(root.sampler.netIn + root.sampler.netOut)
            values: root.sampler.netInHistory.map((v, i) => v + (root.sampler.netOutHistory[i] || 0))
            maximum: Logic.peak(root.sampler.netInHistory.map((v, i) => v + (root.sampler.netOutHistory[i] || 0)), Tokens.statsRateFloor)
            detail: qsTr("In %1 · Out %2").arg(root.perSecond(root.sampler.netIn)).arg(root.perSecond(root.sampler.netOut))
        }

        Section {
            title: qsTr("Disks")
            figure: root.perSecond(root.sampler.diskRead + root.sampler.diskWrite)
            values: root.sampler.diskReadHistory.map((v, i) => v + (root.sampler.diskWriteHistory[i] || 0))
            maximum: Logic.peak(root.sampler.diskReadHistory.map((v, i) => v + (root.sampler.diskWriteHistory[i] || 0)), Tokens.statsRateFloor)
            detail: qsTr("Read %1 · Write %2").arg(root.perSecond(root.sampler.diskRead)).arg(root.perSecond(root.sampler.diskWrite))
        }

        Column {
            width: parent.width
            spacing: Tokens.spacingXs

            // The heading names the columns: each process's processor, graphics card (with a card) and memory shares.
            Row {
                width: parent.width
                spacing: Tokens.spacingSm

                Label {
                    width: parent.width - root.processColumns * (root.shareWidth + Tokens.spacingSm)
                    text: qsTr("Processes")
                    font.weight: Tokens.typographyTitleWeight
                }

                Repeater {
                    model: root.showGpuShare ? [qsTr("CPU"), qsTr("GPU"), qsTr("RAM")] : [qsTr("CPU"), qsTr("RAM")]

                    delegate: Caption {
                        required property string modelData
                        width: root.shareWidth
                        horizontalAlignment: Text.AlignRight
                        anchors.bottom: parent.bottom
                        text: modelData
                    }
                }
            }

            Caption {
                width: parent.width
                visible: root.sampler.processes.length === 0
                text: qsTr("Measuring…")
            }

            Repeater {
                model: root.sampler.processes

                delegate: Row {
                    id: processRow
                    required property var modelData

                    readonly property string cpu: root.share(processRow.modelData.cpu, 0)
                    readonly property string gpu: root.share(processRow.modelData.gpu, 0)
                    readonly property string ram: root.share(processRow.modelData.memory, 1)

                    width: parent.width
                    spacing: Tokens.spacingSm
                    Accessible.role: Accessible.StaticText
                    Accessible.name: root.showGpuShare
                        ? qsTr("%1, processor %2, graphics %3, memory %4").arg(processRow.modelData.name).arg(processRow.cpu).arg(processRow.gpu).arg(processRow.ram)
                        : qsTr("%1, processor %2, memory %3").arg(processRow.modelData.name).arg(processRow.cpu).arg(processRow.ram)

                    Label {
                        width: parent.width - root.processColumns * (root.shareWidth + Tokens.spacingSm)
                        text: processRow.modelData.name
                        elide: Text.ElideRight
                    }

                    Repeater {
                        model: root.showGpuShare ? [processRow.cpu, processRow.gpu, processRow.ram] : [processRow.cpu, processRow.ram]

                        delegate: Caption {
                            required property string modelData
                            width: root.shareWidth
                            horizontalAlignment: Text.AlignRight
                            text: modelData
                            font.features: {
                                "tnum": 1
                            }
                        }
                    }
                }
            }
        }

        Button {
            text: qsTr("Open Activity")
            onClicked: {
                const entry = Apps.lookup("org.grassfield.Activity");
                Popups.close();
                if (entry)
                    Apps.launch(entry);
            }
        }
    }
}
