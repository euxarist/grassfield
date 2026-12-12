.pragma library

// The four Grassfield artworks (ADR-0040 step 2, ID-1): palettes from the `artwork.*` tokens and the procedural geometry of
// Meadow and Field Rows. Pure functions, used by GrassfieldArtwork.qml and the tests; deterministic (seeded), so a picture is
// the same at every start and on every output.

const ARTWORKS = ["grassfield", "meadow", "rows", "ridgeline"];
const PHASES = ["dawn", "day", "evening", "night"];
// The variant every caller gets without asking (the lock and the screen saver until step 4a): the artwork as it was.
const DEFAULT_VARIANT = "evening.dark";

function cap(s) {
    return s.charAt(0).toUpperCase() + s.substring(1);
}

// {artwork, phase, set}: a known artwork and variant; anything else reads as the Grassfield evening in the dark set.
function parse(artwork, variant) {
    const a = ARTWORKS.indexOf(artwork) >= 0 ? artwork : "grassfield";
    const v = typeof variant === "string" ? variant : "";
    if (a === "grassfield") {
        const p = v.split(".");
        if (p.length === 2 && PHASES.indexOf(p[0]) >= 0 && (p[1] === "light" || p[1] === "dark"))
            return {artwork: a, phase: p[0], set: p[1]};
        return {artwork: a, phase: "evening", set: "dark"};
    }
    return {artwork: a, phase: "", set: v === "light" ? "light" : "dark"};
}

// The palette of an artwork's variant from the tokens: {artwork, phase, set, sky, sun, sunAt, hills, blades, bands, tone, colours}.
// `tone` is the top of the picture as the menu bar's tone reads it: from colour `top` towards `next`, which sits at the fraction
// `at` of the height. `colours`: every colour drawn (the glass backdrop's range, ADR-0024).
function palette(T, artwork, variant) {
    const v = parse(artwork, variant);
    const S = cap(v.set);
    const out = {artwork: v.artwork, phase: v.phase, set: v.set, sky: [], sun: "", sunAt: [0, 0, 0], hills: [], blades: [], bands: [], glow: null, bladeAlphas: []};
    if (v.artwork === "grassfield") {
        const key = "artworkGrassfield" + cap(v.phase) + S;
        out.sky = T[key + "Sky"];
        out.sun = T[key + "Sun"];
        out.sunAt = T[key + "SunAt"];
        out.hills = T[key + "Hills"];
        out.tone = {top: out.sky[0], next: out.sky[1], at: 0.55};
        out.stops = [[0, out.sky[0]], [0.55, out.sky[1]], [0.78, out.sky[2]]];
        out.glow = {x: out.sunAt[0], y: out.sunAt[1], r: out.sunAt[2], alphas: [[0, 1], [0.35, 0.55], [1, 0]]};
        out.colours = out.sky.concat([out.sun], out.hills);
        // The moving variant's clouds (step 9).
        out.cloud = T["artworkCloud" + S];
        out.cloudAlpha = v.set === "light" ? T.wallpaperMovingCloudOpacityLight : T.wallpaperMovingCloudOpacityDark;
    } else if (v.artwork === "meadow") {
        out.sky = T["artworkMeadow" + S + "Sky"];
        out.blades = T["artworkMeadow" + S + "Blades"];
        out.tone = {top: out.sky[0], next: out.sky[1], at: 1};
        out.stops = [[0, out.sky[0]], [1, out.sky[1]], [1, out.sky[1]]];
        out.bladeAlphas = [0.55, 0.7, 0.85, 1];
        out.colours = out.sky.concat(out.blades);
    } else if (v.artwork === "rows") {
        out.bands = T["artworkRows" + S];
        // The top strip crosses the first bands (rowsBands: band 2's curve starts at the top edge).
        out.tone = {top: out.bands[1], next: out.bands[2], at: 1};
        out.stops = [[0, out.bands[0]], [1, out.bands[0]], [1, out.bands[0]]];
        out.colours = out.bands.slice();
    } else {
        out.sky = T["artworkRidgeline" + S + "Sky"];
        out.hills = T["artworkRidgeline" + S + "Hills"];
        out.sun = T["artworkRidgeline" + S + "Sun"];
        out.tone = {top: out.sky[0], next: out.sky[1], at: 0.6};
        out.stops = [[0, out.sky[0]], [0.6, out.sky[1]], [1, out.sky[2]]];
        out.glow = {x: 0.5, y: 0.78, r: 0.45, alphas: [[0, 0.9], [1, 0], [1, 0]]};
        out.colours = out.sky.concat(out.hills, [out.sun]);
    }
    out.ground = ground(out);
    return out;
}

// The artwork's ground (ADR-0040 ID-2, P-1): one colour that stands for the whole picture before it draws and after it goes
// (the compositor's background, the wallpaper window's own colour, the exit cover): the sRGB mean of the sky's middle and the
// middle of the land (a hill, a blade, a band).
function ground(p) {
    const land = p.hills.length > 0 ? p.hills[Math.min(1, p.hills.length - 1)] : p.blades.length > 0 ? p.blades[1] : p.bands[3];
    // In whole channel values (the tokens are "#RRGGBB"), a half rounded up: the same result on every engine.
    const ch = i => Math.round((parseInt(p.tone.next.substr(i, 2), 16) + parseInt(land.substr(i, 2), 16)) / 2).toString(16).padStart(2, "0");
    return ("#" + ch(1) + ch(3) + ch(5)).toUpperCase();
}

// The flat colour map callers read (`art`): skyTop and skyMid are the tone's two colours, then every colour drawn.
function flat(p) {
    const out = {skyTop: p.tone.top, skyMid: p.tone.next};
    p.colours.forEach((c, i) => out["c" + i] = c);
    return out;
}

// A small seeded generator (mulberry32): the same blades for the same seed.
function random(seed) {
    let a = seed >>> 0;
    return () => {
        a = (a + 0x6D2B79F5) >>> 0;
        let t = a;
        t = Math.imul(t ^ (t >>> 15), t | 1);
        t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
        return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
    };
}

// Meadow's blades, in fractions of the picture: [[{x, h, w, lean}] per layer, far to near] (26 + 10 per layer, as the mockup).
function meadowBlades(seed) {
    const rnd = random(seed);
    const layers = [];
    for (let layer = 0; layer < 4; layer++) {
        const n = 26 + layer * 10;
        const blades = [];
        for (let i = 0; i < n; i++) {
            const x = rnd();
            const h = 0.14 + 0.10 * layer + rnd() * 0.18;
            const w = 0.006 + 0.003 * layer + rnd() * 0.004;
            const lean = (rnd() - 0.45) * h * 0.55;
            blades.push({x: x, h: h, w: w, lean: lean});
        }
        layers.push(blades);
    }
    return layers;
}

function num(v) {
    return (Math.round(v * 10) / 10).toString();
}

// One layer of blades as an SVG path for a picture of width w and height h (each blade a closed two-curve leaf).
function meadowPath(blades, w, h) {
    // A binding may ask while the blades are being replaced: nothing to draw yet.
    if (!Array.isArray(blades) || !(w > 0) || !(h > 0))
        return "";
    const parts = [];
    for (const b of blades) {
        const bx = b.x * w, bh = b.h * h, bw = b.w * w, lean = b.lean * h, by = h + 2;
        parts.push("M" + num(bx - bw) + " " + num(by) + "Q" + num(bx - bw * 0.4 + lean * 0.35) + " " + num(by - bh * 0.6) + " " + num(bx + lean) + " " + num(by - bh)
            + "Q" + num(bx + bw * 0.4 + lean * 0.3) + " " + num(by - bh * 0.55) + " " + num(bx + bw) + " " + num(by) + "Z");
    }
    return parts.join("");
}

// Field Rows: the band boundaries are 15 curves down the picture; band i lies between curve i and curve i + 1 (the last one
// reaches the bottom). [svg path per colour index]: each colour's bands in one path, so the order of drawing never matters.
function rowsPaths(colourCount, w, h) {
    if (!(colourCount > 0) || !(w > 0) || !(h > 0))
        return [];
    const n = 14;
    const curve = i => {
        const y0 = -h * 0.2 + i * h * 1.4 / n;
        const a = h * 0.10;
        return {y0: y0, a: a};
    };
    const top = c => "M" + num(-5) + " " + num(c.y0) + "C" + num(w * 0.3) + " " + num(c.y0 - c.a) + " " + num(w * 0.6) + " " + num(c.y0 + c.a * 1.4) + " " + num(w + 5) + " " + num(c.y0 - c.a * 0.4);
    // The same curve drawn back from right to left.
    const back = c => "L" + num(w + 5) + " " + num(c.y0 - c.a * 0.4) + "C" + num(w * 0.6) + " " + num(c.y0 + c.a * 1.4) + " " + num(w * 0.3) + " " + num(c.y0 - c.a) + " " + num(-5) + " " + num(c.y0);
    const paths = [];
    for (let k = 0; k < colourCount; k++)
        paths.push("");
    // Band "-1": above the first curve, the base colour.
    paths[0] += "M-5 -5L" + num(w + 5) + " -5" + back(curve(0)) + "Z";
    for (let i = 0; i <= n; i++) {
        const c = curve(i);
        const lower = i < n ? curve(i + 1) : null;
        let d = top(c);
        if (lower)
            d += back(lower);
        else
            d += "L" + num(w + 5) + " " + num(h + 5) + "L-5 " + num(h + 5);
        paths[i % colourCount] += d + "Z";
    }
    return paths;
}

// The stars of the night sky, in fractions of the picture (the upper half): [{x, y, r (px), alpha}].
function stars(seed, count) {
    const rnd = random(seed);
    const out = [];
    for (let i = 0; i < count; i++)
        out.push({x: rnd(), y: rnd() * 0.5, r: 0.5 + rnd() * 0.8, alpha: 0.25 + rnd() * 0.5});
    return out;
}

// Ridgeline's two hill lines for a picture of width w and height h: [far, near] SVG paths.
function ridgelinePaths(w, h) {
    return ["M0 " + num(h * 0.80) + "C" + num(w * 0.3) + " " + num(h * 0.72) + " " + num(w * 0.65) + " " + num(h * 0.86) + " " + num(w) + " " + num(h * 0.76) + "V" + num(h) + "H0Z",
        "M0 " + num(h * 0.90) + "C" + num(w * 0.35) + " " + num(h * 0.84) + " " + num(w * 0.7) + " " + num(h * 0.95) + " " + num(w) + " " + num(h * 0.88) + "V" + num(h) + "H0Z"];
}

// How many stars a night sky of w x h has (one per 9000 square pixels, as the mockup, at most 400).
// The moving variant's clouds (ADR-0040 IQ-W3 A, step 9), seeded: [{y, w, h, speed, offset}], every value a fraction of the
// picture (y the cloud's top, kept below the menu bar's strip: 0.1 to 0.34 of the height), `speed` relative to
// wallpaper.movingCloudMs, `offset` where the cloud starts along its path.
function clouds(seed, count) {
    const rnd = random(seed);
    const out = [];
    for (let i = 0; i < count; i++)
        out.push({y: 0.1 + rnd() * 0.22, w: 0.16 + rnd() * 0.12, h: 0.045 + rnd() * 0.03, speed: 0.6 + rnd() * 0.8, offset: rnd()});
    return out;
}

// Where a cloud is after `ms` of motion: the left edge of its box as a fraction of the width, from -w to 1 (it enters on the
// left, leaves on the right, and comes back on the left).
function cloudX(cloud, ms, crossMs) {
    const span = 1 + cloud.w;
    const t = (cloud.offset + (crossMs > 0 ? ms / crossMs : 0) * cloud.speed) % 1;
    return -cloud.w + t * span;
}

// The glow's opacity after `ms` of motion: 1 at the start, down to 1 - depth at half the period, back to 1.
function lightAt(ms, periodMs, depth) {
    if (periodMs <= 0)
        return 1;
    return 1 - depth * (0.5 - 0.5 * Math.cos(2 * Math.PI * (ms % periodMs) / periodMs));
}

function starCount(w, h) {
    return Math.max(0, Math.min(400, Math.round(w * h / 9000)));
}

// ---- The empty-state scenes (owner decision Q-55; docs/design-system.md section 12.20) ----
// A small Highlands scene of this family for an empty view or a first launch: the Grassfield artwork's hills (the curve that
// GrassfieldArtwork.qml draws: a base, an amplitude and a phase, the same two cubics), three flat layers instead of four, closed
// inside the scene's rounded frame so that no layer reaches past its corners, and one quiet subject per kind of empty view.
// Colours: the brand palette (`color.brand.*`, docs/design-system.md section 2.1) only, so a scene adds no colour to gate D1a.
const SCENES = ["folder", "search", "feed", "memo"];
const SCENE_HILLS = [{base: 0.62, amp: 0.10, phase: 0.0}, {base: 0.74, amp: 0.09, phase: 1.3}, {base: 0.86, amp: 0.07, phase: 2.6}];
// The control length of a cubic that draws a quarter circle, as a fraction of its radius.
const QUARTER = 0.5523;

function sceneKnown(kind) {
    return SCENES.indexOf(kind) >= 0;
}

// The palette of a scene from the brand tokens (T: Tokens): light, dark, and their Increase Contrast forms, which keep two
// far-apart hill tones and drop the soft middle one (the frame is outlined then, StateScene.qml).
function scenePalette(T, dark, contrast) {
    const b = T.colorBrand;
    if (contrast)
        return dark ? {sky: [b.ink, b.ink], hills: [b.slate, b.slate, b.green], sun: b.gold, back: b.ochre, front: b.gold, stones: [b.surface, b.lichen, b.surface], leaf: b.light, stem: b.light}
                    : {sky: [b.surface, b.surface], hills: [b.sage, b.sage, b.forest], sun: b.ochre, back: b.terre, front: b.gold, stones: [b.ink, b.slate, b.ink], leaf: b.green, stem: b.forest};
    return dark ? {sky: [b.ink, b.lake], hills: [b.slate, b.forest, b.green], sun: b.gold, back: b.ochre, front: b.gold, stones: [b.lichen, b.sage, b.lichen], leaf: b.light, stem: b.sage}
                : {sky: [b.surface, b.lichen], hills: [b.sage, b.light, b.green], sun: b.gold, back: b.ochre, front: b.gold, stones: [b.forest, b.slate, b.forest], leaf: b.forest, stem: b.forest};
}

// The frame's bottom, from its right side at the height of the corner back to its left side, for a frame of w x h with corner r.
function frameBottom(w, h, r) {
    const k = r * QUARTER;
    return "L" + num(w) + " " + num(h - r) + "C" + num(w) + " " + num(h - r + k) + " " + num(w - r + k) + " " + num(h) + " " + num(w - r) + " " + num(h)
        + "L" + num(r) + " " + num(h) + "C" + num(r - k) + " " + num(h) + " " + num(0) + " " + num(h - r + k) + " " + num(0) + " " + num(h - r) + "Z";
}

// One hill of a scene as an SVG path: the wallpaper's hill curve for a picture of w x h, closed along the frame's rounded bottom.
function sceneHillPath(i, w, h, r) {
    const s = SCENE_HILLS[i];
    if (!s || !(w > 0) || !(h > 0))
        return "";
    const at = f => num(h * (s.base - s.amp * f));
    return "M0 " + at(Math.sin(s.phase))
        + "C" + num(w * 0.18) + " " + at(2.0) + " " + num(w * 0.34) + " " + at(-1.0) + " " + num(w * 0.5) + " " + at(Math.sin(s.phase + 2.0))
        + "C" + num(w * 0.68) + " " + at(1.8) + " " + num(w * 0.84) + " " + at(-0.8) + " " + num(w) + " " + at(Math.sin(s.phase + 4.0))
        + frameBottom(w, h, Math.max(0, r));
}

// The subject of a scene, as SVG paths in drawing order: [{path, part}], `part` naming its palette entry ("sun", "back",
// "front", "stones.0"…, "leaf", "stem"). "feed" draws its sun before the hills (`behind`), the others after them.
//   folder  an open folder, empty, resting on the middle hill (Files: an empty folder)
//   search  a cairn of three stones on the middle hill and nothing round it (the Store: no result)
//   feed    the sun low behind the far hill, an empty sky (the Feed, Le Fil: nothing new)
//   memo    a sprout on the near hill (Memos: the first memo)
function sceneSubject(kind, w, h) {
    if (!sceneKnown(kind) || !(w > 0) || !(h > 0))
        return {behind: [], front: []};
    if (kind === "feed") {
        const cx = w * 0.64, cy = h * 0.5, r = h * 0.17, k = r * QUARTER;
        const disc = "M" + num(cx + r) + " " + num(cy) + "C" + num(cx + r) + " " + num(cy + k) + " " + num(cx + k) + " " + num(cy + r) + " " + num(cx) + " " + num(cy + r)
            + "C" + num(cx - k) + " " + num(cy + r) + " " + num(cx - r) + " " + num(cy + k) + " " + num(cx - r) + " " + num(cy)
            + "C" + num(cx - r) + " " + num(cy - k) + " " + num(cx - k) + " " + num(cy - r) + " " + num(cx) + " " + num(cy - r)
            + "C" + num(cx + k) + " " + num(cy - r) + " " + num(cx + r) + " " + num(cy - k) + " " + num(cx + r) + " " + num(cy) + "Z";
        return {behind: [{path: disc, part: "sun"}], front: []};
    }
    if (kind === "folder") {
        const fw = w * 0.3, fh = h * 0.3, x0 = w * 0.5 - fw / 2, x1 = x0 + fw, by = h * 0.8, top = by - fh;
        const back = "M" + num(x0) + " " + num(by) + "L" + num(x0) + " " + num(top) + "L" + num(x0 + fw * 0.38) + " " + num(top)
            + "L" + num(x0 + fw * 0.38 + fh * 0.14) + " " + num(top + fh * 0.14) + "L" + num(x1) + " " + num(top + fh * 0.14) + "L" + num(x1) + " " + num(by) + "Z";
        const front = "M" + num(x0) + " " + num(by) + "L" + num(x0 + fw * 0.1) + " " + num(top + fh * 0.36) + "L" + num(x1 + fw * 0.08) + " " + num(top + fh * 0.36)
            + "L" + num(x1) + " " + num(by) + "Z";
        return {behind: [], front: [{path: back, part: "back"}, {path: front, part: "front"}]};
    }
    if (kind === "search") {
        // Three flat stones, widest at the bottom, each a slab with round ends.
        const cx = w * 0.7, out = [];
        const slab = (cy, half, rh) => "M" + num(cx - half + rh) + " " + num(cy - rh) + "L" + num(cx + half - rh) + " " + num(cy - rh)
            + "C" + num(cx + half - rh + rh * QUARTER) + " " + num(cy - rh) + " " + num(cx + half) + " " + num(cy - rh * QUARTER) + " " + num(cx + half) + " " + num(cy)
            + "C" + num(cx + half) + " " + num(cy + rh * QUARTER) + " " + num(cx + half - rh + rh * QUARTER) + " " + num(cy + rh) + " " + num(cx + half - rh) + " " + num(cy + rh)
            + "L" + num(cx - half + rh) + " " + num(cy + rh)
            + "C" + num(cx - half + rh - rh * QUARTER) + " " + num(cy + rh) + " " + num(cx - half) + " " + num(cy + rh * QUARTER) + " " + num(cx - half) + " " + num(cy)
            + "C" + num(cx - half) + " " + num(cy - rh * QUARTER) + " " + num(cx - half + rh - rh * QUARTER) + " " + num(cy - rh) + " " + num(cx - half + rh) + " " + num(cy - rh) + "Z";
        out.push({path: slab(h * 0.72, w * 0.085, h * 0.05), part: "stones.0"});
        out.push({path: slab(h * 0.62, w * 0.062, h * 0.045), part: "stones.1"});
        out.push({path: slab(h * 0.535, w * 0.04, h * 0.04), part: "stones.2"});
        return {behind: [], front: out};
    }
    // memo: a stem from the near hill and two leaves.
    const cx = w * 0.5, base = h * 0.93, tip = h * 0.66, sw = Math.max(1, w * 0.012);
    const stem = "M" + num(cx - sw) + " " + num(base) + "L" + num(cx - sw) + " " + num(tip) + "L" + num(cx + sw) + " " + num(tip) + "L" + num(cx + sw) + " " + num(base) + "Z";
    const leaf = side => "M" + num(cx) + " " + num(tip + h * 0.02) + "Q" + num(cx + side * w * 0.03) + " " + num(tip - h * 0.14) + " " + num(cx + side * w * 0.15) + " " + num(tip - h * 0.13)
        + "Q" + num(cx + side * w * 0.12) + " " + num(tip + h * 0.02) + " " + num(cx) + " " + num(tip + h * 0.02) + "Z";
    return {behind: [], front: [{path: stem, part: "stem"}, {path: leaf(-1), part: "leaf"}, {path: leaf(1), part: "leaf"}]};
}

// A palette entry by its part name ("stones.1" is the second stone).
function scenePart(pal, part) {
    const dot = part.indexOf(".");
    return dot < 0 ? pal[part] : pal[part.substring(0, dot)][Number(part.substring(dot + 1))];
}
