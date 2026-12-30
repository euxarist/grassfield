.pragma library

// Quit of an application with several windows asks first (docs/specs/menubar.md, App menu). Pure; tests/unit/tst_quitting.qml.

// Those of `windows` that a person counts as windows: a panel or a question that one of them opened goes with its opener.
// `ownerOf` gives the window at the root of a window's openers, itself when none opened it (Compositor.ownerOf).
function counted(windows, ownerOf) {
    return windows.filter(w => {
        const owner = ownerOf(w);
        return owner === w || windows.indexOf(owner) < 0;
    });
}

// The names of the windows that will close, for the question: at most `limit` of them, and how many it leaves out. A window without a
// title takes `fallback`, the application's name.
function named(windows, limit, fallback) {
    return {
        titles: windows.slice(0, limit).map(w => String(w.title || "").trim() || fallback),
        more: Math.max(0, windows.length - limit)
    };
}

function asks(count) {
    return count > 1;
}

// The windows asked about that are open still: one can close by itself while the question is up.
function remaining(asked, open) {
    return asked.filter(w => w && open.indexOf(w) >= 0);
}
