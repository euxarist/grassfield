pragma ComponentBehavior: Bound
import QtQuick

// Decodes app icons ahead of time, so that the first opening of Apps, the Switcher and Search finds their pictures decoded
// instead of fading each icon in when its decode ends (UI audit of 2026-12-12, M8). IconShapePrewarm reads the shape of the
// files for the effect modes; this one decodes the pictures themselves, in every mode.
//
// How: one hidden Image per wanted icon, with exactly the request a TintedIcon of that size makes (its source, its sourceSize of
// size x oversample, PreserveAspectFit, asynchronous). Qt's image cache keys a decoded picture by that request and keeps it
// while an Image holds it, so the panel's own icon, created later in the same process, gets it from the cache. Held, not
// dropped: a picture nobody holds leaves the cache after a while.
//
// Lazy and bounded (gate P5, gate P2): nothing before `ready` (the host passes the session's "usable" marker, so the decodes
// never count toward P5) and Tokens.iconModeDecodeDelayMs after it; then one picture at a time, Tokens.iconModePrewarmGapMs
// apart, the next only when the previous has decoded (the decoding itself runs on Qt's image reader thread, not the GUI
// thread); only the entries the host lists, which it caps per panel (Tokens.iconModeDecodeApps, ...Switcher, ...Search). An
// effect mode that gives an icon its own tile decodes that tile at another size (TintedIcon.artScale): that icon is not
// covered and decodes on first show as before. Must sit in a window that stays mapped, on the output where the panels open (the
// menu bar of the first output), so the device pixel ratio of the request is the panels'. Measured: P5 by `just gate-startup`
// (the decodes start after its marker), the memory held by `just gate-rss` (P2), the first opening by
// `tests/visual/icon-modes-apps-perf.sh` (docs/specs/ui.md, "Icons decoded ahead").
Item {
    id: root

    // Icon sources per panel, most wanted first: the apps with a window (the Switcher's list), the most recently opened apps
    // (what a query in Search most often brings up first), the listed apps in the Apps panel's order. Each is capped.
    property var switcherSources: []
    property var searchSources: []
    property var appsSources: []
    // TintedIcon's own default oversample (TintedIcon.defaultOversample): the Apps cell and the Switcher tile keep it.
    readonly property real tintedOversample: 2 // literal-ok scale: TintedIcon.defaultOversample, so the request is the panel's own
    // The requests, as the panels' TintedIcons will make them: [{source, size, oversample}], deduplicated, most wanted first.
    readonly property var entries: root.plan(root.switcherSources, root.searchSources, root.appsSources)

    // The host says the session is usable (gate P5's marker).
    property bool ready: false
    // Pictures asked for so far (tests, diagnostics).
    readonly property int requested: holders.count
    // Pictures decoded so far.
    property int decoded: 0

    property bool started: false
    property int cursor: 0

    width: 0
    height: 0
    visible: false
    Accessible.ignored: true

    // A new list keeps the progress made: the holders already made take its first requests (a picture still in the cache comes
    // back at once) and the pictures of the old list that are no longer asked for are let go.
    onEntriesChanged: root.cursor = Math.min(root.cursor, root.entries.length)

    // The holders whose picture is decoded (an Image may report Ready more than once).
    function countDecoded(): void {
        let n = 0;
        for (let i = 0; i < holders.count; i++) {
            const h = holders.itemAt(i) as Image;
            if (h && h.status === Image.Ready)
                n++;
        }
        root.decoded = n;
    }

    function plan(switcher: var, search: var, apps: var): var {
        const out = [];
        const seen = Object.create(null);
        const add = (list, cap, size, oversample) => {
            let n = 0;
            for (const src of list || []) {
                if (n >= cap)
                    break;
                const key = String(src) + "@" + size + "x" + oversample;
                if (String(src) === "" || seen[key])
                    continue;
                seen[key] = true;
                out.push({source: String(src), size: size, oversample: oversample});
                n++;
            }
        };
        add(switcher, Tokens.iconModeDecodeSwitcher, Tokens.switcherIconSize, root.tintedOversample);
        add(search, Tokens.iconModeDecodeSearch, Tokens.searchRowIconSize, Tokens.searchIconOversample);
        add(apps, Tokens.iconModeDecodeApps, Tokens.launcherIconSize, root.tintedOversample);
        return out;
    }

    function entryAt(i: int): var {
        const e = root.entries[i];
        return e ? e : ({source: "", size: 0, oversample: 0});
    }

    Timer {
        id: startDelay
        interval: Tokens.iconModeDecodeDelayMs
        running: root.ready && !root.started && root.Window.window !== null
        onTriggered: root.started = true
    }

    Timer {
        interval: Tokens.iconModePrewarmGapMs
        repeat: true
        running: root.started && root.cursor < root.entries.length
        onTriggered: {
            // One decode in flight at a time.
            const last = holders.itemAt(root.cursor - 1) as Image;
            if (last && last.status === Image.Loading)
                return;
            root.cursor++;
        }
    }

    Repeater {
        id: holders
        model: root.cursor

        delegate: Image {
            required property int index
            readonly property var entry: root.entryAt(index)
            readonly property real side: entry.size * entry.oversample

            visible: false
            asynchronous: true
            fillMode: Image.PreserveAspectFit
            sourceSize: Qt.size(side, side)
            source: entry.source
            onStatusChanged: root.countDecoded()
        }
    }
}
