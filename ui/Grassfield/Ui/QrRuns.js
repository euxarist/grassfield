.pragma library

// The dark modules as runs on each row, [{x, y, w}], so a row of dark modules is one rectangle.
function runs(code) {
    const out = [];
    if (!code)
        return out;
    for (let y = 0; y < code.rows.length; y++) {
        const r = code.rows[y];
        let x = 0;
        while (x < r.length) {
            if (r[x] !== "1") {
                x++;
                continue;
            }
            const from = x;
            while (x < r.length && r[x] === "1")
                x++;
            out.push({x: from, y: y, w: x - from});
        }
    }
    return out;
}
