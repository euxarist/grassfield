#pragma once

// The window shadow, drawn by the plugin (ADR-0076; docs/design-system.md section 7; cahier des charges R-4.1.8, R-4.5.2;
// UI audit of 2026-12-12, O2): the key window's 0 24 60 and the reduced 0 10 28 of a window that is not key. Hyprland 0.56.2
// and 0.57.2 hold one shadow range and one offset for every window, so the plugin turns Hyprland's drop shadow off on each
// window (no_shadow at the set-prop priority) and draws its own with the renderer's drawShadow: the same shader, falloff
// (decoration.shadow.render_power), corner and rounding power, at each elevation's range and drop. The opacity and the colour
// stay Hyprland's decoration.shadow.color / color_inactive, which the shell pushes for the appearance shown (UI audit O1).
// Pure logic, no Hyprland includes: unit-tested in tests/WindowShadowTest.cpp.

#include "ThemeTokens.hpp"
#include "WindowRim.hpp"

namespace gf::shadow {

    using Box = gf::rim::Box;

    // An elevation: the shadow's spread (Hyprland's range, the token's blur) and its drop, in logical pixels.
    struct Elevation {
        double blur    = 0;
        double offsetY = 0;
    };

    // The key window's (window.shadowActiveBlur 60, window.shadowActiveOffsetY 24) or another window's (window.shadowInactiveBlur
    // 28, window.shadowInactiveOffsetY 10).
    Elevation elevation(bool active);

    // The change of key window: a crossfade of motion.reducedMax (100 ms) from the elevation on screen to the new one. A fade, so
    // it is its own Reduce Motion form (docs/design-system.md section 8). `weight` is the key window's elevation's share, 0 to 1.
    inline constexpr double kFadeMs = static_cast<double>(theme::tokens::kMotionReducedMax);

    struct Fade {
        double from    = 0; // the active elevation's weight when the fade started
        double to      = 0; // its weight at the end (1: key, 0: not)
        double startMs = 0;

        // At rest at `weight` (a window decorated now: no fade).
        static Fade at(double weight);
        // The active elevation's weight at `nowMs` (linear: a crossfade keeps the sum of the two weights at 1).
        double weight(double nowMs) const;
        bool   running(double nowMs) const;
        // Towards `target` from the weight on screen at `nowMs`; the same fade when the target did not change. The duration
        // is the share of the way left (a reversal right after the start takes as long as the way it went).
        Fade retarget(double target, double nowMs) const;
    };

    // One elevation's shadow on the output, as Hyprland's drop shadow lays it out (CHyprDropShadowDecoration::getRenderData):
    // the frame (logical, the window's box with its reserved decorations, monitor-local and moved as the window is drawn) grown
    // by the blur on every side, moved down by the drop, scaled and rounded as hyprutils' CBox::round (rim::snap). `rangePx` and
    // `roundPx` are what Hyprland passes to drawShadow (the logical value times the scale, truncated to an int).
    struct Draw {
        Box  box;
        int  rangePx = 0;
        int  roundPx = 0;
        bool valid   = false; // false: nothing to draw (an empty box)
    };

    // The corner Hyprland gives a shadow: (rounding + border) - border (sqrt 2 - 1) max(2 - power, 0), 0 on a square window.
    double cornerRadius(double rounding, int borderSize, double roundingPower);

    Draw draw(const Box& frame, const Elevation& elevation, double cornerRadius, float scale);

    // How far the decoration reaches beyond the frame (logical), for its reported extents and its damage: the larger of the two
    // elevations on each side, plus Hyprland's 2 px of slack.
    struct Extents {
        double left   = 0;
        double top    = 0;
        double right  = 0;
        double bottom = 0;
    };
    Extents extents();

    // The frame grown by the extents (logical), the box to damage.
    Box damageBox(const Box& frame);

    // Whether the plugin draws a shadow on a window (ADR-0076, decision 4).
    struct WindowState {
        bool enabled      = true;  // decoration.shadow.enabled
        bool mapped       = true;
        bool edged        = true;  // Hyprland draws its edges: decorate, not an X11 window that wants no border
        bool ownNoShadow  = false; // the window's own rules ask no_shadow (below the set-prop priority the plugin uses)
        bool fullscreen   = false; // Hyprland's full screen
    };
    bool draws(const WindowState& state);

} // namespace gf::shadow
