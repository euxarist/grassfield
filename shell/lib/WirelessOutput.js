.pragma library

// The output Grassfield makes for a wireless display (ADR-0118; shell/services/WirelessDisplay.qml): a headless output of Hyprland that lives as
// long as the display is connected. It is no display of the person's: it has no place in Settings > Displays, in the remembered combinations, or
// as the main display. Its name is not of a connector's form ("DP-1"), so no rule of displays.conf can name it.

const NAME = "GF-WIRELESS";

function is(name) {
    return name === NAME;
}

// The names of an output list without it.
function others(names) {
    return (Array.isArray(names) ? names : []).filter(n => !is(n));
}
