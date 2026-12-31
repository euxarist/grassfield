.pragma library

// The digits of a one-time code as they are read and typed: in two halves.
function grouped(digits) {
    const half = Math.floor(digits.length / 2);
    return digits === "" ? "" : digits.slice(0, half) + " " + digits.slice(half);
}

// For a screen reader: one by one, not as a number, nor as words that a key does not have.
function spelled(text) {
    return Array.from(text.replace(/ /g, "")).join(" ");
}
