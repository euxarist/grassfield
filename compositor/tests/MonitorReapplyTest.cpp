// hl.plugin.grassfield.monitors_reapply(name) (audit 2026-11-30, 2.1-2.3; core/MonitorReapply.hpp): which monitors a request
// names, the DPMS rule, the event and the feature. Test names state the rule.

#include "core/MonitorReapply.hpp"
#include "core/Protocol.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace {
    using gf::monitorReapply::Refusal;
    namespace mr = gf::monitorReapply;
    using gf::monitorReapply::SMonitor;

    // A function, not a global vector: a static initializer that allocates could throw before main (clang-tidy
    // bugprone-throwing-static-initialization).
    std::vector<SMonitor> three() {
        return {SMonitor{.name = "eDP-1"}, SMonitor{.name = "DP-3"}, SMonitor{.name = "HDMI-A-1"}};
    }
} // namespace

TEST(MonitorReapply, AnEmptyRequestNamesEveryMonitorThatHasAnOutput) {
    std::vector<SMonitor> monitors = three();
    monitors.push_back(SMonitor{.name = "FALLBACK", .reapplicable = false}); // Hyprland's unsafe fallback, or no output
    const auto s = mr::select("", monitors);
    EXPECT_EQ(s.refusal, Refusal::None);
    EXPECT_EQ(s.monitors, (std::vector<size_t>{0, 1, 2}));
}

TEST(MonitorReapply, ANameNamesExactlyThatMonitor) {
    const auto s = mr::select("DP-3", three());
    EXPECT_EQ(s.refusal, Refusal::None);
    EXPECT_EQ(s.monitors, (std::vector<size_t>{1}));
    EXPECT_EQ(mr::select("HDMI-A-1", three()).monitors, (std::vector<size_t>{2}));
}

TEST(MonitorReapply, AnUnknownNameNamesNothingNeverEveryMonitor) {
    // `hyprctl dispatch dpms off <unknown>` turns every output off (audit 2.1): an unknown name here changes nothing.
    for (const std::string_view name : {"DP-4", "dp-3", "DP-3 ", "DP", "eDP-1-1"}) {
        const auto s = mr::select(name, three());
        EXPECT_TRUE(s.monitors.empty()) << name;
        EXPECT_NE(s.refusal, Refusal::None) << name;
    }
    EXPECT_EQ(mr::select("DP-4", three()).refusal, Refusal::NoMatch);
}

TEST(MonitorReapply, AMonitorWithoutAnOutputIsNeverNamed) {
    const std::vector<SMonitor> monitors = {SMonitor{.name = "DP-3", .reapplicable = false}};
    const auto                  s        = mr::select("DP-3", monitors);
    EXPECT_TRUE(s.monitors.empty());
    EXPECT_EQ(s.refusal, Refusal::NoMatch);
    EXPECT_EQ(mr::select("", monitors).refusal, Refusal::NoMatch);
    EXPECT_EQ(mr::select("", {}).refusal, Refusal::NoMatch);
}

TEST(MonitorReapply, ANameThatIsNoMonitorNameIsRefusedBeforeAnyLookup) {
    const std::string tooLong(65, 'D');
    for (const std::string_view name : {std::string_view{"DP-3\""}, std::string_view{"DP-3;x"}, std::string_view{"*"}, std::string_view{"desc:Foo"},
                                        std::string_view{"DP 3"}, std::string_view{tooLong}}) {
        const auto s = mr::select(name, three());
        EXPECT_EQ(s.refusal, Refusal::InvalidName) << name;
        EXPECT_TRUE(s.monitors.empty()) << name;
    }
    const std::vector<SMonitor> one = {SMonitor{.name = "x"}};
    EXPECT_EQ(mr::select(std::string(64, 'D'), one).refusal, Refusal::NoMatch); // 64 is a valid length
}

TEST(MonitorReapply, OnlyAnOutputHyprlandBelievesOnGetsTheForcedDpmsOn) {
    using gf::monitorReapply::forcesDpmsOn;
    EXPECT_TRUE(forcesDpmsOn(true, true));   // the stuck case: Hyprland says on, setDPMS(true) would return at once
    EXPECT_FALSE(forcesDpmsOn(true, false)); // turned off on purpose (the idle timeout): the shell's dpms on wakes it
    EXPECT_FALSE(forcesDpmsOn(false, true)); // disabled by its rule
    EXPECT_FALSE(forcesDpmsOn(false, false));
}

TEST(MonitorReapply, OneEventPerMonitorSaysWhatWasDone) {
    // One event per monitor: no event grows with the number of monitors (ADR-0007 "Consequences").
    using gf::gfc::monitorReappliedJson;
    EXPECT_EQ(monitorReappliedJson("DP-3", true), R"({"v":"gfc/1","type":"monitor-reapplied","monitor":"DP-3","dpms":true})");
    EXPECT_EQ(monitorReappliedJson("HDMI-A-1", false), R"({"v":"gfc/1","type":"monitor-reapplied","monitor":"HDMI-A-1","dpms":false})");
    const auto longest = monitorReappliedJson(std::string(200, 'A'), true); // a name is cut at 64 characters
    EXPECT_LT(longest.size(), gf::gfc::kMaxEventBytes);
    EXPECT_NE(longest.find(std::string(64, 'A') + "\""), std::string::npos);
    EXPECT_EQ(longest.find(std::string(65, 'A')), std::string::npos);
    EXPECT_EQ(monitorReappliedJson("a\"b", false), R"({"v":"gfc/1","type":"monitor-reapplied","monitor":"a\"b","dpms":false})");
}

TEST(MonitorReapply, TheFeatureAndTheVerbAreAdvertisedOnlyWhenRegistered) {
    using gf::gfc::capabilitiesJson;
    using gf::gfc::features;
    EXPECT_EQ(gf::gfc::kFeatureMonitorReapply, "monitor-reapply");
    EXPECT_EQ(gf::gfc::kLuaMonitorsReapply, "monitors_reapply");
    EXPECT_EQ(capabilitiesJson(features(false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false,
                                        false, false, false, false, false, true)),
              R"({"v":"gfc/1","type":"capabilities","features":["decorations","monitor-reapply"]})");
    EXPECT_EQ(capabilitiesJson(features(false, true, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false,
                                        false, false, false, false, true, true)),
              R"({"v":"gfc/1","type":"capabilities","features":["decorations","config","toplevel-drag","monitor-reapply"]})");
    EXPECT_EQ(capabilitiesJson(features(true, true, true)).find("monitor-reapply"), std::string::npos);
}

TEST(MonitorReapply, AnOutputHyprlandHasOnThatTheDrmBackendLeftDisabledGetsItsCrtcsRechecked) {
    // The lost CRTC (audit 2.1): the DPMS-on commit failed ("No CRTC attached to output"), so the DRM output is still disabled
    // while Hyprland has the monitor on. aquamarine gives a free CRTC to an output only in its re-check of outputs and CRTCs.
    using gf::monitorReapply::rechecksOutputs;
    using gf::monitorReapply::SOutput;
    EXPECT_TRUE(rechecksOutputs(SOutput{.drm = true, .enabled = true, .dpmsOn = true, .outputEnabled = false, .device = 7}));
    EXPECT_TRUE(rechecksOutputs(SOutput{.drm = true, .enabled = true, .dpmsOn = true, .outputEnabled = false}));
}

TEST(MonitorReapply, AWorkingOffOrForeignOutputIsNeverRechecked) {
    using gf::monitorReapply::rechecksOutputs;
    using gf::monitorReapply::SOutput;
    EXPECT_FALSE(rechecksOutputs(SOutput{.drm = true, .enabled = true, .dpmsOn = true, .outputEnabled = true}));   // it works
    EXPECT_FALSE(rechecksOutputs(SOutput{.drm = true, .enabled = true, .dpmsOn = false, .outputEnabled = false})); // off on purpose
    EXPECT_FALSE(rechecksOutputs(SOutput{.drm = true, .enabled = false, .dpmsOn = true, .outputEnabled = false})); // disabled by its rule
    EXPECT_FALSE(rechecksOutputs(SOutput{.drm = false, .enabled = true, .dpmsOn = true, .outputEnabled = false})); // nested, headless
    EXPECT_FALSE(rechecksOutputs(SOutput{}));
}

TEST(MonitorReapply, EachDrmDeviceIsRecheckedOnceAndOnlyForAnOutputThatNeedsIt) {
    using gf::monitorReapply::recheckDevices;
    using gf::monitorReapply::SOutput;
    const SOutput lost{.drm = true, .enabled = true, .dpmsOn = true, .outputEnabled = false};
    const SOutput fine{.drm = true, .enabled = true, .dpmsOn = true, .outputEnabled = true};
    const auto    on = [](SOutput o, int device) {
        o.device = device;
        return o;
    };
    // Three displays on one card, two of them lost: one re-check of that card.
    EXPECT_EQ(recheckDevices(std::vector<SOutput>{on(fine, 12), on(lost, 12), on(lost, 12)}), (std::vector<int>{12}));
    // A second card (another GPU, a DisplayLink dock): its own re-check, in the monitors' order.
    EXPECT_EQ(recheckDevices(std::vector<SOutput>{on(lost, 15), on(fine, 12), on(lost, 12)}), (std::vector<int>{15, 12}));
    // Nothing lost, or the device unknown: no re-check.
    EXPECT_TRUE(recheckDevices(std::vector<SOutput>{on(fine, 12), on(fine, 15)}).empty());
    EXPECT_TRUE(recheckDevices(std::vector<SOutput>{lost}).empty());
    EXPECT_TRUE(recheckDevices({}).empty());
}

// Stability audit of 2026-12-30, ST-P04: a reapply is a mode set that blocks Hyprland's thread; one monitor at most once a
// second, whoever asks and however often.
TEST(MonitorReapplyPace, AMonitorIsReappliedAtMostOnceASecond) {
    using gf::monitorReapply::CPace;
    using gf::monitorReapply::kMinIntervalMs;
    EXPECT_EQ(kMinIntervalMs, 1000U);
    CPace pace;
    EXPECT_TRUE(pace.allows("DP-1", 0)) << "never reapplied: at once, even at the clock's start";
    pace.note("DP-1", 5'000);
    EXPECT_FALSE(pace.allows("DP-1", 5'000));
    EXPECT_FALSE(pace.allows("DP-1", 5'000 + kMinIntervalMs - 1));
    EXPECT_TRUE(pace.allows("DP-1", 5'000 + kMinIntervalMs));
    EXPECT_FALSE(pace.allows("DP-1", 4'000)) << "a clock that went back is no time passed";
}

// The shell asks once per failing display, in a burst (shell/platform/Displays.qml, shell/security/idle/DisplayCheck.qml):
// the second display's request is never held back by the first one's reapply.
TEST(MonitorReapplyPace, EachMonitorHasItsOwnPace) {
    using gf::monitorReapply::CPace;
    CPace pace;
    pace.note("DP-1", 5'000);
    EXPECT_TRUE(pace.allows("HDMI-A-1", 5'001));
    pace.note("HDMI-A-1", 5'001);
    EXPECT_FALSE(pace.allows("DP-1", 5'500));
    EXPECT_FALSE(pace.allows("HDMI-A-1", 5'500));
    EXPECT_TRUE(pace.allows("DP-1", 6'000));
    EXPECT_FALSE(pace.allows("HDMI-A-1", 6'000));
    EXPECT_TRUE(pace.allows("HDMI-A-1", 6'001));
}

// The shell's recovery looks again 2.5 s after a reapply (shell/lib/MonitorRecovery.js DPMS_CYCLE_MS + LOOK_AGAIN_MS): its
// three attempts all pass.
TEST(MonitorReapplyPace, TheShellsOwnCadenceIsNeverHeldBack) {
    using gf::monitorReapply::CPace;
    constexpr uint64_t kShellLooksAgainMs = 2500;
    EXPECT_GE(kShellLooksAgainMs, gf::monitorReapply::kMinIntervalMs);
    CPace    pace;
    uint64_t now = 10'000;
    for (int attempt = 0; attempt < 3; ++attempt) {
        EXPECT_TRUE(pace.allows("eDP-1", now)) << attempt;
        pace.note("eDP-1", now);
        now += kShellLooksAgainMs;
    }
}

TEST(MonitorReapplyPace, TheRecordNeverOutgrowsTheMonitorsOfOneInterval) {
    using gf::monitorReapply::CPace;
    CPace pace;
    for (uint64_t i = 0; i < 1000; ++i)
        pace.note("DP-" + std::to_string(i % 7), i * 400); // seven names, one every 400 ms
    EXPECT_LE(pace.size(), 3U);
    for (uint64_t i = 0; i < 1000; ++i)
        pace.note("DP-1", 500'000 + i); // one name, a thousand times within a second
    EXPECT_EQ(pace.size(), 1U);
}

TEST(MonitorReapplyPace, ARequestThatAlreadyWaitsIsNotQueuedAgain) {
    using gf::monitorReapply::waitingAlready;
    const std::vector<std::string> waiting{"DP-1", ""};
    EXPECT_TRUE(waitingAlready(waiting, "DP-1"));
    EXPECT_TRUE(waitingAlready(waiting, "")) << "every monitor";
    EXPECT_FALSE(waitingAlready(waiting, "DP-2"));
    EXPECT_FALSE(waitingAlready({}, ""));
}
