import QtQuick
import QtTest
import "../../shell/search/Commands.js" as Commands
import "../../shell/search/BuiltinCommands.js" as Builtin
import "../../shell/search/Steps.js" as Steps

// The built-in commands of Search (ADR-0067 slices S1, S3, S6): each id reaches the function the UI already calls, titles
// follow the state, a command is offered only when its service is, and nothing runs while the session is locked.
TestCase {
    name: "SearchBuiltin"

    property var calls: []
    property bool locked: false

    function rec(name) {
        return (...a) => calls.push([name].concat(a).join(":"));
    }

    readonly property var places: ({left: "Left", right: "Right", top: "Top", bottom: "Bottom", "top-left": "Top Left", "top-right": "Top Right",
            "bottom-left": "Bottom Left", "bottom-right": "Bottom Right", fill: "Fill", center: "Center", previous: "Return to Previous Size"})
    readonly property var layouts: ({"left-right": "Left & Right", "right-left": "Right & Left", "top-bottom": "Top & Bottom", "bottom-top": "Bottom & Top",
            quarters: "Quarters", "left-quarters": "Left & Quarters", "right-quarters": "Right & Quarters", "top-quarters": "Top & Quarters",
            "bottom-quarters": "Bottom & Quarters"})

    function words(extra) {
        const t = {subtitleSystem: "System command", subtitleWindow: "Window", appearance: "Toggle Appearance", appearanceWords: ["theme"],
            appearanceDark: "Dark", appearanceLight: "Light", darkAppearance: "Dark Appearance", darkWords: ["dark"], lightAppearance: "Light Appearance", lightWords: ["light"],
            autoAppearance: "Automatic Appearance", autoWords: ["theme"], undo: "Undo", undoAll: "Undo All", undoWords: ["undo"], keep: "Keep as a Command…", keepWords: ["keep"], openFmt: "Open %1", settingsFmt: "Open Settings: %1", volumeSetFmt: "Set Volume to %1%", tileNamedFmt: "Move %1: %2", minimizeNamedFmt: "Minimize %1", saver: "Start Screen Saver", saverWords: ["screensaver"], trashEmpty: "Empty Trash", trashEmptyWords: [], trashOpen: "Open Trash", trashOpenWords: [],
            showDesktop: "Show Desktop", showDesktopWords: [], emoji: "Emoji & Characters", emojiWords: ["emoji"], phoneCamera: "Use My Phone as a Camera", phoneCameraWords: ["webcam"], phoneScan: "Scan with My Phone", phoneScanWords: ["scanner"], shortcuts: "Keyboard Shortcuts", shortcutsWords: ["shortcut sheet"], volumeUp: "Volume Up", volumeUpWords: [], volumeDown: "Volume Down", volumeDownWords: [],
            mute: "Mute", unmute: "Unmute", muteWords: [], stateMuted: "Muted", stateNotMuted: "Sound on", play: "Play", pause: "Pause", playWords: [],
            statePlaying: "Playing", statePaused: "Paused", nextTrack: "Next Track", nextTrackWords: [], previousTrack: "Previous Track", previousTrackWords: [],
            subtitleCapture: "Capture", pickColor: "Pick Colour", pickColorWords: ["color picker"], ruler: "Ruler", rulerWords: ["measure"], draw: "Draw on Screen", drawWords: ["annotate"],
            findPointer: "Find Pointer", findPointerWords: ["cursor"], clicksTurnOn: "Turn Show Clicks On", clicksTurnOff: "Turn Show Clicks Off", clicksWords: ["pointer"],
            tileWord: "window", tileFmt: "Move Window: %1", arrangeFmt: "Arrange Windows: %1", places: places, layouts: layouts,
            activeLayout: "Active Layout", nextLayout: "Next Layout", editLayouts: "Edit Layouts…", layoutWords: ["zones"],
            nextDisplay: "Move Window to Next Display", previousDisplay: "Move Window to Previous Display", displayWords: ["monitor"],
            minimize: "Minimize Window", minimizeWords: [], keepOn: "Keep Window on Top", keepOff: "Stop Keeping Window on Top", keepOnWords: ["above the others"], miniature: "Open Live Miniature", closeMiniatures: "Close Live Miniatures", miniatureWords: [], setFmt: "Mise en Place: %1", saveSet: "Save Mise en Place…", manageSets: "Mise en Place…", setWords: ["workspace"], enterFullscreen: "Enter Full Screen", exitFullscreen: "Exit Full Screen", fullscreenWords: [],
            stateOn: "On", stateOff: "Off", stateOnUntil: "On until %1", wifiTurnOn: "Turn Wi-Fi On", wifiTurnOff: "Turn Wi-Fi Off", wifiWords: ["wifi"],
            bluetoothTurnOn: "Turn Bluetooth On", bluetoothTurnOff: "Turn Bluetooth Off", bluetoothWords: [],
            airplaneTurnOn: "Turn Airplane Mode On", airplaneTurnOff: "Turn Airplane Mode Off", airplaneWords: [],
            calmTurnOn: "Turn Do Not Disturb On", calmTurnOff: "Turn Do Not Disturb Off", calmHour: "Do Not Disturb for 1 Hour",
            calmTomorrow: "Do Not Disturb Until Tomorrow", calmWords: ["focus"], nightLightTurnOn: "Turn Night Light On",
            nightLightTurnOff: "Turn Night Light Off", nightLightWords: [], awakeTurnOn: "Turn Stay Awake On",
            awakeTurnOff: "Turn Stay Awake Off", awakeHalfHour: "Stay Awake for 30 Minutes", awakeHour: "Stay Awake for 1 Hour",
            awakeTwoHours: "Stay Awake for 2 Hours", awakeName: "stay awake", awakeWords: ["prevent sleep"]};
        return Object.assign(t, extra || {});
    }

    function sysState(extra) {
        return Object.assign({dark: true, appearance: "dark", trashEmpty: false, audioReady: true, muted: false, mediaAvailable: true, playing: false, undo: [], last: []}, extra || {});
    }

    function sysAct() {
        return {set: rec("set"), undo: rec("undo"), keep: rec("keep"), startSaver: rec("startSaver"), emptyTrash: rec("ask-empty-trash"), openTrash: rec("openTrash"), showDesktop: rec("showDesktop"), emoji: rec("emoji"), phone: rec("phone"), shortcuts: rec("shortcuts"),
            volumeKey: rec("volume")};
    }

    function ctx(extra) {
        return Object.assign({hasTarget: true, canTile: true, canArrange: true, canMoveOutput: true, canMinimize: true, canKeep: true, kept: false, hasMiniature: false, fullscreen: false}, extra || {});
    }

    function winAct() {
        return {tile: rec("tile"), arrange: rec("arrange"), arrangeOwn: rec("arrangeOwn"), nextOutput: rec("nextOutput"), minimize: rec("minimize"), keep: rec("keep"), miniature: () => calls.push("miniature"), fullscreen: rec("fullscreen")};
    }

    function togState(extra) {
        const base = {wifi: {available: true, on: true}, bluetooth: {available: true, on: false}, airplane: {available: true, on: false},
            calm: {available: true, on: false, until: 0, untilText: ""}, nightLight: {available: true, on: false},
            awake: {on: false, until: 0, untilText: ""}};
        return Object.assign(base, extra || {});
    }

    function togAct() {
        return {wifi: rec("wifi"), bluetooth: rec("bluetooth"), airplane: rec("airplane"), set: rec("set"), awake: rec("awake"), awakeFor: rec("awakeFor")};
    }

    function refuses() {
        return locked;
    }

    function reg(list) {
        const r = Commands.build([list]);
        compare(r.errors, []);
        return r;
    }

    function runId(r, id) {
        return Commands.run(r, id, [], "row");
    }

    function init() {
        calls = [];
        locked = false;
    }

    // ---- S1 ----

    function test_systemEachIdCallsItsFunction() {
        const r = reg(Builtin.systemCommands(words(), sysState(), sysAct(), refuses));
        const want = {"sys.saver": "startSaver", "sys.appearance": "set:appearance:light", "sys.appearance.light": "set:appearance:light", "sys.appearance.auto": "set:appearance:auto", "sys.trash.empty": "ask-empty-trash", "sys.trash.open": "openTrash", "sys.desktop": "showDesktop", "sys.emoji": "emoji", "sys.phone.camera": "phone:camera", "sys.phone.scan": "phone:documents", "sys.shortcuts": "shortcuts",
            "sys.volume.up": "volume:up", "sys.volume.down": "volume:down", "sys.volume.mute": "set:mute:on", "sys.media.toggle": "set:media:play",
            "sys.media.next": "set:media:next", "sys.media.previous": "set:media:previous"};
        for (const id of Object.keys(want)) {
            calls = [];
            verify(runId(r, id), id);
            compare(calls, [want[id]], id);
        }
    }

    // The states themselves (ADR-0094 D-10): offered when they are not there already, and set, never toggled.
    function test_appearanceStates() {
        const at = appearance => reg(Builtin.systemCommands(words(), sysState({appearance: appearance, dark: appearance === "dark"}), sysAct(), refuses));
        const offered = r => ["dark", "light", "auto"].filter(v => Commands.isAvailable(Commands.find(r, "sys.appearance." + v)));
        compare(offered(at("dark")), ["light", "auto"]);
        compare(offered(at("light")), ["dark", "auto"]);
        compare(offered(at("auto")), ["dark", "light"], "automatic, dark now: Dark is still another state");
        compare(Commands.match(at("light"), "dark")[0].cmd.id, "sys.appearance.dark");
        compare(Commands.match(at("light"), "dark mode").map(h => h.cmd.id), ["sys.appearance.dark"], "one row for it, not the toggle too");
        compare(Commands.match(at("light"), "toggle")[0].cmd.id, "sys.appearance");
    }

    function test_statesFollowWhatIsThere() {
        const r = reg(Builtin.systemCommands(words(), sysState({muted: true, playing: true}), sysAct(), refuses));
        runId(r, "sys.volume.mute");
        runId(r, "sys.media.toggle");
        compare(calls, ["set:mute:off", "set:media:pause"]);
    }

    // Undo says what it puts back, and is there only when something can be.
    function test_keep() {
        const at = last => Commands.find(reg(Builtin.systemCommands(words(), sysState({last: last}), sysAct(), refuses)), "sys.keep");
        verify(!Commands.isAvailable(at([])), "nothing ran yet");
        const e = at(["Dark Appearance", "Mute"]);
        verify(Commands.isAvailable(e) && e.stays);
        compare(e.subtitle, "Dark Appearance, Mute");
        e.run([], "row");
        compare(calls, ["keep"]);
        verify(!Commands.find(reg(Builtin.systemCommands(words(), sysState({undo: ["Mute"]}), sysAct(), refuses)), "sys.undo").stays);
    }

    function test_titlesOfWhatOpens() {
        compare(Builtin.stepTitle(words(), {action: "open", value: "org.x.Paper"}, "Paper"), "Open Paper");
        compare(Builtin.stepTitle(words(), {action: "settings", value: "sound"}, "Sound"), "Open Settings: Sound");
    }

    function test_undo() {
        const at = undo => Commands.find(reg(Builtin.systemCommands(words(), sysState({undo: undo}), sysAct(), refuses)), "sys.undo");
        verify(!Commands.isAvailable(at([])));
        compare([at(["Mute"]).title, at(["Mute"]).subtitle], ["Undo", "Mute"]);
        const all = at(["Dark Appearance", "Set Volume to 40%"]);
        verify(Commands.isAvailable(all));
        compare([all.title, all.subtitle], ["Undo All", "Dark Appearance, Set Volume to 40%"]);
        all.run([], "row");
        compare(calls, ["undo"]);
    }

    function test_stepTitle_data() {
        const is = (action, value, want, name) => ({tag: action + " " + value + " " + (name ?? ""), step: {action: action, value: value}, name: name ?? "", want: want});
        return [
            is("appearance", "dark", "Dark Appearance"), is("appearance", "auto", "Automatic Appearance"), is("volume", 0, "Set Volume to 0%"), is("mute", "on", "Mute"),
            is("mute", "off", "Unmute"), is("media", "play", "Play"), is("media", "next", "Next Track"), is("calm", "hour", "Do Not Disturb for 1 Hour"),
            is("calm", "off", "Turn Do Not Disturb Off"), is("nightlight", "on", "Turn Night Light On"), is("place", "left", "Move Window: Left"),
            is("place", "left", "Move Files: Left", "Files"), is("place", "previous", "Return to Previous Size"), is("arrange", "left-right", "Arrange Windows: Left & Right"),
            is("minimize", "on", "Minimize Window"), is("minimize", "on", "Minimize Files", "Files")
        ];
    }

    function test_stepTitle(data) {
        compare(Builtin.stepTitle(words(), data.step, data.name), data.want);
    }

    function test_windowOfTheQuery() {
        const files = {id: "org.test.Files", name: "Files"};
        const left = Builtin.namedWindowCommand(words(), {action: "place", value: "left", app: files}, "a1", sysAct(), refuses);
        compare(Commands.validate(left), "");
        compare(left.title, "Move Files: Left");
        compare(left.window, "a1", "it comes forward");
        const away = Builtin.namedWindowCommand(words(), {action: "minimize", value: "on", app: files}, "a1", sysAct(), refuses);
        compare(away.title, "Minimize Files");
        compare(away.window, "", "it goes away");
        left.run([], "row");
        away.run([], "row");
        compare(calls, ["set:place:left", "set:minimize:on"]);
    }

    function test_volumeOfTheQuery() {
        const e = Builtin.volumeCommand(words(), 40, sysAct(), refuses);
        compare(Commands.validate(e), "");
        compare(e.title, "Set Volume to 40%");
        e.run([], "row");
        compare(calls, ["set:volume:40"]);
        locked = true;
        e.run([], "row");
        compare(calls.length, 1, "nothing while locked");
    }

    function test_appearanceTogglesFromState() {
        const r = reg(Builtin.systemCommands(words(), sysState({dark: false}), sysAct(), refuses));
        runId(r, "sys.appearance");
        compare(calls, ["set:appearance:dark"]);
        compare(Commands.find(r, "sys.appearance").subtitle, "Light");
    }

    function test_emptyTrashOnlyWhenNotEmptyAndAsks() {
        const r = reg(Builtin.systemCommands(words(), sysState({trashEmpty: true}), sysAct(), refuses));
        verify(!runId(r, "sys.trash.empty"));
        compare(calls, []);
        compare(Commands.match(r, "empty trash").length, 0);
        // The act is the confirmation request, never the deletion: the deletion is Power.run("emptytrash") after the answer.
        const r2 = reg(Builtin.systemCommands(words(), sysState(), sysAct(), refuses));
        runId(r2, "sys.trash.empty");
        compare(calls, ["ask-empty-trash"]);
    }

    function test_audioAndMediaNeedTheirService() {
        const r = reg(Builtin.systemCommands(words(), sysState({audioReady: false, mediaAvailable: false}), sysAct(), refuses));
        for (const id of ["sys.volume.up", "sys.volume.down", "sys.volume.mute", "sys.media.toggle", "sys.media.next", "sys.media.previous"])
            verify(!runId(r, id), id);
        compare(calls, []);
    }

    function test_muteAndPlayTitlesFollowState() {
        const r = reg(Builtin.systemCommands(words(), sysState({muted: true, playing: true}), sysAct(), refuses));
        compare(Commands.find(r, "sys.volume.mute").title, "Unmute");
        compare(Commands.find(r, "sys.volume.mute").subtitle, "Muted");
        compare(Commands.find(r, "sys.media.toggle").title, "Pause");
        const r2 = reg(Builtin.systemCommands(words(), sysState(), sysAct(), refuses));
        compare(Commands.find(r2, "sys.volume.mute").title, "Mute");
        compare(Commands.find(r2, "sys.media.toggle").title, "Play");
    }

    function test_captureToolsNeedAnIdleHelper() {
        const r = reg(Builtin.captureCommands(words(), {idle: true}, {tool: rec("tool")}, refuses));
        verify(runId(r, "capture.color") && runId(r, "capture.ruler"));
        compare(calls, ["tool:color", "tool:ruler"]);
        const busy = reg(Builtin.captureCommands(words(), {idle: false}, {tool: rec("tool")}, refuses));
        compare(Commands.match(busy, "ruler").length, 0, "a recording runs: the screen cannot be frozen");
        verify(runId(busy, "capture.draw"), "but it can be drawn on");
        compare(calls, ["tool:color", "tool:ruler", "tool:draw"]);
    }

    // Show Clicks (ADR-0079 section 5): one row whose title reads its state, only with the compositor extension's capability.
    function test_showClicks() {
        const act = {tool: rec("tool"), showClicks: rec("showClicks"), findPointer: rec("findPointer")};
        const row = st => Commands.find(reg(Builtin.captureCommands(words(), st, act, refuses)), "set.clicks");
        compare(row({idle: false, canShowClicks: true, showClicks: false}).title, "Turn Show Clicks On", "a recording changes nothing to it");
        compare(row({idle: true, canShowClicks: true, showClicks: true}).title, "Turn Show Clicks Off");
        const without = reg(Builtin.captureCommands(words(), {idle: true, canShowClicks: false, showClicks: false}, act, refuses));
        compare(Commands.match(without, "show clicks").length, 0);
        verify(runId(reg(Builtin.captureCommands(words(), {idle: true, canShowClicks: true, showClicks: false}, act, refuses)), "set.clicks"));
        compare(calls, ["showClicks:true"]);
        // Find Pointer needs no extension: Hyprland says where the pointer is.
        verify(runId(without, "pointer.find"));
        compare(calls, ["showClicks:true", "findPointer"]);
    }

    function test_nothingRunsWhileLocked() {
        locked = true;
        const r = reg(Builtin.systemCommands(words(), sysState(), sysAct(), refuses)
            .concat(Builtin.captureCommands(words(), {idle: true}, {tool: rec("tool")}, refuses))
            .concat(Builtin.windowCommands(words(), ctx(), winAct(), refuses))
            .concat(Builtin.toolCommands(toolWords(), toolState(), toolAct(), refuses))
            .concat(Builtin.toggleCommands(words(), togState(), togAct(), refuses)));
        for (const e of r.entries)
            runId(r, e.id);
        compare(calls, []);
        locked = false;
        runId(r, "set.wifi");
        compare(calls, ["wifi:false"]);
    }

    // ---- the small tools (A11-41) ----

    function toolState(extra) {
        return Object.assign({canHibernate: true, wireless: "", trackpad: {present: true, off: false}}, extra || {});
    }
    function toolAct() {
        return {timer: rec("timer"), cities: rec("cities"), hibernate: rec("hibernate"), trackpad: rec("trackpad"), wireless: rec("wireless")};
    }
    function toolWords() {
        return words({cities: "World Clock", citiesWords: ["time in other cities"], hibernate: "Hibernate", hibernateWords: [], wirelessOn: "Connect a Wireless Display", wirelessOff: "Disconnect the Wireless Display", wirelessWords: ["television"], wirelessHint: "Show this computer’s picture on a television", trackpadOn: "Turn Trackpad On", trackpadOff: "Turn Trackpad Off", trackpadWords: [], timer: "New Timer or Reminder", timerWords: [], timerHint: "Or type it here"});
    }

    function test_timerField() {
        const r = reg(Builtin.toolCommands(toolWords(), toolState(), toolAct(), refuses));
        for (const q of ["timer", "minuteur", "rappel", "reminder"])
            compare(Commands.match(r, q)[0].cmd.id, "sys.timer", q);
        verify(runId(r, "sys.timer"));
        compare(calls, ["timer"]);
    }

    // Hibernate: only where the computer can, and "veille" alone is Sleep's.
    function test_hibernate() {
        const r = reg(Builtin.toolCommands(toolWords(), toolState(), toolAct(), refuses));
        for (const q of ["hibernate", "veille prolongée", "hiberner"])
            verify(Commands.match(r, q)[0].cmd.id === "sys.hibernate" && Commands.ordered(Commands.match(r, q)[0].cmd, q, false), q);
        verify(!Commands.ordered(Commands.find(r, "sys.hibernate"), "veille", false));
        verify(runId(r, "sys.hibernate"));
        compare(calls, ["hibernate"]);
        verify(!runId(reg(Builtin.toolCommands(toolWords(), toolState({canHibernate: false}), toolAct(), refuses)), "sys.hibernate"));
    }

    function test_cities() {
        const r = reg(Builtin.toolCommands(toolWords(), toolState(), toolAct(), refuses));
        for (const q of ["world clock", "fuseaux horaires", "other cities"])
            verify(Commands.match(r, q)[0].cmd.id === "sys.cities" && Commands.ordered(Commands.match(r, q)[0].cmd, q, false), q);
        verify(!Commands.ordered(Commands.find(r, "sys.cities"), "time", false) && !Commands.ordered(Commands.find(r, "sys.cities"), "heure", false));
        verify(runId(r, "sys.cities"));
        compare(calls, ["cities"]);
    }

    // The wireless display: found by the words people have for it, never by "display" or "screen" alone; connected, the row ends it.
    function test_wirelessDisplay() {
        const off = reg(Builtin.toolCommands(toolWords(), toolState(), toolAct(), refuses));
        for (const q of ["wireless display", "cast", "airplay", "télé", "écran sans fil"])
            verify(Commands.match(off, q)[0].cmd.id === "sys.wireless" && Commands.ordered(Commands.match(off, q)[0].cmd, q, false), q);
        for (const q of ["display", "screen", "écran"])
            verify(!Commands.ordered(Commands.find(off, "sys.wireless"), q, false), q);
        runId(off, "sys.wireless");
        const on = reg(Builtin.toolCommands(toolWords(), toolState({wireless: "Living Room"}), toolAct(), refuses));
        compare(Commands.find(on, "sys.wireless").title, "Disconnect the Wireless Display");
        compare(Commands.find(on, "sys.wireless").subtitle, "Living Room");
        runId(on, "sys.wireless");
        compare(calls, ["wireless:true", "wireless:false"]);
    }

    // The trackpad: naming it never turns it off, asking for it does; only where there is one.
    function test_trackpad() {
        const on = reg(Builtin.toolCommands(toolWords(), toolState(), toolAct(), refuses));
        verify(!Commands.ordered(Commands.find(on, "set.trackpad"), "trackpad", false) && Commands.ordered(Commands.find(on, "set.trackpad"), "couper le pavé tactile", true));
        runId(on, "set.trackpad");
        const off = reg(Builtin.toolCommands(toolWords(), toolState({trackpad: {present: true, off: true}}), toolAct(), refuses));
        compare(Commands.find(off, "set.trackpad").title, "Turn Trackpad On");
        verify(Commands.ordered(Commands.match(off, "touchpad")[0].cmd, "touchpad", false), "off, one word brings it back");
        runId(off, "set.trackpad");
        compare(calls, ["trackpad:true", "trackpad:false"]);
        verify(!runId(reg(Builtin.toolCommands(toolWords(), toolState({trackpad: {present: false, off: false}}), toolAct(), refuses)), "set.trackpad"));
    }

    // ---- S3 ----

    function test_placesMapToTileArgs() {
        const r = reg(Builtin.windowCommands(words(), ctx(), winAct(), refuses));
        for (const place of Object.keys(places)) {
            calls = [];
            verify(runId(r, "win.tile." + place), place);
            compare(calls, ["tile:" + place]);
        }
        for (const layout of Object.keys(layouts)) {
            calls = [];
            verify(runId(r, "win.arrange." + layout), layout);
            compare(calls, ["arrange:" + layout]);
        }
        calls = [];
        runId(r, "win.display.next");
        runId(r, "win.display.previous");
        runId(r, "win.minimize");
        runId(r, "win.fullscreen");
        compare(calls, ["nextOutput:right", "nextOutput:left", "minimize", "fullscreen"]);
        compare(Commands.find(r, "win.tile.left").title, "Move Window: Left");
        compare(Commands.find(r, "win.tile.previous").title, "Return to Previous Size");
    }

    // The person's own layouts come with the built-in ones, then the active one; the layout commands need no window
    // (docs/specs/tiling.md TL37, TL38).
    function test_ownLayoutsAndTheActiveOne() {
        const act = Object.assign({arrangeActive: () => calls.push("arrangeActive")}, winAct());
        const texts = words();
        const r = reg(Builtin.windowCommands(texts, ctx({ownLayouts: [{id: "user-1", name: "Desk"}]}), act, refuses)
            .concat(Builtin.layoutCommands(texts, {canArrange: true, canEditLayouts: true}, {
                nextLayout: () => calls.push("next"), editLayouts: () => calls.push("edit")}, refuses)));
        calls = [];
        for (const id of ["win.arrange.user-1", "win.arrange.active", "layout.next", "layout.edit"])
            verify(runId(r, id), id);
        compare(calls, ["arrangeOwn:user-1", "arrangeActive", "next", "edit"]);
        verify(Commands.match(r, "desk").some(h => h.cmd.id === "win.arrange.user-1"));
        verify(Commands.match(r, "edit layouts").some(h => h.cmd.id === "layout.edit"));
        const none = reg(Builtin.layoutCommands(texts, {canArrange: true, canEditLayouts: false}, {nextLayout: () => {}, editLayouts: () => calls.push("edit")}, refuses));
        calls = [];
        verify(!runId(none, "layout.edit"));
        compare(calls, []);
    }

    // What a row sets through the closed list is in it (Steps.js): a value it does not have would do nothing, without a word.
    function test_whatRowsSetIsInTheClosedList() {
        const asked = [];
        const set = (action, value) => asked.push({action: action, value: value});
        const onWindow = (action, value) => asked.push({action: action, value: value, window: "a1"});
        const system = Object.assign(sysAct(), {set: set});
        const windows = Object.assign(winAct(), {tile: v => onWindow("place", v), arrange: v => onWindow("arrange", v), minimize: () => onWindow("minimize", "on"),
            arrangeActive: () => {}});
        const toggles = Object.assign({wifi: () => {}, bluetooth: () => {}, airplane: () => {}, awake: () => {}, awakeFor: () => {}}, {set: set});
        const rows = Builtin.systemCommands(words(), sysState({appearance: ""}), system, refuses)
            .concat(Builtin.systemCommands(words(), sysState({appearance: "", dark: false, muted: true, playing: true}), system, refuses))
            .concat(Builtin.windowCommands(words(), ctx({ownLayouts: [{id: "user-1", name: "Desk"}]}), windows, refuses))
            .concat(Builtin.toggleCommands(words(), togState(), toggles, refuses));
        for (const row of rows)
            row.run([], "test");
        verify(asked.length > 30, "" + asked.length);
        compare(asked.filter(s => !Steps.valid(s)), []);
    }

    // The rows that keep a command and keep a window on top have words of their own.
    function test_theTwoRowsThatKeep() {
        const r = reg(Builtin.systemCommands(words(), sysState({last: ["Dark Appearance"]}), sysAct(), refuses).concat(Builtin.windowCommands(words(), ctx(), winAct(), refuses)));
        compare(Commands.find(r, "sys.keep").keywords, ["keep"]);
        compare(Commands.find(r, "win.keep").keywords, ["above the others"]);
    }

    function test_windowCommandsUnavailableWithoutFeatures() {
        let r = reg(Builtin.windowCommands(words(), ctx({canTile: false, canArrange: false, canMoveOutput: false, canMinimize: false}), winAct(), refuses));
        verify(!runId(r, "win.tile.left"));
        verify(!runId(r, "win.arrange.quarters"));
        verify(!runId(r, "win.display.next"));
        verify(!runId(r, "win.minimize"));
        compare(calls, []);
        verify(runId(r, "win.fullscreen"));   // needs no plugin feature
        compare(Commands.find(r, "win.fullscreen").title, "Enter Full Screen");
        r = reg(Builtin.windowCommands(words(), ctx({fullscreen: true}), winAct(), refuses));
        compare(Commands.find(r, "win.fullscreen").title, "Exit Full Screen");
    }

    function test_keepOnTopFollowsTheWindow() {
        let r = reg(Builtin.windowCommands(words(), ctx(), winAct(), refuses));
        calls = [];
        verify(runId(r, "win.keep"));
        r = reg(Builtin.windowCommands(words(), ctx({kept: true}), winAct(), refuses));
        verify(runId(r, "win.keep"));
        compare(calls, ["keep:true", "keep:false"]);
        verify(!runId(reg(Builtin.windowCommands(words(), ctx({canKeep: false}), winAct(), refuses)), "win.keep"), "nothing without the plugin's keep-on-top");
    }

    function test_liveMiniaturesOpenAndClose() {
        const acts = {nextLayout: () => {}, editLayouts: () => {}, closeMiniatures: () => calls.push("close all")};
        const r = (has, open) => reg(Builtin.windowCommands(words(), ctx({hasMiniature: has}), winAct(), refuses)
            .concat(Builtin.layoutCommands(words(), {canArrange: true, canEditLayouts: true, miniatures: open}, acts, refuses)));
        calls = [];
        verify(runId(r(false, 0), "win.miniature"));
        verify(!runId(r(false, 0), "miniatures.close"), "none is open");
        verify(!runId(r(true, 1), "win.miniature"), "the window has one");
        verify(runId(r(true, 1), "miniatures.close"));
        compare(calls, ["miniature", "close all"]);
    }

    // Mise en place (docs/specs/window-tools.md § 3): one command for each set, found by its name.
    function test_setsOpenByTheirName() {
        const acts = {nextLayout: () => {}, editLayouts: () => {}, closeMiniatures: () => {}, openSet: id => calls.push("open " + id), saveSet: () => calls.push("save"), manageSets: () => calls.push("sheet")};
        const r = (sets, room) => reg(Builtin.layoutCommands(words(), {canArrange: true, canEditLayouts: true, miniatures: 0, sets: sets, canSaveSet: room}, acts, refuses));
        const two = [{id: "set-1", name: "Morning"}, {id: "set-4", name: "Edit film"}];
        calls = [];
        compare(Commands.find(r(two, true), "windowset.set-4").title, "Mise en Place: Edit film");
        verify(Commands.match(r(two, true), "morning").some(h => h.cmd.id === "windowset.set-1"));
        for (const id of ["windowset.set-4", "windowset.save", "windowset.manage"])
            verify(runId(r(two, true), id), id);
        compare(calls, ["open set-4", "save", "sheet"]);
        verify(!runId(r(two, false), "windowset.save"), "no room for another one");
        verify(!runId(r([], true), "windowset.manage"), "none to show");
    }

    function test_windowCommandsDroppedWithoutTarget() {
        const r = reg(Builtin.windowCommands(words(), ctx({hasTarget: false}), winAct(), refuses));
        for (const e of r.entries)
            verify(!runId(r, e.id), e.id);
        compare(calls, []);
        compare(Commands.match(r, "window").length, 0);
    }

    // ---- S6 ----

    function test_togglesTitlesFollowState() {
        let r = reg(Builtin.toggleCommands(words(), togState(), togAct(), refuses));
        compare(Commands.find(r, "set.wifi").title, "Turn Wi-Fi Off");
        compare(Commands.find(r, "set.wifi").subtitle, "On");
        compare(Commands.find(r, "set.bluetooth").title, "Turn Bluetooth On");
        compare(Commands.find(r, "set.bluetooth").subtitle, "Off");
        compare(Commands.find(r, "set.airplane").title, "Turn Airplane Mode On");
        compare(Commands.find(r, "set.calm").title, "Turn Do Not Disturb On");
        compare(Commands.find(r, "set.nightlight").title, "Turn Night Light On");
        r = reg(Builtin.toggleCommands(words(), togState({wifi: {available: true, on: false}, nightLight: {available: true, on: true}}), togAct(), refuses));
        compare(Commands.find(r, "set.wifi").title, "Turn Wi-Fi On");
        compare(Commands.find(r, "set.nightlight").title, "Turn Night Light Off");
        compare(Commands.match(r, "wifi")[0].cmd.id, "set.wifi");
    }

    // The lists of shortcuts call a command by one name, whatever its state is when it gets its keys (ADR-0097).
    function test_oneNameWhateverTheState() {
        const on = {available: true, on: true, until: 0, untilText: ""};
        const off = {available: true, on: false, until: 0, untilText: ""};
        const both = [on, off].map(s => reg([
            Builtin.toggleCommands(words(), togState({wifi: s, bluetooth: s, airplane: s, calm: s, nightLight: s, awake: s}), togAct(), refuses),
            Builtin.windowCommands(words(), ctx({kept: s.on, fullscreen: s.on}), winAct(), refuses)].reduce((a, b) => a.concat(b))));
        const name = e => e.name ?? e.title;
        let followed = 0;
        for (const e of both[0].entries) {
            const other = Commands.find(both[1], e.id);
            compare(name(e), name(other), e.id);
            followed += e.title !== other.title ? 1 : 0;
        }
        compare(followed, 8, "the titles that follow a state");
        compare(name(Commands.find(both[0], "set.wifi")), "Turn Wi-Fi On / Turn Wi-Fi Off");
    }

    // The order of a command's variants does not depend on the language: a language whose titles START with the name ("Ne pas
    // déranger jusqu'à demain") ranks the toggle first like English does, because the localized name is a keyword of all three.
    function test_calmVariantsKeepTheirOrderInEveryLanguage() {
        // The words BuiltinCommands.qml hands over: the localized name (calmName) and the other keywords, not the name in calmWords.
        const en = reg(Builtin.toggleCommands(words({calmName: "do not disturb", calmWords: ["focus"]}), togState(), togAct(), refuses));
        compare(Commands.match(en, "do not disturb")[0].cmd.id, "set.calm");
        const fr = words({calmTurnOn: "Activer Ne pas déranger", calmTurnOff: "Désactiver Ne pas déranger", calmHour: "Ne pas déranger pendant 1 heure",
            calmTomorrow: "Ne pas déranger jusqu’à demain", calmName: "ne pas déranger", calmWords: ["concentration"]});
        const r = reg(Builtin.toggleCommands(fr, togState(), togAct(), refuses));
        const ids = Commands.match(r, "ne pas déranger").map(h => h.cmd.id);
        compare(ids.slice(0, 3), ["set.calm", "set.calm.hour", "set.calm.tomorrow"]);
    }

    // Lot 5 and Q-42 (R-4.8.5: Ne pas déranger and Concentration -> Calme / Calm, one mode): the toggles carry the lexicon's name, the toggle still ranks before the
    // timed ones for its name, and the former name still finds them (a keyword in every language and an English alias).
    function test_calmIsTheToggleAndDoNotDisturbStillFindsIt() {
        const en = words({calmTurnOn: "Turn Calm On", calmTurnOff: "Turn Calm Off", calmHour: "Calm for 1 Hour",
            calmTomorrow: "Calm Until Tomorrow", calmName: "calm", calmWords: ["quiet", "do not disturb", "focus", "silence", "notifications"]});
        const r = reg(Builtin.toggleCommands(en, togState(), togAct(), refuses));
        compare(Commands.find(r, "set.calm").title, "Turn Calm On");
        compare(Commands.match(r, "calm").map(h => h.cmd.id).slice(0, 3), ["set.calm", "set.calm.hour", "set.calm.tomorrow"]);
        compare(Commands.match(r, "do not disturb")[0].cmd.id, "set.calm");
        const fr = words({calmTurnOn: "Activer Calme", calmTurnOff: "Désactiver Calme", calmHour: "Calme pendant 1 heure",
            calmTomorrow: "Calme jusqu’à demain", calmName: "calme", calmWords: ["silence", "ne pas déranger", "concentration", "notifications"]});
        const rf = reg(Builtin.toggleCommands(fr, togState(), togAct(), refuses));
        compare(Commands.match(rf, "calme").map(h => h.cmd.id).slice(0, 3), ["set.calm", "set.calm.hour", "set.calm.tomorrow"]);
        compare(Commands.match(rf, "ne pas déranger")[0].cmd.id, "set.calm");
        // The English aliases work in every language: the former name and the new one.
        verify(Commands.match(rf, "do not disturb").some(h => h.cmd.id === "set.calm"));
        verify(Commands.match(rf, "quiet").some(h => h.cmd.id === "set.calm"));
    }

    // The query and the title are compared without punctuation, and a no-break space is a space.
    // "heure" and "demain" are words of the timed rows' titles and ask for no Calm (audit S1-27); Calm's own words do.
    function test_timeWordsDoNotTurnCalmOn() {
        const fr = {calmTurnOn: "Activer Calme", calmHour: "Calme pendant 1 heure", calmTomorrow: "Calme jusqu’à demain", calmName: "calme", calmWords: ["silencieux", "ne pas déranger"]};
        const r = reg(Builtin.toggleCommands(words(fr), togState(), togAct(), refuses));
        const ordered = q => Commands.match(r, q).filter(h => Commands.ordered(h.cmd, q, false)).map(h => h.cmd.id);
        compare(ordered("heure"), []);
        compare(ordered("1 heure"), []);
        compare(ordered("demain"), []);
        verify(Commands.match(r, "heure").length > 0, "the row is still listed");
        compare(ordered("calme 1 heure"), ["set.calm.hour"]);
        compare(ordered("silence demain")[0], "set.calm.tomorrow");
        compare(ordered("calme")[0], "set.calm");
    }

    // Emoji & Characters is found by its everyday names (audit A13-05).
    function test_emojiIsFound() {
        const r = reg(Builtin.systemCommands(words(), sysState(), sysAct(), refuses));
        for (const q of ["emoji", "émoji", "emojis", "smiley", "symbole", "symbol", "caractères spéciaux", "accents"])
            compare(Commands.match(r, q)[0].cmd.id, "sys.emoji", q);
        for (const q of ["webcam", "phone camera", "caméra du téléphone"])
            compare(Commands.match(r, q)[0].cmd.id, "sys.phone.camera", q);
        for (const q of ["scan", "scanner", "numériser"])
            compare(Commands.match(r, q)[0].cmd.id, "sys.phone.scan", q);
    }

    function test_windowCommandsMatchWithoutPunctuationAndNbsp() {
        const r = reg(Builtin.windowCommands(words(), ctx(), winAct(), refuses));
        for (const w of ["move window left", "move window: left", "Move  Window:Left", "window left"])
            verify(Commands.match(r, w).some(h => h.cmd.title === "Move Window: Left"), w);
        const fr = words({tileFmt: "Déplacer la fenêtre : %1", tileWord: "fenêtre", places: Object.assign({}, places, {left: "À gauche"})});
        const r2 = reg(Builtin.windowCommands(fr, ctx(), winAct(), refuses));
        verify(Commands.match(r2, "deplacer la fenetre a gauche").some(h => h.cmd.title.indexOf("gauche") >= 0));
        verify(Commands.match(r2, "déplacer la fenêtre : à gauche").some(h => h.cmd.title.indexOf("gauche") >= 0));
    }

    function test_togglesCallTheControlCenterFunctionsWithTheOppositeState() {
        const r = reg(Builtin.toggleCommands(words(), togState(), togAct(), refuses));
        for (const id of ["set.wifi", "set.bluetooth", "set.airplane", "set.calm", "set.calm.hour", "set.calm.tomorrow", "set.nightlight", "set.awake", "set.awake.halfhour",
                          "set.awake.hour", "set.awake.twohours"])
            runId(r, id);
        compare(calls, ["wifi:false", "bluetooth:true", "airplane:true", "set:calm:on", "set:calm:hour", "set:calm:tomorrow", "set:nightlight:on", "awake:true", "awakeFor:halfHour",
                        "awakeFor:hour", "awakeFor:twoHours"]);
    }

    function test_togglesNeedTheirService() {
        const none = {available: false, on: false};
        const r = reg(Builtin.toggleCommands(words(), togState({wifi: none, bluetooth: none, airplane: none, nightLight: none}), togAct(), refuses));
        for (const id of ["set.wifi", "set.bluetooth", "set.airplane", "set.nightlight"])
            verify(!runId(r, id), id);
        compare(Commands.match(r, "bluetooth").length, 0);
        verify(runId(r, "set.calm"));
    }

    function test_calmForOffersOnlyWhenOffAndShowsTheDeadline() {
        const on = {available: true, on: true, until: 1, untilText: "3:00 PM"};
        const r = reg(Builtin.toggleCommands(words(), togState({calm: on}), togAct(), refuses));
        verify(!runId(r, "set.calm.hour"));
        verify(!runId(r, "set.calm.tomorrow"));
        compare(Commands.find(r, "set.calm").title, "Turn Do Not Disturb Off");
        compare(Commands.find(r, "set.calm").subtitle, "On until 3:00 PM");
    }

    // Stay Awake (R-6.14.8, ADR-0079 section 3.4): the toggle first, then its durations, in every language; while it is on, the one
    // command turns it off and says until when.
    function test_stayAwake() {
        let r = reg(Builtin.toggleCommands(words(), togState(), togAct(), refuses));
        const ids = ["set.awake", "set.awake.halfhour", "set.awake.hour", "set.awake.twohours"];
        compare(Commands.match(r, "stay awake").map(h => h.cmd.id).slice(0, 4), ids);
        compare(Commands.find(r, "set.awake").title, "Turn Stay Awake On");
        const fr = words({awakeTurnOn: "Activer Rester éveillé", awakeTurnOff: "Désactiver Rester éveillé", awakeHalfHour: "Rester éveillé pendant 30 minutes",
            awakeHour: "Rester éveillé pendant 1 heure", awakeTwoHours: "Rester éveillé pendant 2 heures", awakeName: "rester éveillé", awakeWords: []});
        r = reg(Builtin.toggleCommands(fr, togState(), togAct(), refuses));
        compare(Commands.match(r, "rester éveillé")[0].cmd.id, "set.awake");
        r = reg(Builtin.toggleCommands(words(), togState({awake: {on: true, until: 1, untilText: "3:00 PM"}}), togAct(), refuses));
        compare(Commands.match(r, "stay awake").map(h => h.cmd.id), ["set.awake"]);
        compare(Commands.find(r, "set.awake").title, "Turn Stay Awake Off");
        compare(Commands.find(r, "set.awake").subtitle, "On until 3:00 PM");
        calls = [];
        runId(r, "set.awake");
        compare(calls, ["awake:false"]);
    }

    function test_allIdsAreValidAndDistinct() {
        const all = Builtin.systemCommands(words(), sysState(), sysAct(), refuses)
            .concat(Builtin.captureCommands(words(), {idle: true}, {tool: rec("tool")}, refuses))
            .concat(Builtin.windowCommands(words(), ctx(), winAct(), refuses))
            .concat(Builtin.toggleCommands(words(), togState(), togAct(), refuses));
        const r = Commands.build([all]);
        compare(r.errors, []);
        compare(r.entries.length, all.length);
        // Not colliding with the five system commands of Commands.systemCommands.
        for (const e of all)
            verify(!/^sys\.(lock|sleep|restart|shutdown|logout)$/.test(e.id), e.id);
    }
}
