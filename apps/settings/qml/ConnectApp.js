.pragma library

// Connect > Add Phone… (docs/specs/connect.md CN-24): the app that speaks with this computer on a phone or a tablet, KDE Connect, where each
// store has it, and the QR code of that address. The addresses never change with the person, the computer or the device, so the codes are
// drawn from here: nothing makes them on the computer, and nothing is asked of the network.
// A code is version 4 (33 modules), level L (it is read off a screen, never damaged), byte mode, without its quiet zone; "1" is a dark module.
// Made with segno 1.6.6: segno.make(address, version=4, error="l", boost_error=False, mode="byte"). tests/unit/tst_connectapp.qml reads
// every one back to its address, so a module or an address changed alone fails.
const STORES = [
    {
        id: "play", name: "Google Play", address: "https://play.google.com/store/apps/details?id=org.kde.kdeconnect_tp",
        rows: [
            "111111100100010011111111001111111",
            "100000101101111110101000001000001",
            "101110100111000010011101001011101",
            "101110101101011001011011101011101",
            "101110100010110010110101001011101",
            "100000101010011110001110101000001",
            "111111101010101010101010101111111",
            "000000000000100000110110000000000",
            "111110111110111101101000010101010",
            "011010011100000011011001001000111",
            "001110111101101110000010011011010",
            "001100010111001110001111111010100",
            "111110101101011101010010010111000",
            "100101010010100011111101001000011",
            "000011111010010101001100010010010",
            "101000011000101110000111011000100",
            "001001111010111101010011110110010",
            "100000011000001010011111101001011",
            "001000101001101111101100011111010",
            "111100010101000000100100000010100",
            "000011101001001001000011110110010",
            "101110000100111010111111001101011",
            "100010100010011101000100010001010",
            "100000000100101010001101010111100",
            "101001110000111001101011111111001",
            "000000001000001001111110100010101",
            "111111101101101111001001101010110",
            "100000100111000110101111100011111",
            "101110101001111101000000111110000",
            "101110101010101011111001000011000",
            "101110101010100101100010101000110",
            "100000101010100110001110011001100",
            "111111101000100101000011101100010"
        ]
    },
    {
        id: "fdroid", name: "F-Droid", address: "https://f-droid.org/packages/org.kde.kdeconnect_tp/",
        rows: [
            "111111100100000111111111001111111",
            "100000101101100001000000001000001",
            "101110100111001010111110001011101",
            "101110101101000011010000101011101",
            "101110100010111100111001001011101",
            "100000101010011110001010001000001",
            "111111101010101010101010101111111",
            "000000000000110100011111000000000",
            "111110111110101101010010110101010",
            "100100001100000110111001001100111",
            "000101101101100001101010011101010",
            "001001000111001010010110101000100",
            "000011101101000011000010110111000",
            "100001010110111100011111001000011",
            "001011111010011110001000011000010",
            "010111001110110100101101111110100",
            "100110110000101100000011110110010",
            "101011010110000111011101011001011",
            "001101101011100001000010000011010",
            "001001000101001010001111101010100",
            "110101111111000011000000110110010",
            "101110001100111100011001001001011",
            "101111110000011110001010010111010",
            "101100000110110100110100111101100",
            "100000110100101101010010111110001",
            "000000001110000110011000100011101",
            "111111101011100000100001101010010",
            "100000100001001010111111100010111",
            "101110101101000001110010111110000",
            "101110101100111101110100100011011",
            "101110101000011101001110101001100",
            "100000101010110100001101011101100",
            "111111101000101100100011111000010"
        ]
    },
    {
        id: "appstore", name: "App Store", address: "https://apps.apple.com/app/id1580245991",
        rows: [
            "111111100010001000100111001111111",
            "100000100100010001000101101000001",
            "101110101001000100010001001011101",
            "101110100100110011001010001011101",
            "101110100100110011001011101011101",
            "100000100011101110111111001000001",
            "111111101010101010101010101111111",
            "000000001001000100010101000000000",
            "111011111000100010001110011000100",
            "100000001101110111011110101001001",
            "010110110011101110111010101011011",
            "011001001110111011101111010101010",
            "110011100011001100111110011101001",
            "100110011011001100110110111001101",
            "001011110100010001001000010110011",
            "000110010111000100010111010101010",
            "011010101110100010001110111000011",
            "001110001001110111010010111000101",
            "100010101101101110100010011001011",
            "100011001100111011110100100011010",
            "111110101101001100100111101000011",
            "011010010101001100100110011100101",
            "101101111110010001000010010101011",
            "010101001111000100010101111100010",
            "101100111100100010010111111110000",
            "000000001001110111000111100011011",
            "111111101011101110100111101011111",
            "100000101110111011110100100010001",
            "101110101011001100110110111111011",
            "101110100111001100100110100011011",
            "101110101000010001000001000110101",
            "100000101001000100011101110100010",
            "111111101110100010000111110011011"
        ]
    }
];

// The light modules round a code, without which a camera does not find it.
const QUIET = 4;

function store(id) {
    return STORES.find(s => s.id === id) ?? STORES[0];
}

// A store's code as QrCode.qml draws it, with its quiet zone: {size, rows}.
function code(id) {
    const rows = store(id).rows, size = rows.length + 2 * QUIET;
    const side = "0".repeat(QUIET), empty = Array(QUIET).fill("0".repeat(size));
    return {size: size, rows: empty.concat(rows.map(r => side + r + side), empty)};
}

// ---- the guide's pictures (ConnectPicture.qml) ----
// What a phone's screen shows in each: a symbol at its top, then rows of {glyph, end}, `end` being "switch" (on) or "info", `marked` for the
// one that the sentence under the picture speaks of. Symbols of the shared set, no word and no device of a maker: the sentence says it.
const PICTURES = {
    choose: {head: "wifi-3", rows: [{glyph: "laptop", marked: true}, {glyph: "display"}, {glyph: "speaker"}]},
    allow: {head: "", rows: [{glyph: "bell", end: "switch"}, {glyph: "message", end: "switch"}, {glyph: "folder", end: "switch"}]},
    open: {head: "transfer", rows: [{glyph: "folder", marked: true}, {glyph: "clipboard", marked: true}]},
    bluetooth: {head: "bluetooth", rows: [{glyph: "laptop", marked: true}, {glyph: "headphones"}, {glyph: "car"}]},
    share: {head: "", rows: [{glyph: "laptop", end: "info", marked: true}, {glyph: "bell", end: "switch"}]},
    messages: {head: "", rows: [{glyph: "message", end: "switch"}, {glyph: "person", end: "switch"}]}
};

function picture(kind) {
    return PICTURES[kind] ?? null;
}

// The colours of a picture from the brand palette (`color.brand.*`, docs/design-system.md section 2.1): light, dark, and their Increase
// Contrast forms. `body` the phone's edge, `face` its screen, `ink` the symbols, `line` the lines that stand for words, `mark` the marked
// row and a switch that is on, `onMark` what is drawn on it.
function palette(brand, dark, contrast) {
    if (dark)
        return {body: contrast ? brand.surface : brand.sage, face: brand.ink, ink: contrast ? brand.surface : brand.lichen, line: contrast ? brand.surface : brand.slate, mark: brand.light, onMark: brand.ink};
    return {body: brand.ink, face: brand.surface, ink: contrast ? brand.ink : brand.forest, line: contrast ? brand.ink : brand.lichen, mark: brand.green, onMark: brand.surface};
}
