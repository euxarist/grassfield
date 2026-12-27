.pragma library
.import "../platform/Minimized.js" as Minimized

// The tools an agent may call (ADR-0094 D-4, docs/specs/act.md), pure: what each one takes, and the step of the closed list (shell/search/
// Steps.js) it stands for. packaging/bin/grassfield-mcp describes the same list to the agent; the shell answers from this one, whatever a
// program says, and tests/shell/agent_link.sh holds the two together. Each tool sets a state and never toggles one; a window is named by the
// handle this channel was given for it.

// name -> the values each argument takes (all of them required). `asks`: only with the person's agreement (D-5); `window`: it is about one
// window; `states`: whether its state is among those the switch alone lets an agent read (a change that changes nothing is not asked).
const TOOLS = {
    read_desktop: {args: {}},
    list_windows: {args: {}, asks: true},
    set_appearance: {args: {appearance: ["light", "dark", "auto"]}, asks: true, states: true},
    step_volume: {args: {direction: ["up", "down"]}, asks: true},
    set_muted: {args: {muted: [true, false]}, asks: true, states: true},
    control_media: {args: {action: ["play", "pause", "next", "previous"]}, asks: true},
    set_calm: {args: {calm: ["on", "off", "hour", "tomorrow"]}, asks: true, states: true},
    set_night_light: {args: {on: [true, false]}, asks: true, states: true},
    place_window: {args: {window: "handle", place: Minimized.tilePlaces}, asks: true, window: true},
    arrange_windows: {args: {window: "handle", layout: Minimized.arrangeLayouts}, asks: true, window: true},
    minimize_window: {args: {window: "handle"}, asks: true, window: true}
};

function find(name) {
    return Object.prototype.hasOwnProperty.call(TOOLS, name) ? TOOLS[name] : null;
}

// Whether `args` holds the tool's arguments, each with a value of the list, and nothing else.
function valid(name, args) {
    const wanted = TOOLS[name].args;
    return Object.keys(args).length === Object.keys(wanted).length
        && Object.keys(wanted).every(k => wanted[k] === "handle" ? typeof args[k] === "string" && /^w[0-9a-f]{8}$/.test(args[k]) : wanted[k].indexOf(args[k]) >= 0);
}

// What one step of the volume adds or takes, in per cent: the volume keys' own (Audio.keyStep).
const VOLUME_STEP = 5;

// The step a valid call stands for; `address`: the window of its handle; `volume`: the volume now, 0 to 100.
function step(name, args, address, volume) {
    switch (name) {
    case "set_appearance":
        return {action: "appearance", value: args.appearance};
    case "step_volume":
        return {action: "volume", value: args.direction === "up" ? Math.min(100, volume + VOLUME_STEP) : Math.max(0, volume - VOLUME_STEP)};
    case "set_muted":
        return {action: "mute", value: args.muted ? "on" : "off"};
    case "control_media":
        return {action: "media", value: args.action};
    case "set_calm":
        return {action: "calm", value: args.calm};
    case "set_night_light":
        return {action: "nightlight", value: args.on ? "on" : "off"};
    case "place_window":
        return {action: "place", value: args.place, window: address};
    case "arrange_windows":
        return {action: "arrange", value: args.layout, window: address};
    case "minimize_window":
        return {action: "minimize", value: "on", window: address};
    }
    return null;
}

// The handles of a channel, {handle: {address, app, top}}, for the windows open now, `open` ([{address, app, top}], `top` the window itself); `random()`:
// 0 to 1. A window keeps its handle. The handle of a closed one is dropped and not given again: its address can be another window's later, of the
// same app too. The handle of one channel means
// nothing in the next, which an agent's memory could mix up if they were numbers.
function handles(known, open, random) {
    const out = {};
    for (const w of open) {
        let handle = Object.keys(known).find(h => known[h].address === w.address && known[h].app === w.app && known[h].top === w.top);
        if (handle === undefined) {
            do
                handle = "w" + Math.floor(random() * 0x100000000).toString(16).padStart(8, "0");
            while (known[handle] !== undefined || out[handle] !== undefined);
        }
        out[handle] = w;
    }
    return out;
}

// How long every program is refused without a request after the person refused `times` times in a row: 30 s, then twice as long each time, 8 min at
// most.
function refusedMs(times) {
    return 30000 * Math.pow(2, Math.min(times, 5) - 1);
}
