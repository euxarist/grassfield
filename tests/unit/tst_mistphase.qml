import QtQuick
import QtTest
import Grassfield.Ui

// Highland Mist follows the time of day (owner decision Q-52, ADR-0075; docs/design-system.md sections 4 and 7): the phase to its
// colours (MistPhase.js, pure), the gates that keep the day's (Increase Contrast, Reduce Transparency, the Opaque level, an output
// whose wallpaper has no phases), the glide over wallpaper.phaseFadeMs in steps of one unit of 255 and its Reduce Motion form,
// what a Material draws, and the shell's wiring (read from the sources: the shell needs Quickshell).
TestCase {
    id: testCase
    name: "MistPhase"
    width: 400
    height: 300
    visible: true
    when: windowShown

    Component {
        id: materialComponent
        Material {
            x: 30
            y: 40
            width: 200
            height: 120
            mistClass: "panel"
        }
    }

    function source(path) {
        const xhr = new XMLHttpRequest();
        xhr.open("GET", Qt.resolvedUrl("../../" + path), false);
        xhr.send();
        verify(xhr.responseText.length > 0, path);
        return xhr.responseText;
    }

    // Back to no phase at once (a cut), every gate open, the defaults.
    function cleanup() {
        Appearance.dayPhase = "";
        Appearance.mistPhased = {};
        Appearance.dark = false;
        Appearance.increaseContrast = false;
        Appearance.reduceTransparency = false;
        Appearance.reduceMotion = false;
        Appearance.transparency = Tokens.materialDefaultTransparency;
        Appearance.mistLevel = "mist";
    }

    function init() {
        Appearance.dark = false;
    }

    function hex(c) {
        return String(Qt.color(c)).toUpperCase();
    }

    // A phase reached without a glide: known first (a cut), the glide (if any) run to its end.
    function settle(phase) {
        Appearance.dayPhase = phase;
        while (Appearance.mistGlideTimer.running)
            Appearance.mistGlideTimer.triggered();
        compare(Appearance.mistStep, Appearance.mistSteps);
    }

    function test_thePhasesMapToTheirTokens() {
        const day = MistPhase.colours("day", Tokens);
        compare(day.light, Tokens.mistTintLight.toUpperCase(), "day keeps today's light tint");
        compare(day.dark, Tokens.mistTintDark.toUpperCase(), "day keeps today's dark tint");
        compare(day.shadow, Tokens.colorDark.shadow.toUpperCase(), "day keeps the black shadow");
        compare(Tokens.colorLight.shadow.toUpperCase(), Tokens.colorDark.shadow.toUpperCase(), "one day shadow for both appearances");
        compare(Tokens.colorLight.materialTint, Tokens.mistTintLight, "the palette's tint is the Mist's");
        compare(Tokens.colorDark.materialTint, Tokens.mistTintDark);
        const want = {
            dawn: [Tokens.mistTintLightDawn, Tokens.mistTintDarkDawn, Tokens.shadowColorDawn],
            evening: [Tokens.mistTintLightEvening, Tokens.mistTintDarkEvening, Tokens.shadowColorEvening],
            night: [Tokens.mistTintLightNight, Tokens.mistTintDarkNight, Tokens.shadowColorNight]
        };
        for (const phase in want) {
            const c = MistPhase.colours(phase, Tokens);
            compare(c.light, want[phase][0].toUpperCase(), phase);
            compare(c.dark, want[phase][1].toUpperCase(), phase);
            compare(c.shadow, want[phase][2].toUpperCase(), phase);
            // A phase tint is near the day's (no channel more than 10 units of 255), a phase shadow a near-black.
            verify(MistPhase.steps({light: c.light, dark: c.dark, shadow: day.shadow}, day) <= 10, phase + " tint stays near the day's");
            verify(MistPhase.steps({light: day.light, dark: day.dark, shadow: c.shadow}, day) <= 26, phase + " shadow stays near black");
        }
        // Anything else is the day's (the artwork shows its evening before the phase is known: the Mist keeps the day's).
        for (const other of ["", "noon", null, undefined, 3])
            compare(JSON.stringify(MistPhase.colours(other, Tokens)), JSON.stringify(day), String(other));
    }

    function test_theMixAndTheSteps() {
        compare(MistPhase.mix("#000000", "#0A1420", 0.5), "#050A10");
        compare(MistPhase.mix("#000000", "#0A1420", 0), "#000000");
        compare(MistPhase.mix("#000000", "#0A1420", 1), "#0A1420");
        compare(MistPhase.mix("#000000", "#0A1420", 7), "#0A1420", "the share is clamped");
        compare(MistPhase.mix("#FF000000", "#FF0A1420", 1), "#0A1420", "an alpha byte is ignored");
        const day = MistPhase.colours("day", Tokens);
        const evening = MistPhase.colours("evening", Tokens);
        // The channel that moves most: the evening shadow's red, 0x1A.
        compare(MistPhase.steps(day, evening), 26);
        compare(MistPhase.steps(day, day), 0);
        compare(JSON.stringify(MistPhase.plan(day, evening, 20000)), JSON.stringify({steps: 26, interval: 769}));
        compare(MistPhase.plan(day, evening, 0).steps, 0, "no length: a cut");
        compare(MistPhase.plan(day, day, 20000).steps, 0, "nothing to change: a cut");
        verify(MistPhase.plan(day, evening, 10).interval >= 1);
        compare(MistPhase.share(0, 26), 0);
        compare(MistPhase.share(13, 26), 0.5);
        compare(MistPhase.share(30, 26), 1);
        compare(MistPhase.share(0, 0), 1, "a cut is whole at once");
        // Each step moves every channel by one unit at most.
        for (let i = 1; i <= 26; i++) {
            const a = MistPhase.mixColours(day, evening, MistPhase.share(i - 1, 26));
            const b = MistPhase.mixColours(day, evening, MistPhase.share(i, 26));
            verify(MistPhase.steps(a, b) <= 1, "step " + i);
        }
    }

    function test_theTransitions() {
        compare(MistPhase.transition("", "evening"), "cut", "the first phase known");
        compare(MistPhase.transition("evening", "night"), "phase");
        compare(MistPhase.transition("night", "night"), "none");
        compare(MistPhase.transition("night", ""), "cut", "a phase that becomes unknown");
        compare(MistPhase.transition("noon", "dawn"), "cut");
        compare(MistPhase.transition("", "noon"), "none");
    }

    function test_whichWallpapersHavePhases() {
        verify(MistPhase.phasedWallpaper({kind: "art", artwork: "grassfield"}, "timeOfDay"));
        verify(MistPhase.phasedWallpaper({kind: "art"}, "timeOfDay"), "the artwork named by default");
        for (const choice of ["automatic", "light", "dark", "", undefined])
            verify(!MistPhase.phasedWallpaper({kind: "art", artwork: "grassfield"}, choice), "a fixed variant: " + choice);
        for (const art of ["meadow", "rows", "ridgeline"])
            verify(!MistPhase.phasedWallpaper({kind: "art", artwork: art}, "timeOfDay"), "another artwork: " + art);
        verify(!MistPhase.phasedWallpaper({kind: "picture", file: "/x.jpg"}, "timeOfDay"), "a picture");
        verify(!MistPhase.phasedWallpaper({kind: "color", color: "#336699"}, "timeOfDay"), "a colour");
        verify(!MistPhase.phasedWallpaper(null, "timeOfDay"));
    }

    function test_theGates() {
        verify(MistPhase.open(true, 0.25, false));
        verify(!MistPhase.open(false, 0.25, false), "no phases on the output");
        verify(!MistPhase.open(undefined, 0.25, false));
        verify(!MistPhase.open(true, 0, false), "opaque");
        verify(!MistPhase.open(true, 0.25, true), "Increase Contrast");
        settle("evening");
        Appearance.dark = true;
        const evening = MistPhase.colours("evening", Tokens);
        Appearance.mistPhased = {"out-1": true};
        compare(hex(Appearance.mistTintOn("out-1", true)), evening.dark);
        compare(hex(Appearance.mistTintOn("out-1", false)), evening.light);
        compare(hex(Appearance.shadowOn("out-1")), evening.shadow);
        // Another output, the apps (no output known) and an output without phases: the day's.
        for (const other of ["out-2", ""]) {
            compare(hex(Appearance.mistTintOn(other, true)), Tokens.mistTintDark.toUpperCase(), other);
            compare(hex(Appearance.shadowOn(other)), hex(Appearance.colors.shadow), other);
        }
        // Each gate gives the day's back, at once, and its release the phase's.
        const gates = [
            ["increaseContrast", true, false],
            ["reduceTransparency", true, false],
            ["mistLevel", "opaque", "mist"],
            ["transparency", 0, Tokens.materialDefaultTransparency]
        ];
        for (const [key, on, off] of gates) {
            Appearance[key] = on;
            verify(!Appearance.mistPhaseShown("out-1"), key);
            compare(hex(Appearance.mistTintOn("out-1", true)), Tokens.mistTintDark.toUpperCase(), key);
            compare(hex(Appearance.shadowOn("out-1")), hex(Appearance.colors.shadow), key);
            Appearance[key] = off;
            compare(hex(Appearance.mistTintOn("out-1", true)), evening.dark, key + " released");
        }
        // The palettes never change: scrims, fills and checks keep the day's.
        compare(hex(Appearance.colors.materialTint), Tokens.mistTintDark.toUpperCase());
        compare(hex(Appearance.colors.shadow), Tokens.colorDark.shadow.toUpperCase());
    }

    function test_theGlideFollowsTheWallpapersFade() {
        Appearance.mistPhased = {"out-1": true};
        // The first phase known is a cut.
        Appearance.dayPhase = "day";
        verify(!Appearance.mistGlideTimer.running, "the first phase is a cut");
        compare(Appearance.mistPhaseNow.dark, Tokens.mistTintDark.toUpperCase());
        // A new phase glides over wallpaper.phaseFadeMs, one unit of 255 per step.
        Appearance.dayPhase = "evening";
        const plan = MistPhase.plan(MistPhase.colours("day", Tokens), MistPhase.colours("evening", Tokens), Tokens.wallpaperPhaseFadeMs);
        verify(Appearance.mistGlideTimer.running);
        compare(Appearance.mistGlideTimer.interval, plan.interval);
        compare(Appearance.mistSteps, plan.steps);
        compare(Appearance.mistPhaseNow.shadow, Tokens.colorDark.shadow.toUpperCase(), "nothing has moved yet");
        let last = Appearance.mistPhaseNow;
        for (let i = 0; i < plan.steps; i++) {
            Appearance.mistGlideTimer.triggered();
            verify(MistPhase.steps(last, Appearance.mistPhaseNow) <= 1, "step " + i);
            last = Appearance.mistPhaseNow;
        }
        verify(!Appearance.mistGlideTimer.running, "the glide ends");
        compare(JSON.stringify(Appearance.mistPhaseNow), JSON.stringify(MistPhase.colours("evening", Tokens)));
        // A change during a glide starts from where the colours are, not from the former phase's.
        Appearance.dayPhase = "night";
        for (let i = 0; i < 5; i++)
            Appearance.mistGlideTimer.triggered();
        const midway = Appearance.mistPhaseNow;
        Appearance.dayPhase = "dawn";
        compare(JSON.stringify(Appearance.mistFrom), JSON.stringify(midway), "retargeted from the colours on screen");
        compare(JSON.stringify(Appearance.mistPhaseNow), JSON.stringify(midway), "no jump at the retarget");
        compare(Appearance.mistSteps, MistPhase.steps(midway, MistPhase.colours("dawn", Tokens)));
    }

    function test_theGlidesReduceMotionForm() {
        Appearance.reduceMotion = true;
        settle("day");
        Appearance.dayPhase = "night";
        // A fade within motion.reducedMax (Appearance.duration).
        verify(Appearance.mistGlideTimer.interval * Appearance.mistSteps <= Tokens.motionReducedMax);
        tryVerify(() => !Appearance.mistGlideTimer.running, Tokens.motionReducedMax * 10);
        compare(JSON.stringify(Appearance.mistPhaseNow), JSON.stringify(MistPhase.colours("night", Tokens)));
    }

    function test_aMaterialDrawsItsOutputsPhase() {
        const m = createTemporaryObject(materialComponent, testCase);
        verify(m);
        settle("night");
        compare(hex(m.tintColor), Tokens.mistTintLight.toUpperCase(), "no phases on its output: the day's");
        const phased = {};
        phased[m.screenName] = true;
        Appearance.mistPhased = phased;
        compare(hex(m.tintColor), Tokens.mistTintLightNight.toUpperCase());
        compare(hex(m.fillColor).substring(3), Tokens.mistTintLightNight.toUpperCase().substring(1), "the fill is the phase tint");
        let shadow = null;
        for (let i = 0; i < m.children.length; i++) {
            if (m.children[i].objectName === "materialShadow")
                shadow = m.children[i];
        }
        verify(shadow);
        compare(hex(Qt.rgba(shadow.color.r, shadow.color.g, shadow.color.b, 1)), Tokens.shadowColorNight.toUpperCase(), "the shadow is the phase's");
        // The floor is judged on the tint drawn.
        compare(m.tintAlpha, Appearance.mistRaised(Appearance.mistTint("panel", m.transparency, null, Tokens.mistTintLightNight), m.transparency));
        Appearance.increaseContrast = true;
        compare(hex(m.tintColor), Tokens.mistTintLight.toUpperCase(), "Increase Contrast: the day's");
    }

    function test_theShellFeedsThePhase() {
        const shell = source("shell/shell.qml");
        verify(/property: "dayPhase"\s*\n\s*value: DayPhase\.shown/.test(shell), "the phase the artwork shows");
        verify(/property: "mistPhased"\s*\n\s*value: Backdrop\.phased/.test(shell), "the outputs with phases");
        const wall = source("shell/desktop/Wallpaper.qml");
        verify(wall.indexOf("Backdrop.reportPhased(win.modelData.name, VisualFixtures.wallpaperFile === \"\" && MistPhase.phasedWallpaper(desc, feed.cfg.artworkVariant));") >= 0, "reported when a wallpaper is settled");
        verify(/Component\.onDestruction: \{\s*if \(win\.modelData\)\s*Backdrop\.reportPhased\(win\.modelData\.name, false\);/.test(wall), "forgotten with its output");
        verify(source("shell/services/Backdrop.qml").indexOf("function reportPhased(output: string, on: bool): void {") >= 0);
        // The Mist users take their output's colours; the apps set neither property (their Mist is opaque: the day's).
        const material = source("ui/Grassfield/Ui/Material.qml");
        verify(material.indexOf("property color tintColor: Appearance.mistTintOn(root.screenName, Appearance.dark)") >= 0);
        verify(material.indexOf("Appearance.withAlpha(Appearance.shadowOn(root.screenName), root.shadowOpacity)") >= 0);
        for (const path of ["shell/notifications/NotificationList.qml", "shell/notifications/Banner.qml", "shell/notifications/FeedHead.qml"])
            verify(source(path).indexOf("Appearance.withAlpha(Appearance.mistTintOn(Screen.name, Appearance.dark), Appearance.fixedMistAlpha(Tokens.notificationCloseTintOpacity))") >= 0, path);
        for (const app of ["apps/settings/qml/SettingsAppearance.qml", "apps/files/qml/FilesAppearance.qml"]) {
            const text = source(app);
            verify(text.indexOf("\"dayPhase\"") < 0 && text.indexOf("\"mistPhased\"") < 0, app);
            verify(/property: "transparency"\s*\n\s*value: 0/.test(text), app + ": its Mist is opaque");
        }
    }
}
