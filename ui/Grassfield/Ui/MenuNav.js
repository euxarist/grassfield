.pragma library

// Keyboard navigation model of a popup menu (pure functions, unit-tested).
// An item is {text, enabled?, separator?, header?, submenu?}; enabled defaults to true. A header names the section below it
// (Window > Move & Resize: Halves, Quarters, Arrange) and is never selected.

function selectable(item) {
    return item !== undefined && item !== null && !item.separator && !item.header && item.enabled !== false;
}

// Next selectable index from `index` in direction dir (+1/-1), wrapping; -1 if none.
function step(items, index, dir) {
    const n = items.length;
    if (n === 0)
        return -1;
    let i = index;
    for (let k = 0; k < n; k++) {
        i = i < 0 ? (dir > 0 ? 0 : n - 1) : (i + dir + n) % n;
        if (selectable(items[i]))
            return i;
    }
    return -1;
}

function first(items) {
    return step(items, -1, 1);
}

function last(items) {
    return step(items, -1, -1);
}

function hasSubmenu(item) {
    return item !== undefined && item !== null && item.submenu !== undefined && item.submenu.length > 0;
}

// A row of colour swatches ({swatches: [{id, color, name, state}], caption?, enabled?}): one menu row whose swatches
// are chosen with Left/Right (wrapping) and Return/Space.
function hasSwatches(item) {
    return item !== undefined && item !== null && item.swatches !== undefined && item.swatches.length > 0;
}

// Next swatch of a swatch row from `swatchIndex` in direction dir (+1/-1), wrapping.
function stepSwatch(item, swatchIndex, dir) {
    const n = hasSwatches(item) ? item.swatches.length : 0;
    if (n === 0)
        return -1;
    if (swatchIndex < 0)
        return dir > 0 ? 0 : n - 1;
    return (swatchIndex + dir + n) % n;
}

// Result of a key press: {index, action} with action one of
// "", "activate", "close", "openSubmenu", "closeSubmenu", "swatchPrevious", "swatchNext", "nextMenu", "previousMenu".
// nextMenu / previousMenu: Right on a row without a submenu, or Left in a top-level menu, moves to the
// neighbouring title of a menu bar; a host without one ignores them.
// On a swatch row "activate" means: choose the swatch under the row's cursor.
function handleKey(items, index, key, isSubmenu) {
    const onSwatches = selectable(items[index]) && hasSwatches(items[index]);
    if (onSwatches && (key === "left" || key === "right"))
        return {index: index, action: key === "left" ? "swatchPrevious" : "swatchNext"};
    switch (key) {
    case "down":
        return {index: step(items, index, 1), action: ""};
    case "up":
        return {index: step(items, index, -1), action: ""};
    case "home":
        return {index: first(items), action: ""};
    case "end":
        return {index: last(items), action: ""};
    case "return":
    case "space":
        if (!selectable(items[index]))
            return {index: index, action: ""};
        return {index: index, action: hasSubmenu(items[index]) ? "openSubmenu" : "activate"};
    case "right":
        return {index: index, action: selectable(items[index]) && hasSubmenu(items[index]) ? "openSubmenu" : "nextMenu"};
    case "left":
        return {index: index, action: isSubmenu ? "closeSubmenu" : "previousMenu"};
    case "escape":
        return {index: index, action: isSubmenu ? "closeSubmenu" : "close"};
    }
    return {index: index, action: ""};
}

// ---- Submenu aim (the finish plan of 2026-12-12, J5; docs/design-system.md section 8, "Submenu aim") ----
// A pointer that leaves a submenu's row toward the open submenu crosses the rows below or above it on the way. While it heads for
// the submenu, those rows do not take the highlight and the submenu stays open; a pointer that stops on a row, or turns away,
// gets that row at once (or after Tokens.menuSubmenuAimMs at most, the host's timer).

// Whether the point p lies strictly inside the triangle (a, b, c): the same side of all three edges, none on an edge.
function insideTriangle(p, a, b, c) {
    const d1 = (p.x - b.x) * (a.y - b.y) - (a.x - b.x) * (p.y - b.y);
    const d2 = (p.x - c.x) * (b.y - c.y) - (b.x - c.x) * (p.y - c.y);
    const d3 = (p.x - a.x) * (c.y - a.y) - (c.x - a.x) * (p.y - a.y);
    return (d1 > 0 && d2 > 0 && d3 > 0) || (d1 < 0 && d2 < 0 && d3 < 0);
}

// Whether the pointer, moving from `from` to `to` (points in the menu's coordinates), heads for the open submenu `sub` ({x, y,
// width, height}, the same coordinates): `to` lies inside the triangle whose apex is `from` and whose base is the submenu's near
// edge (its left edge when it lies right of the pointer, its right edge when it opened to the left). A pointer that did not
// move, that moves straight up or down, or that moves away from the submenu does not aim at it.
function aimsAtSubmenu(from, to, sub) {
    if (!from || !to || !sub || sub.width <= 0 || sub.height <= 0)
        return false;
    const right = sub.x >= from.x;
    const nearX = right ? sub.x : sub.x + sub.width;
    if (right ? to.x <= from.x : to.x >= from.x)
        return false;
    return insideTriangle(to, from, {x: nearX, y: sub.y}, {x: nearX, y: sub.y + sub.height});
}
