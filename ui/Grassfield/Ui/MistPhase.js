.pragma library

// Highland Mist follows the time of day (owner decision Q-52, ADR-0075; docs/design-system.md sections 4 and 7): the Mist's tint
// and the colour of the elevation shadows take the phase the wallpaper shows (dawn, day, evening, night), where the surface's
// output shows a wallpaper with phases, while the Mist is not opaque and Increase Contrast is off; anywhere else the day's.
// A change of phase glides in steps of one unit of 255 on the channel that moves most, over the wallpaper's phase fade.
// Pure functions, no state: Appearance holds the state, these compute.

const PHASES = ["dawn", "day", "evening", "night"];

function valid(phase) {
    return PHASES.indexOf(phase) >= 0;
}

function capital(s) {
    return s.charAt(0).toUpperCase() + s.substring(1);
}

// The colours of a phase: {light, dark, shadow} ("#RRGGBB"). Day, an empty or unknown phase: the day's own (the palettes'
// tints, mist.tintLight and mist.tintDark, and their shadow colours); the others from mist.tint<Light|Dark><Phase> and
// shadow.color<Phase>. `tokens` is Tokens (or a stand-in with the same names).
function colours(phase, tokens) {
    if (!valid(phase) || phase === "day")
        return {light: upper(tokens.colorLight.materialTint), dark: upper(tokens.colorDark.materialTint), shadow: upper(tokens.colorDark.shadow)};
    const p = capital(phase);
    return {light: upper(tokens["mistTintLight" + p]), dark: upper(tokens["mistTintDark" + p]), shadow: upper(tokens["shadowColor" + p])};
}

function upper(hex) {
    return String(hex).toUpperCase();
}

// "#RRGGBB" -> [r, g, b] (0..255).
function channels(hex) {
    const h = String(hex).replace("#", "");
    const six = h.length === 8 ? h.substring(2) : h;
    return [0, 2, 4].map(i => parseInt(six.substring(i, i + 2), 16));
}

function hexOf(c) {
    return "#" + c.map(v => {
        const s = Math.max(0, Math.min(255, Math.round(v))).toString(16).toUpperCase();
        return s.length < 2 ? "0" + s : s;
    }).join("");
}

// `a` toward `b` by `share` (0..1), channel by channel, rounded to a channel value.
function mix(a, b, share) {
    const s = Math.max(0, Math.min(1, share));
    const ca = channels(a);
    const cb = channels(b);
    return hexOf(ca.map((v, i) => v + (cb[i] - v) * s));
}

// Two colour sets {light, dark, shadow} mixed by `share`.
function mixColours(from, to, share) {
    return {light: mix(from.light, to.light, share), dark: mix(from.dark, to.dark, share), shadow: mix(from.shadow, to.shadow, share)};
}

// The steps of a glide from one colour set to another: the largest change of one channel (in units of 255), so that each step
// moves every channel by one unit at most; 0 when nothing changes.
function steps(from, to) {
    let most = 0;
    for (const key of ["light", "dark", "shadow"]) {
        const a = channels(from[key]);
        const b = channels(to[key]);
        for (let i = 0; i < 3; i++)
            most = Math.max(most, Math.abs(a[i] - b[i]));
    }
    return most;
}

// A glide of `ms` from `from` to `to`: {steps, interval} (interval in ms, at least 1); {steps: 0} for a cut (no length, or
// nothing to change).
function plan(from, to, ms) {
    const n = steps(from, to);
    if (n <= 0 || !(ms > 0))
        return {steps: 0, interval: 0};
    return {steps: n, interval: Math.max(1, Math.floor(ms / n))};
}

// The share of the glide after `step` of `total` steps (1 for a cut).
function share(step, total) {
    return total > 0 ? Math.max(0, Math.min(1, step / total)) : 1;
}

// How a change of the day's phase shows: "phase" (the slow glide) between two known phases; "cut" for the first phase known (at
// start, as the wallpaper's first phase) and for a phase that becomes unknown (the day's colours at once); "none" when nothing
// changed. Anything but the four phases reads as unknown ("").
function transition(last, next) {
    const a = valid(last) ? last : "";
    const b = valid(next) ? next : "";
    if (a === b)
        return "none";
    return a === "" || b === "" ? "cut" : "phase";
}

// Whether a wallpaper settled on screen has phases: the Grassfield artwork with the variant "Time of day"
// (WallpaperConfig.artworkVariantFor gives it the phase), not a picture, a colour, another artwork or a fixed variant.
function phasedWallpaper(desc, choice) {
    return !!desc && desc.kind === "art" && (desc.artwork === undefined || desc.artwork === "" || desc.artwork === "grassfield") && choice === "timeOfDay";
}

// Whether a surface takes the phase colours: its output shows a wallpaper with phases (`phased`), the Mist is not opaque
// (`transparency` > 0: Reduce Transparency and the Opaque level give 0) and Increase Contrast is off.
function open(phased, transparency, increaseContrast) {
    return phased === true && transparency > 0 && !increaseContrast;
}
