#pragma once

// The window shadow, drawn by the plugin (ADR-0075; core/WindowShadow.hpp holds the geometry, the elevations, the crossfade and
// the rules): a window decoration on Hyprland's BOTTOM layer, as Hyprland's own drop shadow, that queues one pass element per
// frame drawing the renderer's drawShadow at the key window's elevation (0 24 60) or at the reduced one (0 10 28), both for the
// 100 ms of a change of key window. Hyprland's drop shadow on the window is off meanwhile (no_shadow at the set-prop
// priority); the unload clears it, so Hyprland's own shadow is back without the plugin (gate C2). One per window, next to its
// titlebar and its rim (main.cpp decorate()); nothing reserved, no input.

#include "HyprCompat.hpp"
#include "core/WindowShadow.hpp"

#include <hyprland/src/render/decorations/IHyprWindowDecoration.hpp>

#include <optional>
#include <string>

class CGrassfieldShadow : public gf::compat::CDecorationBase {
  public:
    explicit CGrassfieldShadow(const PHLWINDOW& window);
    ~CGrassfieldShadow() override;

    CGrassfieldShadow(const CGrassfieldShadow&)            = delete;
    CGrassfieldShadow& operator=(const CGrassfieldShadow&) = delete;

    SDecorationPositioningInfo getPositioningInfo() override;
    void                       onPositioningReply(const SDecorationPositioningReply& reply) override;
    void                       drawGf(PHLMONITOR monitor, float alpha) override;
    eDecorationType            getDecorationType() override;
    void                       updateWindow(PHLWINDOW window) override;
    void                       damageEntire() override;
    eDecorationLayer           getDecorationLayer() override;
    uint64_t                   getDecorationFlags() override;
    std::string                getDisplayName() override;

    PHLWINDOW                  window() const;

    // Unload (main.cpp, before the decorations are removed): Hyprland's own shadow back on this window (its no_shadow at the
    // set-prop priority cleared) and where the plugin's was drawn again.
    void release();

    // The key window changed (Event::bus()->m_events.window.active): the shadows of the window that lost it and of the one that
    // got it crossfade to their new elevation.
    static void onActiveWindowChanged(const PHLWINDOW& window);

  private:
    // The frame in global layout coordinates as drawn now (the surface and its shown titlebar, moved by the floating offset and
    // the workspace's render offset), as the rim reads it; nothing without a window.
    std::optional<CBox> frameBox() const;

    // Towards the key window's elevation (true) or the reduced one, from the weights on screen.
    void retarget(bool active);

    PHLWINDOWREF     m_owner;
    gf::shadow::Fade m_fade;
    bool             m_released = false;
};
